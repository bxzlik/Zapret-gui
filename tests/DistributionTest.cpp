#include "core/Connection.h"

#include <QCryptographicHash>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTest>
#include <miniz.h>

static const QStringList files{
    "service.bat", "bin/winws2.exe", "bin/WinDivert.dll", "bin/WinDivert64.sys", "bin/cygwin1.dll",
    "lua/zapret-lib.lua", "lua/zapret-antidpi.lua", "lists/list-general.txt", "lists/list-exclude.txt",
    "lists/ipset-all.txt", "utils/targets.txt", "general.bat", "general (ALT10).bat", "general (ALT2).bat",
    "helper.bat"
};

static QByteArray sample(const QString &name)
{
    return name == "service.bat" ? "set \"LOCAL_VERSION=2.0.0\"\r\n" : "fixture";
}

static void writeFile(const QString &path, const QByteArray &data)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}

static QByteArray archive(const QStringList &names)
{
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 0))
        return {};
    for (const auto &name : names) {
        const auto data = sample(name.section('/', -1));
        if (!mz_zip_writer_add_mem(&zip, name.toUtf8(), data.constData(), data.size(), MZ_DEFAULT_COMPRESSION)) {
            mz_zip_writer_end(&zip);
            return {};
        }
    }
    void *ptr = nullptr;
    size_t size = 0;
    mz_zip_writer_finalize_heap_archive(&zip, &ptr, &size);
    QByteArray bytes(static_cast<char *>(ptr), size);
    mz_free(ptr);
    mz_zip_writer_end(&zip);
    return bytes;
}

static Release releaseFor(const QByteArray &data)
{
    Release r;
    r.size = data.size();
    r.digest = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    return r;
}

class DistributionTest : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString systemName READ systemName CONSTANT)
    Q_PROPERTY(QString qtVersion READ systemName CONSTANT)
    QTemporaryDir temp;
    QString folder;

public:
    QString systemName() const { return "Test"; }

