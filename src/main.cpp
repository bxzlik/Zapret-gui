#include "WindowChrome.h"

#include <QClipboard>
#include <QDir>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSysInfo>
#include <QUrl>
#include <QWindow>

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
    Q_INVOKABLE QString localPath(const QUrl &url) const
    {
        return QDir::toNativeSeparators(url.toLocalFile());
    }
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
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
    WindowChrome chrome;
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"platform", QVariant::fromValue(&platform)},
                                 {"chrome", QVariant::fromValue(&chrome)}});
    engine.loadFromModule("ZapretGui", "Main");
    auto *window = qobject_cast<QWindow *>(engine.rootObjects().value(0));
    if (!window)
        return 1;
    chrome.attach(window);
    window->show();
    return app.exec();
}

#include "main.moc"
