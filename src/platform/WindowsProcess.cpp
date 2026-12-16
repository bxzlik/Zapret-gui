#include "WindowsProcess.h"

#include <QDir>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <qt_windows.h>
#include <tlhelp32.h>
#include <memory>

using Run::State;

namespace {
using Handle = std::unique_ptr<void, decltype(&CloseHandle)>;
using Service = std::unique_ptr<std::remove_pointer_t<SC_HANDLE>, decltype(&CloseServiceHandle)>;

State serviceState(bool testing = false)
{
    Service manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), CloseServiceHandle);
    if (!manager)
        return State::Unavailable;
    Service service(OpenServiceW(manager.get(), L"zapret", SERVICE_QUERY_STATUS), CloseServiceHandle);
    if (!service)
        return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST ? State::Off : State::Unavailable;

    SERVICE_STATUS_PROCESS status{};
    DWORD bytes = 0;
    if (!QueryServiceStatusEx(service.get(), SC_STATUS_PROCESS_INFO,
                              reinterpret_cast<BYTE *>(&status), sizeof(status), &bytes))
        return State::Unavailable;
    return !testing && status.dwCurrentState == SERVICE_STOPPED ? State::Off : State::Service;
}

State createStrategy(HANDLE job, const Run::Target &target)
{
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return State::LaunchFailed;
    const auto cmd = std::wstring(system) + L"\\cmd.exe";
    auto command = L"\"" + cmd + L"\" /d /v:off /s /c \"";
    if (target.testing)
        command += L"set \"NO_UPDATE_CHECK=1\" && ";
    command += L"\".\\" + target.strategy.toStdWString() + L"\"\"";
    const auto directory = target.folder.toStdWString();

    // Assign the interpreter to our private job atomically, before it can create any children.
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    if (!size)
        return State::LaunchFailed;
    auto buffer = std::make_unique<BYTE[]>(size);
    auto *attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.get());
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size))
        return State::LaunchFailed;
    const auto cleanup = qScopeGuard([&] { DeleteProcThreadAttributeList(attributes); });
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST,
                                   &job, sizeof(job), nullptr, nullptr))
        return State::LaunchFailed;

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = attributes;
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(cmd.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, directory.c_str(),
                        &startup.StartupInfo, &process)) {
        const auto error = GetLastError();
        return error == ERROR_ACCESS_DENIED || error == ERROR_ELEVATION_REQUIRED
            ? State::Denied : State::LaunchFailed;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return State::Starting;
}

bool empty(HANDLE job)
{
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
    return QueryInformationJobObject(job, JobObjectBasicAccountingInformation, &info, sizeof(info), nullptr)
        && info.ActiveProcesses == 0;
}

Handle findEngine(HANDLE job, const QString &expected)
{
    alignas(JOBOBJECT_BASIC_PROCESS_ID_LIST) BYTE buffer[sizeof(JOBOBJECT_BASIC_PROCESS_ID_LIST)
                                                      + 128 * sizeof(ULONG_PTR)]{};
    auto *ids = reinterpret_cast<JOBOBJECT_BASIC_PROCESS_ID_LIST *>(buffer);
    if (QueryInformationJobObject(job, JobObjectBasicProcessIdList, ids, sizeof(buffer), nullptr)) {
        for (DWORD i = 0; i < ids->NumberOfProcessIdsInList; ++i) {
            Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE,
                                       DWORD(ids->ProcessIdList[i])), CloseHandle);
            BOOL member = FALSE;
            if (!process || !IsProcessInJob(process.get(), job, &member) || !member)
                continue;
            wchar_t path[32768];
            DWORD count = DWORD(std::size(path));
            if (QueryFullProcessImageNameW(process.get(), 0, path, &count)
                && QString::fromWCharArray(path, count).compare(expected, Qt::CaseInsensitive) == 0)
                return process;
        }
    }
    return Handle(nullptr, CloseHandle);
}

State monitor(HANDLE job, const QString &expected, const std::atomic_bool &stop,
              const std::function<void()> &ready)
{
    QElapsedTimer timer;
    timer.start();
    while (!stop) {
        if (empty(job))
            return State::EarlyExit;
        if (auto process = findEngine(job, expected)) {
            // Don't flash "Running" for an engine that immediately rejects its configuration.
            if (WaitForSingleObject(process.get(), 500) != WAIT_TIMEOUT)
                return State::EarlyExit;
            if (!stop)
                ready();
            while (!stop) {
                if (WaitForSingleObject(process.get(), 100) != WAIT_TIMEOUT)
                    return State::UnexpectedExit;
            }
            return State::Off;
        }
        if (timer.elapsed() >= 30000)
            return State::Timeout;
        Sleep(100);
    }
    return State::Off;
}
} // namespace

State WindowsProcess::probe() const
{
    const auto service = serviceState();
    if (service != State::Off)
        return service;

    HANDLE raw = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (raw == INVALID_HANDLE_VALUE)
        return State::Unavailable;
    Handle snapshot(raw, CloseHandle);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot.get(), &entry))
        return State::Unavailable;
    do {
        if (!_wcsicmp(entry.szExeFile, L"winws2.exe") || !_wcsicmp(entry.szExeFile, L"winws.exe"))
            return State::External;
    } while (Process32NextW(snapshot.get(), &entry));
    return GetLastError() == ERROR_NO_MORE_FILES ? State::Off : State::Unavailable;
}

State WindowsProcess::run(const Run::Target &target, const std::atomic_bool &stop,
                          const std::function<void()> &ready)
{
    if (!target.valid())
        return State::InvalidPath;

    // Serialize manual sessions across GUI instances. Never adopt an existing process.
    Handle guard(CreateMutexW(nullptr, FALSE, L"Global\\ZapretGUI.ManualSession"), CloseHandle);
    if (!guard)
        return State::Unavailable;
    const DWORD acquired = WaitForSingleObject(guard.get(), 0);
    if (acquired != WAIT_OBJECT_0 && acquired != WAIT_ABANDONED)
        return acquired == WAIT_TIMEOUT ? State::External : State::Unavailable;
    const auto unlock = qScopeGuard([&] { ReleaseMutex(guard.get()); });
    const auto existing = probe();
    if (existing != State::Off || stop)
        return existing;
    if (target.testing) {
        const auto service = serviceState(true);
        if (service != State::Off)
            return service;
    }

    Handle job(CreateJobObjectW(nullptr, nullptr), CloseHandle);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        return State::LaunchFailed;

    const auto started = createStrategy(job.get(), target);
    if (started != State::Starting)
        return started;
    const auto expected = QDir::toNativeSeparators(QDir(target.folder).filePath(target.executable));
    const auto result = monitor(job.get(), expected, stop, ready);
    if (!empty(job.get())) {
        if (!TerminateJobObject(job.get(), 0))
            return State::StopFailed;
        for (int i = 0; i < 100 && !empty(job.get()); ++i)
            Sleep(25);
        if (!empty(job.get()))
            return State::StopFailed;
    }
    return result;
}
