#include "WindowsService.h"

#include "WindowsProcess.h"
#include "DriverCleanup.h"
#include "ServiceFolder.h"
#include "zapret/ServiceCommand.h"
#include "zapret/Inspection.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QUuid>
#include <QScopeGuard>
#include <qt_windows.h>
#include <shlobj.h>
#include <sddl.h>
#include <memory>

using Service::FolderAccess;
using Service::inspectTree;

namespace {
using Handle = std::unique_ptr<std::remove_pointer_t<SC_HANDLE>, decltype(&CloseServiceHandle)>;
constexpr wchar_t serviceKey[] = L"SYSTEM\\CurrentControlSet\\Services\\zapret";
constexpr wchar_t strategyValue[] = L"zapret-discord-youtube";

QString strategyMarker()
{
    wchar_t value[260]{};
    DWORD size = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, serviceKey, strategyValue, RRF_RT_REG_SZ,
                     nullptr, value, &size) != ERROR_SUCCESS || size < sizeof(wchar_t)
        || size % sizeof(wchar_t) != 0)
        return {};
    const auto marker = QString::fromWCharArray(value, size / sizeof(wchar_t) - 1);
    return marker.contains(QChar::Null) ? QString() : marker;
}

QString failure(DWORD code = GetLastError())
{
    if (code == ERROR_ACCESS_DENIED)
        return "denied";
    if (code == ERROR_SERVICE_MARKED_FOR_DELETE)
        return "deleting";
    if (code == ERROR_SERVICE_DISABLED)
        return "serviceDisabled";
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND)
        return "serviceFile";
    if (code == ERROR_SERVICE_REQUEST_TIMEOUT)
        return "timeout";
    if (code == ERROR_BAD_EXE_FORMAT)
        return "serviceBinary";
    if (code == ERROR_SERVICE_DEPENDENCY_FAIL)
        return "serviceDependency";
    return "failed";
}

Service::Snapshot readService(SC_HANDLE service, DWORD *pid = nullptr)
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
    if (pid)
        *pid = status.dwProcessId;
    const QString display = QString::fromWCharArray(config->lpDisplayName);
    const QString state = status.dwCurrentState == SERVICE_RUNNING ? "running"
                        : status.dwCurrentState == SERVICE_STOPPED ? "stopped" : "pending";
    const bool supportedMode = config->dwStartType == SERVICE_AUTO_START
                            || config->dwStartType == SERVICE_DEMAND_START;
    return Service::Snapshot::fromConfig(state, QString::fromWCharArray(config->lpBinaryPathName),
        config->dwStartType == SERVICE_AUTO_START, display, display == "zapret" ? strategyMarker() : QString(),
        supportedMode && config->dwServiceType == SERVICE_WIN32_OWN_PROCESS,
        QString::fromWCharArray(config->lpServiceStartName));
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
            return status.dwWin32ExitCode == ERROR_SUCCESS ? "serviceExited" : failure(status.dwWin32ExitCode);
        Sleep(150);
    }
    return "timeout";
}

// WinDivert 2.x uses the REFLECT layer for handle enumeration (windivertctl
// list). Never install a driver to check it. Any event or error vetoes cleanup.
bool driverIdle(const QString &library)
{
    const auto dll = QDir::toNativeSeparators(library).toStdWString();
    const auto module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
        return false;
    const auto unload = qScopeGuard([&] { FreeLibrary(module); });
    using Open = HANDLE (*)(const char *, int, INT16, UINT64);
    using Shutdown = BOOL (*)(HANDLE, int);
    using Receive = BOOL (*)(HANDLE, void *, UINT, UINT *, void *);
    const auto open = reinterpret_cast<Open>(GetProcAddress(module, "WinDivertOpen"));
    const auto shutdown = reinterpret_cast<Shutdown>(GetProcAddress(module, "WinDivertShutdown"));
    const auto receive = reinterpret_cast<Receive>(GetProcAddress(module, "WinDivertRecv"));
    if (!open || !shutdown || !receive)
        return false;
    constexpr int reflect = 4, both = 3;
    constexpr UINT64 sniff = 1, receiveOnly = 4, noInstall = 16;
    const auto handle = open("true", reflect, 0, sniff | receiveOnly | noInstall);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    const auto close = qScopeGuard([&] { CloseHandle(handle); });
    if (!shutdown(handle, both))
        return false;
    BYTE event[65535];
    UINT length = 0;
    return !receive(handle, event, sizeof(event), &length, nullptr) && GetLastError() == ERROR_NO_DATA;
}