private slots:
    void initTestCase()
    {
        QVERIFY(temp.isValid());
        QCoreApplication::setOrganizationName("ZapretGuiTests");
        QCoreApplication::setApplicationName("Isolated");
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
        QQuickStyle::setStyle("Basic");
        for (const auto *weight : {"Regular", "Medium", "Bold"})
            QVERIFY(QFontDatabase::addApplicationFont(QString(":/assets/fonts/Inter-%1.ttf").arg(weight)) >= 0);
        QFont font("Inter");
        font.setPixelSize(14);
        QGuiApplication::setFont(font);
    }

    void init()
    {
        QSettings().clear();
        folder = temp.filePath(QTest::currentTestFunction());
        for (const auto &name : files)
            writeFile(folder + "/" + name, sample(name));
    }

    void inspect()
    {
        const std::atomic_bool stop{false};
        auto result = inspectFolder(folder, stop);
        QCOMPARE(result.error, "");
        QCOMPARE(result.version, "2.0.0");
        QCOMPARE(result.strategies, QStringList({"general.bat", "general (ALT2).bat", "general (ALT10).bat"}));
        writeFile(folder + "/service.bat", "rem no version");
        result = inspectFolder(folder, stop);
        QVERIFY(result.version.isEmpty());
        QVERIFY(result.error.isEmpty());
        QVERIFY(QFile::remove(folder + "/bin/winws2.exe"));
        result = inspectFolder(folder, stop);
        QCOMPARE(result.error, "missing");
        QVERIFY(result.detail.contains("winws2.exe"));
    }

    void remember()
    {
        QSettings().setValue("Interface/folder", QUrl::fromLocalFile(folder));
        {
            Connection c;
            QTRY_VERIFY(c.stage().isEmpty());
            QCOMPARE(c.strategies().size(), 3);
            c.choose("general.bat");
            QTRY_VERIFY(c.stage().isEmpty());
            QCOMPARE(c.strategy(), "general.bat");
            c.check(QUrl::fromLocalFile(temp.filePath("absent")));
            QTRY_VERIFY(c.stage().isEmpty());
            QCOMPARE(c.message(), "folder");
            QCOMPARE(c.strategy(), "general.bat");
            c.refresh();
            c.cancel();
            QTRY_VERIFY(c.stage().isEmpty());
            QCOMPARE(c.message(), "cancelled");
            QCOMPARE(c.strategy(), "general.bat");
        }
        Connection reopened;
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.strategy(), "general.bat");
        writeFile(folder + "/general.bat", "changed");
        reopened.refresh();
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.message(), "changed");
        QVERIFY(reopened.strategy().isEmpty());
        const auto moved = folder + "-moved";
        QVERIFY(QDir().rename(folder, moved));
        reopened.refresh();
        QTRY_VERIFY(reopened.stage().isEmpty());
        QVERIFY(reopened.strategies().isEmpty());
        reopened.check(QUrl::fromLocalFile(moved));
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.strategies().size(), 3);
        QCOMPARE(reopened.folder(), QDir::toNativeSeparators(moved));
    }

    void metadata()
    {
        QByteArray json = R"({"tag_name":"2.0.0","assets":[{"name":"zapret-discord-youtube-2.0.0.zip","size":12,"browser_download_url":"https://github.com/Flowseal/zapret-discord-youtube/releases/download/2.0.0/zapret-discord-youtube-2.0.0.zip","digest":"sha256:HASH"}]})";
        QCOMPARE(Release::parse(json).error, "digest");
        json.replace("HASH", QByteArray(64, 'a'));
        QVERIFY(Release::parse(json).error.isEmpty());
        json.replace("github.com", "example.org");
        QCOMPARE(Release::parse(json).error, "release");
    }

    void extract()
    {
        const std::atomic_bool stop{false};
        const auto base = temp.filePath("releases");
        QStringList wrapped;
        for (const auto &name : files)
            wrapped << "release/" + name;
        const auto data = archive(wrapped);
        QVERIFY(!data.isEmpty());
        auto r = releaseFor(data);
        {
            const auto result = r.unpack(data, base, stop);
            QCOMPARE(result.error, "");
            QCOMPARE(result.strategies.size(), 3);
            QCOMPARE(result.version, "2.0.0");
            QVERIFY(result.folder.startsWith(base + "/"));
        }
        QCOMPARE(r.unpack("bad", base, stop).error, "hash");
        auto modified = data;
        modified[0] = 'X';
        QCOMPARE(r.unpack(modified, base, stop).error, "hash");
        QCOMPARE(releaseFor("bad").unpack("bad", base, stop).error, "archive");
        QCOMPARE(r.unpack(data, base, std::atomic_bool{true}).error, "cancelled");
        for (const auto *name : {"../escape", "a/../../escape", "dir\\..\\escape", "NUL.txt",
                                 "a.txt:stream", "dir. /x", "C:/file", "GENERAL.BAT"}) {
            const auto bad = archive({"general.bat", name});
            QVERIFY(!bad.isEmpty());
            QCOMPARE(releaseFor(bad).unpack(bad, base, stop).error, "unsafe");
        }
        QVERIFY(QDir(base).isEmpty());
        auto link = archive({"link"});
        const auto header = link.indexOf("PK\x01\x02");
        QVERIFY(header >= 0);
        link[header + 41] = char(0xa0); // Unix symlink in the central directory.
        QCOMPARE(releaseFor(link).unpack(link, base, stop).error, "unsafe");
        QVERIFY(QDir(base).isEmpty());
    }

    void ui_data()
    {
        QTest::addColumn<int>("theme");
        QTest::addColumn<int>("language");
        QTest::newRow("dark") << 1 << 0;
        QTest::newRow("light") << 2 << 1;
        QTest::newRow("auto") << 0 << 0;
    }

    void ui()
    {
        QFETCH(int, theme);
        QFETCH(int, language);
        QSettings settings;
        settings.setValue("Interface/appearance", theme);
        settings.setValue("Interface/language", language);
        for (int i = 11; i <= 30; ++i)
            writeFile(folder + QString("/general (ALT%1).bat").arg(i), "test");

        Connection connection;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"platform", QVariant::fromValue(this)}, {"chrome", QVariant::fromValue(this)},
                                     {"connection", QVariant::fromValue(&connection)}});
        engine.loadFromModule("ZapretGui", "Main");
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
        QVERIFY(window);
        if (theme != 1)
            window->resize(690, 500);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        auto capture = [&](const QString &state) {
            const auto dir = qEnvironmentVariable("ZAPRET_TEST_SHOTS");
            if (!dir.isEmpty()) {
                QTest::qWait(220);
                QVERIFY(window->grabWindow().save(dir + "/" + QString::number(theme) + state + ".png"));
            }
        };
        capture("initial");
        auto *title = window->findChild<QQuickItem *>("greeting");
        QVERIFY(title);
        QCOMPARE(title->property("text").toString(), language ? "Connect Zapret" : "Подключите Zapret");
        connection.check(QUrl::fromLocalFile(folder));
        QTRY_VERIFY(connection.stage().isEmpty());
        auto *button = window->findChild<QQuickItem *>("strategy");
        QVERIFY(button && button->isVisible());
        button->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        auto *popup = window->findChild<QObject *>("strategies");
        QVERIFY(popup);
        QTRY_VERIFY(popup->property("opened").toBool());
        auto *menu = popup->property("contentItem").value<QQuickItem *>();
        QVERIFY(menu);
        QVERIFY(menu->mapToScene({0, 0}).y() > button->mapToScene({0, button->height()}).y());
        for (int i = 0; i < 15; ++i)
            QTest::keyClick(window, Qt::Key_Down);
        capture("menu");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(connection.strategy(), connection.strategies().at(15));
        capture("ready");
        connection.check(QUrl::fromLocalFile(folder + "/bin"));
        QTRY_VERIFY(connection.stage().isEmpty());
        QCOMPARE(connection.message(), "missing");
        QVERIFY(window->findChild<QQuickItem *>("feedback")->isVisible());
        capture("error");
        auto *themeButton = window->findChild<QQuickItem *>("themeMenu");
        QVERIFY(themeButton);
        themeButton->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        auto *themeMenu = window->findChild<QObject *>("choices");
        QVERIFY(themeMenu);
        QTRY_VERIFY(themeMenu->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(themeMenu->property("current").toInt(), (theme + 1) % 3);
        window->setProperty("page", 3);
        QTRY_VERIFY(window->findChild<QQuickItem *>("copyDetails"));
        window->close();
    }

    void github()
    {
        if (!qEnvironmentVariableIsSet("ZAPRET_TEST_GITHUB"))
            QSKIP("Opt in to the live release check with ZAPRET_TEST_GITHUB");
        Connection c(temp.filePath("download"));
        c.download();
        c.cancel();
        QTRY_COMPARE(c.message(), "cancelled");
        QVERIFY(c.strategies().isEmpty());
        c.download();
        QTRY_VERIFY_WITH_TIMEOUT(c.stage().isEmpty(), 90000);
        QVERIFY2(c.message().isEmpty(), qPrintable(c.message() + " " + c.detail()));
        QVERIFY(!c.strategies().isEmpty());
        QCOMPARE(c.progress(), 100);
        QVERIFY(QFileInfo::exists(c.folder() + "/service.bat"));
        c.choose(c.strategies().first());
        QTRY_VERIFY(c.stage().isEmpty());
        Connection reopened;
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.strategy(), c.strategies().first());
        qInfo() << "Verified release" << c.version() << c.strategies().size() << "strategies";
    }
};

QTEST_MAIN(DistributionTest)
#include "DistributionTest.moc"
