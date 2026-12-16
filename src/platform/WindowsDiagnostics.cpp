#include "WindowsDiagnostics.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <qt_windows.h>
#include <memory>

using namespace Diagnostics;

namespace {
QString systemDir()
{
    wchar_t path[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(path, MAX_PATH);
    return length && length < MAX_PATH ? QString::fromWCharArray(path, length) : QString();
}

QString status(SC_HANDLE manager, const wchar_t *name)
{
    auto service = OpenServiceW(manager, name, SERVICE_QUERY_STATUS);
    if (!service)
        return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST ? "missing" : "unknown";
    const auto cleanup = qScopeGuard([&] { CloseServiceHandle(service); });
    SERVICE_STATUS state{};
    if (!QueryServiceStatus(service, &state))
        return "unknown";
    if (state.dwCurrentState == SERVICE_RUNNING)
        return "running";
    return state.dwCurrentState == SERVICE_STOPPED ? "stopped" : "pending";
}

void services(System &result)
{
    result.bfe = result.driver = "unknown";
    auto manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_ENUMERATE_SERVICE);
    if (!manager)
        return;
    const auto cleanup = qScopeGuard([&] { CloseServiceHandle(manager); });
    result.bfe = status(manager, L"BFE");
    result.driver = status(manager, L"WinDivert");
    constexpr DWORD size = 256 * 1024;
    auto buffer = std::make_unique<BYTE[]>(size);
    DWORD resume = 0, needed = 0, count = 0;
    do {
        const auto ok = EnumServicesStatusExW(manager, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE,
                                             buffer.get(), size, &needed, &count, &resume, nullptr);
        if (!ok && (GetLastError() != ERROR_MORE_DATA || !count))
            return;
        const auto items = reinterpret_cast<ENUM_SERVICE_STATUS_PROCESSW *>(buffer.get());
        for (DWORD i = 0; i < count; ++i) {
            const auto name = QString::fromWCharArray(items[i].lpServiceName);
            const auto text = name + " " + QString::fromWCharArray(items[i].lpDisplayName);
            for (auto tag : {"Adguard", "Killer", "SmartByte", "GoodbyeDPI", "discordfix_zapret", "VPN"}) {
                if (text.contains(tag, Qt::CaseInsensitive))
                    result.conflicts << tag;
            }
            if (name == "TracSrvWrapper" || name == "EPWD")
                result.conflicts << "Check Point";
            if (text.contains("Intel", Qt::CaseInsensitive) && text.contains("Connectivity", Qt::CaseInsensitive)
                && text.contains("Network", Qt::CaseInsensitive))
                result.conflicts << "Intel Connectivity";
            if (text.contains("HappService", Qt::CaseInsensitive))
                result.conflicts << "VPN";
            if (name.compare("winws1", Qt::CaseInsensitive) == 0 || name.compare("winws2", Qt::CaseInsensitive) == 0)
                result.conflicts << "winws";
        }
        if (ok)
            break;
    } while (resume);
    result.conflicts.removeDuplicates();
    result.servicesKnown = true;
}

struct Reply {
    int code = -1;
    QByteArray data;
};

Reply execute(bool ping, const QStringList &args, const QByteArray &input, const std::atomic_bool &cancel)
{
    const auto dir = systemDir();
    if (dir.isEmpty() || cancel)
        return {};
    QProcess process;
    process.setWorkingDirectory(dir);
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
    });
    QElapsedTimer timer;
    timer.start();
    process.start(dir + (ping ? "/ping.exe" : "/curl.exe"), args);
    if (!process.waitForStarted(2000))
        return {};
    if (!input.isEmpty())
        process.write(input);
    process.closeWriteChannel();
    while (!process.waitForFinished(50)) {
        const bool expired = timer.elapsed() >= (ping ? 4000 : 7000);
        if (cancel || expired || process.bytesAvailable() > 65536 || process.state() == QProcess::NotRunning) {
            process.kill();
            process.waitForFinished(1000);
            return {expired ? 28 : -1, {}};
        }
    }
    if (process.exitStatus() != QProcess::NormalExit || process.bytesAvailable() > 65536)
        return {};
    return {process.exitCode(), process.readAllStandardOutput()};
}
} // namespace

System WindowsDiagnostics::inspect() const
{
    System result;
    services(result);
    DWORD enabled = 0, size = sizeof(enabled);
    const auto code = RegGetValueW(HKEY_CURRENT_USER, LR"(Software\Microsoft\Windows\CurrentVersion\Internet Settings)",
                                   L"ProxyEnable", RRF_RT_REG_DWORD, nullptr, &enabled, &size);
    result.proxy = code == ERROR_SUCCESS ? enabled ? "enabled" : "disabled"
                 : code == ERROR_FILE_NOT_FOUND ? "disabled" : "unknown";
    const auto dir = systemDir();
    result.curl = !dir.isEmpty() && QFileInfo(dir + "/curl.exe").isFile();
    result.ping = !dir.isEmpty() && QFileInfo(dir + "/ping.exe").isFile();
    return result;
}

QByteArray WindowsDiagnostics::suite(const std::atomic_bool &cancel) const
{
    const auto reply = execute(false, {"-q", "--silent", "--fail", "--max-time", "5", "--max-filesize", "65536",
        "https://hyperion-cs.github.io/dpi-checkers/ru/tcp-16-20/suite.v2.json"}, {}, cancel);
    return reply.code == 0 ? reply.data : QByteArray();
}

Outcome WindowsDiagnostics::check(const Check &check, const std::atomic_bool &cancel) const
{
    if (check.protocol == Protocol::Ping) {
        const auto reply = execute(true, {"-4", "-n", "1", "-w", "1000", check.host}, {}, cancel);
        if (reply.code < 0)
            return Outcome::ToolError;
        return reply.code == 0 && reply.data.contains("TTL=") ? Outcome::Ok
             : reply.code == 28 ? Outcome::Timeout : Outcome::Failed;
    }

    QStringList args{"-q", "--noproxy", "*", "--silent", "--output", "NUL",
                     "--max-time", check.dpi ? "5" : "4", "--connect-timeout", check.dpi ? "3" : "2",
                     "--write-out", "%{http_code} %{size_upload} %{size_download}"};
    QByteArray payload;
    if (check.dpi) {
        args << "--range" << "0-65535" << "--max-filesize" << "1048576" << "--data-binary" << "@-";
        payload.resize(65536);
        QRandomGenerator::system()->fillRange(reinterpret_cast<quint32 *>(payload.data()), 16384);
    } else {
        args << "--head";
    }
    if (check.protocol == Protocol::Http)
        args << "--http1.1";
    else {
        const auto version = check.protocol == Protocol::Tls12 ? "1.2" : "1.3";
        args << QString("--tlsv") + version << "--tls-max" << version;
    }
    args << "https://" + check.host;
    const auto reply = execute(false, args, payload, cancel);
    return curlOutcome(reply.code, reply.data, check.dpi);
}
