#include "WindowsService.h"

#include "WindowsProcess.h"
#include "zapret/ServiceCommand.h"
#include <QDir>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <qt_windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <memory>

namespace {
using Handle = std::unique_ptr<std::remove_pointer_t<SC_HANDLE>, decltype(&CloseServiceHandle)>;
const QString label = "Zapret GUI - ";

QString failure(DWORD code = GetLastError())
{
    if (code == ERROR_ACCESS_DENIED)
        return "denied";
    if (code == ERROR_SERVICE_MARKED_FOR_DELETE)
        return "deleting";
    return "failed";
}

Service::Snapshot readService(SC_HANDLE service)
{
    SERVICE_STATUS_PROCESS status{};
    DWORD size = 0;
    if (!QueryServiceStatusEx(service, SC_STATUS_PROCESS_INFO, reinterpret_cast<BYTE *>(&status),
                              sizeof(status), &size))
        return {failure()};
    alignas(QUERY_SERVICE_CONFIGW) BYTE buffer[8192];
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer);
    if (!QueryServiceConfigW(service, config, sizeof(buffer), &size))
        return {failure()};
    const QString display = QString::fromWCharArray(config->lpDisplayName);
    const bool managed = display.startsWith(label) && config->dwServiceType == SERVICE_WIN32_OWN_PROCESS
        && QString::fromWCharArray(config->lpServiceStartName).compare("LocalSystem", Qt::CaseInsensitive) == 0;
    return {status.dwCurrentState == SERVICE_RUNNING ? "running"
            : status.dwCurrentState == SERVICE_STOPPED ? "stopped" : "pending",
            QString::fromWCharArray(config->lpBinaryPathName), managed ? display.mid(label.size()) : QString(),
            config->dwStartType == SERVICE_AUTO_START};
}

// A LocalSystem service must not load a replaceable binary, DLL or Lua file.
// Reject unfamiliar grants, redirected paths and unprivileged owners.
bool protectedEntry(const QString &path)
{
    auto name = QDir::toNativeSeparators(path).toStdWString();
    const auto attributes = GetFileAttributesW(name.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PSID owner = nullptr;
    PACL acl = nullptr;
    if (GetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                              &owner, nullptr, &acl, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    const auto cleanup = qScopeGuard([&] { LocalFree(descriptor); });
    static const std::unique_ptr<void, decltype(&LocalFree)> installer([] {
        PSID sid = nullptr;
        ConvertStringSidToSidW(L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464", &sid);
        return sid;
    }(), LocalFree);
    const auto trusted = [](PSID sid) {
        return sid && (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid)
                       || (installer && EqualSid(sid, installer.get())));
    };
    if (!acl || !trusted(owner))
        return false;
    for (DWORD i = 0; i < acl->AceCount; ++i) {
        void *ptr = nullptr;
        if (!GetAce(acl, i, &ptr))
            return false;
        const auto ace = static_cast<ACCESS_ALLOWED_ACE *>(ptr);
        if (ace->Header.AceFlags & INHERIT_ONLY_ACE || ace->Header.AceType == ACCESS_DENIED_ACE_TYPE)
            continue;
        constexpr DWORD writes = GENERIC_WRITE | GENERIC_ALL | DELETE | WRITE_DAC | WRITE_OWNER
            | FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_DELETE_CHILD | FILE_WRITE_ATTRIBUTES | FILE_WRITE_EA;
        if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE
            || ((ace->Mask & writes) && !trusted(&ace->SidStart)))
            return false;
    }
    return true;
}

bool protectedTree(const QString &folder)
{
    auto path = QDir::fromNativeSeparators(folder);
    if (GetDriveTypeW(QDir::toNativeSeparators(path.left(3)).toStdWString().c_str()) != DRIVE_FIXED)
        return false;
    for (auto parent = path; parent.size() > 3; parent = parent.left(parent.lastIndexOf('/'))) {
        if (!protectedEntry(parent))
            return false;
    }
    QStringList dirs{path};
    int budget = 8192;
    while (!dirs.isEmpty()) {
        const auto dir = dirs.takeLast();
        WIN32_FIND_DATAW entry;
        const auto glob = QDir::toNativeSeparators(dir + "/*").toStdWString();
        const auto search = FindFirstFileW(glob.c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE)
            return false;
        const auto close = qScopeGuard([&] { FindClose(search); });
        do {
            const auto name = QString::fromWCharArray(entry.cFileName);
            if (name == "." || name == "..")
                continue;
            const auto file = dir + "/" + name;
            if (--budget < 0 || !protectedEntry(file))
                return false;
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                dirs.append(file);
        } while (FindNextFileW(search, &entry));
        if (GetLastError() != ERROR_NO_MORE_FILES)
            return false;
    }
    return true;
}

QString waitFor(SC_HANDLE handle, DWORD expected)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 15000) {
        SERVICE_STATUS status{};
        if (!QueryServiceStatus(handle, &status))
            return failure();
        if (status.dwCurrentState == expected)
            return {};
        if (expected == SERVICE_RUNNING && status.dwCurrentState == SERVICE_STOPPED)
            return "failed";
        Sleep(150);
    }
    return "timeout";
}
} // namespace