bool driverIdleFromCopy(const QByteArray &bytes)
{
    PWSTR programs = nullptr;
    const auto release = qScopeGuard([&] { CoTaskMemFree(programs); });
    if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &programs)))
        return false;
    const auto root = QDir::fromNativeSeparators(QString::fromWCharArray(programs));
    if (Service::inspectPath(root) != FolderAccess::Protected)
        return false;

    // Create a unique file with a protected ACL from the first instant.
    // Granting write access to the user's SID would also allow unelevated apps.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"O:BAD:P(A;;FA;;;SY)(A;;FA;;;BA)", SDDL_REVISION_1, &descriptor, nullptr))
        return false;
    const auto freeDescriptor = qScopeGuard([&] { LocalFree(descriptor); });
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE};
    const auto file = root + "/ZapretGUI-" + QUuid::createUuid().toString(QUuid::Id128) + ".dll";
    const auto native = QDir::toNativeSeparators(file).toStdWString();
    const auto handle = CreateFileW(native.c_str(), GENERIC_WRITE, 0, &security, CREATE_NEW,
                                    FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    const auto remove = qScopeGuard([&] { DeleteFileW(native.c_str()); });
    DWORD written = 0;
    const bool saved = WriteFile(handle, bytes.constData(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    if (!CloseHandle(handle) || !saved || written != bytes.size()
        || Service::inspectPath(file) != FolderAccess::Protected)
        return false;
    QFile library(file);
    if (!library.open(QIODevice::ReadOnly) || library.read(bytes.size() + 1) != bytes)
        return false;
    library.close();
    // driverIdle unloads the DLL before the scope guard deletes the copy.
    return driverIdle(file);
}

bool releaseDriver(SC_HANDLE manager, const Service::Request &request)
{
    Handle driver(OpenServiceW(manager, L"WinDivert",
        SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG | SERVICE_STOP | DELETE), CloseServiceHandle);
    if (!driver)
        return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST;

    alignas(QUERY_SERVICE_CONFIGW) BYTE buffer[8192];
    auto *config = reinterpret_cast<QUERY_SERVICE_CONFIGW *>(buffer);
    DWORD size = 0;
    if (!QueryServiceConfigW(driver.get(), config, sizeof(buffer), &size)
        || config->dwServiceType != SERVICE_KERNEL_DRIVER || config->dwStartType != SERVICE_DEMAND_START)
        return false;
    SERVICE_STATUS status{};
    if (!QueryServiceStatus(driver.get(), &status)
        || (status.dwCurrentState != SERVICE_RUNNING && status.dwCurrentState != SERVICE_STOPPED))
        return false;
    const bool running = status.dwCurrentState == SERVICE_RUNNING;
    if ((running && WindowsProcess().probe() != Run::State::Off)
        || !Service::canRemoveDriver(request, QString::fromWCharArray(config->lpBinaryPathName),
                                     running, {driverIdle, driverIdleFromCopy}))
        return false;
    // The configuration or state may have changed during file verification.
    const auto path = QString::fromWCharArray(config->lpBinaryPathName);
    const auto state = status.dwCurrentState;
    if (!QueryServiceConfigW(driver.get(), config, sizeof(buffer), &size)
        || config->dwServiceType != SERVICE_KERNEL_DRIVER || config->dwStartType != SERVICE_DEMAND_START
        || QString::fromWCharArray(config->lpBinaryPathName) != path
        || !QueryServiceStatus(driver.get(), &status) || status.dwCurrentState != state)
        return false;
    if (running) {
        if (WindowsProcess().probe() != Run::State::Off
            || !ControlService(driver.get(), SERVICE_CONTROL_STOP, &status)
            || !waitFor(driver.get(), SERVICE_STOPPED).isEmpty())
            return false;
    }
    // WinDivert normally marks its own driver service for deletion at startup.
    return DeleteService(driver.get()) || GetLastError() == ERROR_SERVICE_MARKED_FOR_DELETE;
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

Service::FolderAccess WindowsService::folderAccess(const QString &folder) const
{
    return inspectTree(folder);
}

QString WindowsService::perform(Service::Request &request)
{
    // Serialize with diagnostic tests and service changes in other Windows sessions as well.
    std::unique_ptr<void, decltype(&CloseHandle)> guard(
        CreateMutexW(nullptr, FALSE, L"Global\\ZapretGUI.ManualSession"), CloseHandle);
    if (!guard)
        return failure();
    const auto acquired = WaitForSingleObject(guard.get(), 0);
    if (acquired != WAIT_OBJECT_0 && acquired != WAIT_ABANDONED)
        return "conflict";
    const auto release = qScopeGuard([&] { ReleaseMutex(guard.get()); });
    return Backend::perform(request);
}

QString WindowsService::apply(const Service::Request &request)
{
    const auto &action = request.action;
    const bool install = action == "install";
    const bool configure = install || action == "reinstall";
    const auto &folder = request.target.folder;
    const bool launching = configure || action == "start" || (action == "stop" && !request.command.isEmpty());
    if (action == "auto" || launching) {
        const auto access = folderAccess(folder);
        if (access == FolderAccess::Invalid)
            return "unsafe";
        if (access == FolderAccess::Writable && !request.writableConfirmed)
            return "changed";
    }
    if (launching) {
        QString checked;
        if (!Flowseal::serviceCommand(request.target, request.fingerprint, checked).isEmpty()
            || checked != request.command)
            return "changed";
    }
    if ((configure || action == "start") && WindowsProcess().probe() != Run::State::Off)
        return "conflict";
    Handle manager(OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | (install ? SC_MANAGER_CREATE_SERVICE : 0)),
                   CloseServiceHandle);
    if (!manager)
        return failure();
    const auto command = request.command.toStdWString();
    const auto display = (Service::guiLabel + request.target.strategy).toStdWString();
    if (install) {
        if (inspect().state != "missing")
            return "conflict";
        if (auto error = Flowseal::initializeLists(folder); !error.isEmpty())
            return error;
        Handle created(CreateServiceW(manager.get(), L"zapret", display.c_str(), SERVICE_QUERY_STATUS,
            SERVICE_WIN32_OWN_PROCESS, request.automatic ? SERVICE_AUTO_START : SERVICE_DEMAND_START,
            SERVICE_ERROR_NORMAL, command.c_str(),
            nullptr, nullptr, nullptr, nullptr, nullptr), CloseServiceHandle);
        return created ? QString() : failure();
    }

    const bool removing = action == "remove" || action == "rollback";
    const DWORD access = removing ? DELETE : action == "start" ? SERVICE_START
        : action == "stop" ? SERVICE_STOP : SERVICE_CHANGE_CONFIG;
    Handle service(OpenServiceW(manager.get(), L"zapret", SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG | access),
                   CloseServiceHandle);
    if (!service)
        return failure();
    DWORD pid = 0;
    const auto current = readService(service.get(), &pid);
    const auto owner = action == "reinstall" && !request.sourceFolder.isEmpty()
        ? request.sourceFolder : folder;
    if (current != request.expected || !current.belongsTo(owner))
        return "conflict";
    if (action == "stop" && current.state == "running") {
        // SCM may report STOPPED before the executable releases its driver handles.
        std::unique_ptr<void, decltype(&CloseHandle)> process(
            pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr, CloseHandle);
        SERVICE_STATUS status{};
        if (!ControlService(service.get(), SERVICE_CONTROL_STOP, &status))
            return failure();
        auto error = waitFor(service.get(), SERVICE_STOPPED);
        if (error.isEmpty() && process && WaitForSingleObject(process.get(), 5000) != WAIT_OBJECT_0)
            return "timeout";
        return error;
    }
    if (action == "manual" || action == "auto")
        return ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE,
            action == "auto" ? SERVICE_AUTO_START : SERVICE_DEMAND_START, SERVICE_NO_CHANGE,
            nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) ? QString() : failure();
    if (current.state != "stopped")
        return "conflict";
    if (removing) {
        if (!DeleteService(service.get()))
            return failure();
        service.reset();
        if (action == "remove" && !releaseDriver(manager.get(), request))
            return "driverKept";
        return {};
    }
    if (auto error = Flowseal::initializeLists(folder); !error.isEmpty())
        return error;
    if (action == "reinstall") {
        // Preserve the original manager's display name and its strategy marker.
        const bool updateMarker = current.flowseal && current.strategy != request.target.strategy;
        HKEY key = nullptr;
        if (updateMarker) {
            const auto code = RegOpenKeyExW(HKEY_LOCAL_MACHINE, serviceKey, 0, KEY_SET_VALUE, &key);
            if (code != ERROR_SUCCESS)
                return failure(code);
        }
        const auto close = qScopeGuard([&] { if (key) RegCloseKey(key); });
        const auto configureCommand = [&](const wchar_t *line) {
            return ChangeServiceConfigW(service.get(), SERVICE_NO_CHANGE, SERVICE_NO_CHANGE, SERVICE_NO_CHANGE,
                line, nullptr, nullptr, nullptr, nullptr, nullptr, current.flowseal ? nullptr : display.c_str());
        };
        if (!configureCommand(command.c_str()))
            return failure();
        if (updateMarker) {
            const auto stem = request.target.strategy.chopped(4).toStdWString();
            const auto code = RegSetValueExW(key, strategyValue, 0, REG_SZ,
                reinterpret_cast<const BYTE *>(stem.c_str()), DWORD((stem.size() + 1) * sizeof(wchar_t)));
            if (code != ERROR_SUCCESS) {
                if (!configureCommand(current.command.toStdWString().c_str()))
                    return "conflict";
                return failure(code);
            }
        }
        return {};
    }
    if (action != "start" || current.command != request.command)
        return "conflict";
    if (!StartServiceW(service.get(), 0, nullptr))
        return failure();
    return waitFor(service.get(), SERVICE_RUNNING);
}
