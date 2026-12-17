#include "updates/GuiInstall.h"
#include "platform/ServiceFolder.h"

#include <QCoreApplication>
#include <QDir>
#include <QLockFile>
#include <QProcess>
#include <QScopeGuard>
#include <QUuid>
#include <qt_windows.h>

namespace {
bool installer(const QString &app, const QString &kind, const QString &path)
{
    const auto dir = QDir::toNativeSeparators(app);
    if (kind == "exe")
        return QProcess::execute(path, {"/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/DIR=" + dir}) == 0;
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH || kind != "msi")
        return false;
    return QProcess::execute(QString::fromWCharArray(system) + "/msiexec.exe",
        {"/i", QDir::toNativeSeparators(path), "/qn", "/norestart", "INSTALL_ROOT=" + dir}) == 0;
}

bool startGui(const QString &dir, const QString &version)
{
    const auto event = "Local\\ZapretGUI.Update." + QUuid::createUuid().toString(QUuid::Id128);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, event.toStdWString().c_str());
    if (!ready)
        return false;
    const auto close = qScopeGuard([&] { CloseHandle(ready); });
    qint64 pid = 0;
    if (!QProcess::startDetached(dir + "/ZapretGUI.exe", {"--update-ready", event, version}, dir, &pid))
        return false;
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!process)
        return false;
    const auto release = qScopeGuard([&] { CloseHandle(process); });
    HANDLE handles[]{ready, process};
    // Never replace a live image on a slow startup or terminate an unrelated process.
    return WaitForMultipleObjects(2, handles, FALSE, INFINITE) == WAIT_OBJECT_0;
}
} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    const auto root = app.applicationDirPath();
    if (args.size() != 5 || !args[4].startsWith("Local\\ZapretGUI.Helper.") || !args[1].toUInt() || !args[2].startsWith("job-")
        || QFileInfo(args[2]).fileName() != args[2]
        || Service::inspectPath(root) != Service::FolderAccess::Protected)
        return 1;
    const auto job = root + "/" + args[2];
    const auto kind = args[3];
    QLockFile lock(root + "/running.lock");
    if (!lock.tryLock(0) || Service::inspectTree(job) != Service::FolderAccess::Protected)
        return 1;
    const auto pending = job + "/pair";
    const auto packages = Packages::read(pending);
    const auto dir = packages.folder;
    if (dir.isEmpty() || packageKind(dir) != kind || Service::inspectPath(dir) == Service::FolderAccess::Invalid)
        return 1;
    auto parent = OpenProcess(SYNCHRONIZE, FALSE, args[1].toUInt());
    if (!parent)
        return 1;
    const auto closeParent = qScopeGuard([&] { CloseHandle(parent); });
    const auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, args[4].toStdWString().c_str());
    if (!ready)
        return 1;
    const bool notified = SetEvent(ready);
    CloseHandle(ready);
    if (!notified || WaitForSingleObject(parent, 60000) != WAIT_OBJECT_0)
        return 1;
    const auto result = GuiInstall::apply(kind, dir, job,
        [&](const QString &type, const QString &path) { return installer(dir, type, path); },
        [&](const QString &version) { return startGui(dir, version); }, packages);
    const bool saved = result.isEmpty() && publishPair(pending, root + "/pair");
    if (saved || result == "restored")
        QDir(job).removeRecursively();
    if (!saved) {
        const bool ru = GetUserDefaultUILanguage() == 0x419;
        const auto text = result == "restored"
            ? (ru ? L"Обновление не удалось. Возвращена предыдущая версия." : L"Update failed. Previous version restored.")
            : result.isEmpty()
                ? (ru ? L"Не удалось сохранить пакет для отката." : L"Could not save the rollback package.")
                : (ru ? L"Не удалось восстановить GUI. Проверьте папку обновления." : L"Recovery failed. Check the update folder.");
        MessageBoxW(nullptr, (QString::fromWCharArray(text) + (result == "restored" ? "" : "\n" + job)).toStdWString().c_str(),
                    L"Zapret GUI", MB_ICONWARNING | MB_OK);
    }
    return saved ? 0 : 1;
}