Service::Snapshot WindowsService::inspect() const
{
    Handle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT), CloseServiceHandle);
    if (!manager)
        return {failure()};
    Handle service(OpenServiceW(manager.get(), L"zapret", SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG),
                   CloseServiceHandle);
    if (!service)
        return {GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST ? "missing" : failure()};
    return readService(service.get());
}

QString WindowsService::apply(const Service::Request &request)
{
    const auto &action = request.action;
    const bool install = action == "install";
    const bool configure = install || action == "reinstall";
    const auto &folder = request.target.folder;
    if (action == "auto" && !protectedTree(folder))
        return "unsafe";
    if (configure || action == "start") {
        if (!protectedTree(folder))
            return "unsafe";
        QString checked;
        if (!Flowseal::serviceCommand(request.target, request.fingerprint, checked).isEmpty()
            || checked != request.command)
            return "changed";
    }
    // Serialize with manual sessions in other Windows sessions as well.
    std::unique_ptr<void, decltype(&CloseHandle)> guard(
        CreateMutexW(nullptr, FALSE, L"Global\\ZapretGUI.ManualSession"), CloseHandle);
    if (!guard)
        return failure();
    const auto acquired = WaitForSingleObject(guard.get(), 0);
    if (acquired != WAIT_OBJECT_0 && acquired != WAIT_ABANDONED)
        return "conflict";
    const auto release = qScopeGuard([&] { ReleaseMutex(guard.get()); });
    if ((configure || action == "start") && WindowsProcess().probe() != Run::State::Off)
        return "conflict";
    Handle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | (install ? SC_MANAGER_CREATE_SERVICE : 0)),
                   CloseServiceHandle);
    if (!manager)
        return failure();
    const auto command = request.command.toStdWString();
    const auto display = (label + request.target.strategy).toStdWString();
    if (install) {
        if (inspect().state != "missing")
            return "conflict";
        if (auto error = Flowseal::initializeLists(folder); !error.isEmpty())
            return error;
        Handle created(CreateServiceW(manager.get(), L"zapret", display.c_str(), SERVICE_QUERY_STATUS,
            SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, command.c_str(),
            nullptr, nullptr, nullptr, nullptr, nullptr), CloseServiceHandle);
        return created ? QString() : failure();
    }

    const DWORD access = action == "remove" ? DELETE : action == "start" ? SERVICE_START
        : action == "stop" ? SERVICE_STOP : SERVICE_CHANGE_CONFIG;
    Handle service(OpenServiceW(manager.get(), L"zapret", SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG | access),
                   CloseServiceHandle);
    if (!service)
        return failure();
    const auto current = readService(service.get());
    if (current != request.expected || !current.belongsTo(folder))
        return "conflict";
    if (action == "stop" && current.state == "running") {
        SERVICE_STATUS status{};
        if (!ControlService(service.get(), SERVICE_CONTROL_STOP, &status))
            return failure();
        return waitFor(service.get(), SERVICE_STOPPED);
    }
    if (current.state != "stopped")
        return "conflict";
    if (action == "remove")
        return DeleteService(service.get()) ? QString() : failure();
    if (action == "manual" || action == "auto")
        return ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE,
            action == "auto" ? SERVICE_AUTO_START : SERVICE_DEMAND_START, SERVICE_NO_CHANGE,
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) ? QString() : failure();
    if (auto error = Flowseal::initializeLists(folder); !error.isEmpty())
        return error;
    if (action == "reinstall")
        return ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
            command.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, display.c_str()) ? QString() : failure();
    if (action != "start" || current.command != request.command)
        return "conflict";
    if (!StartServiceW(service.get(), 0, nullptr))
        return failure();
    return waitFor(service.get(), SERVICE_RUNNING);
}
