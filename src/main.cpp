#include "WindowChrome.h"
#include "updates/UpdateChannel.h"
#include "core/Connection.h"
#include "core/DiagnosticsController.h"
#include "platform/WindowsDiagnostics.h"
#include "core/FlowsealController.h"
#include "core/ListEditor.h"
#include "platform/WindowsProcess.h"
#include "platform/WindowsService.h"
#include "platform/Instance.h"
#include "platform/ProtectedDriverCache.h"
#include "platform/Startup.h"

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSysInfo>
#include <QWindow>
#include <qt_windows.h>
#include <shlobj.h>

class Platform final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString systemName READ systemName CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)

public:
    using QObject::QObject;

    QString systemName() const { return QSysInfo::prettyProductName(); }
    QString qtVersion() const { return QString::fromLatin1(qVersion()); }

    Q_INVOKABLE void copyText(const QString &text) const
    {
        QGuiApplication::clipboard()->setText(text);
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    const auto args = app.arguments();
    const bool updated = args.size() == 4 && args[1] == "--update-ready"
        && args[2].startsWith("Local\\ZapretGUI.Update.");
    if (updated && args[3] != APP_VERSION)
        return 1;
    Instance instance(L"Local\\ZapretGUI.ShowWindow");
    if (!instance.primary())
        return instance.notified() ? 0 : 1;
    app.setOrganizationName("ZapretGUI");
    app.setApplicationName("Zapret GUI");
    app.setApplicationVersion(APP_VERSION);
    app.setWindowIcon(QIcon(":/assets/mark.svg"));
    QQuickStyle::setStyle("Basic");

    for (const auto *weight : {"Regular", "Medium", "Bold"}) {
        const auto font = QStringLiteral(":/assets/fonts/Inter-%1.ttf").arg(weight);
        if (QFontDatabase::addApplicationFont(font) < 0)
            qWarning() << "Font unavailable" << font;
    }
    QFont font("Inter");
    font.setPixelSize(14);
    app.setFont(font);

    Platform platform;
    PWSTR programs = nullptr;
    QString programFiles;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &programs))) {
        programFiles = QDir::fromNativeSeparators(QString::fromWCharArray(programs));
        CoTaskMemFree(programs);
    }
    ProtectedDriverCache driverCache(programFiles);
    Connection connection(programFiles.isEmpty() ? QString() : programFiles + "/ZapretGUI/releases", &driverCache);
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    FlowsealController controls(length && length < MAX_PATH
        ? QString::fromWCharArray(system) + "/drivers/etc/hosts" : QString());
    ListEditor lists;
    WindowsProcess backend;
    ProcessController process(connection, backend);
    WindowsService services;
    ServiceController service(connection, process, services);
    UpdateChannel guiUpdates(programFiles);
    QObject::connect(&guiUpdates, &UpdateChannel::exiting, &app, [] { QCoreApplication::exit(0); });
    UpdateChannel flowUpdates(programFiles, &connection, &service);
    WindowsDiagnostics tools;
    DiagnosticsController diagnostics(connection, process, service, backend, tools);
    QSettings run(R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)", QSettings::NativeFormat);
    Startup startup(run, app.applicationDirPath() + "/ZapretStartup.exe");
    WindowChrome chrome;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"platform", QVariant::fromValue(&platform)},
                                 {"diagnosticsModel", QVariant::fromValue(&diagnostics)},
                                 {"service", QVariant::fromValue(&service)},
                                 {"startup", QVariant::fromValue(&startup)},
                                 {"guiUpdates", QVariant::fromValue(&guiUpdates)},
                                 {"flowUpdates", QVariant::fromValue(&flowUpdates)},
                                 {"nativeTray", true},
                                 {"lists", QVariant::fromValue(&lists)},
                                 {"controls", QVariant::fromValue(&controls)},
                                 {"connection", QVariant::fromValue(&connection)},
                                 {"process", QVariant::fromValue(&process)},
                                 {"chrome", QVariant::fromValue(&chrome)}});
    engine.loadFromModule("ZapretGui", "Main");
    auto *window = qobject_cast<QWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;
    chrome.attach(window);
    QObject::connect(&instance, &Instance::requested, window, [window] {
        QMetaObject::invokeMethod(window, "restoreWindow");
    });
    if (!window->property("startHidden").toBool())
        window->show();
    if (updated) {
        if (const auto ready = OpenEventW(EVENT_MODIFY_STATE, FALSE, args[2].toStdWString().c_str())) {
            SetEvent(ready);
            CloseHandle(ready);
        }
    }
    guiUpdates.start();
    flowUpdates.start();
    return app.exec();
}

#include "main.moc"
