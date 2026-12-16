#include "core/Connection.h"
#include "core/ListEditor.h"
#include "core/ProcessController.h"

#include <QCryptographicHash>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTest>
#include <QThread>
#include <filesystem>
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

// This target never links the Windows process backend.
class FakeProcess final : public Run::Backend
{
public:
    using State = Run::State;
    std::atomic<State> external{State::Off};
    std::atomic<State> launchResult{State::Running};
    std::atomic<State> stopResult{State::Off};
    std::atomic_bool exited{false};
    std::atomic_int attempts{0};
    std::atomic_int starts{0};
    std::atomic_int stops{0};

    State probe() const override { return external; }
    State run(const Run::Target &target, const std::atomic_bool &stop,
              const std::function<void()> &ready) override
    {
        ++attempts;
        if (external != State::Off)
            return external;
        if (target.executable != "bin/winws2.exe" || !target.valid())
            return State::LaunchFailed;
        if (launchResult != State::Running)
            return launchResult;
        ++starts;
        ready();
        while (!stop) {
            if (exited)
                return State::UnexpectedExit;
            QThread::msleep(5);
        }
        ++stops;
        return stopResult;
    }
};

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
        if (QTest::currentDataTag())
            folder += "-" + QString::fromUtf8(QTest::currentDataTag());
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

    void listValidation()
    {
        ListDocument doc;
        const QByteArray original = QByteArray::fromHex("efbbbf") +
            "# комментарий\r\n^example.org\n\r\nExample.ORG # note\r\nlegacy";
        QCOMPARE(doc.parse(original, false), "");
        QCOMPARE(doc.issues, 1);
        QCOMPARE(doc.append("valid.org\nEXAMPLE.org.", false), "duplicate");
        QCOMPARE(doc.errorLine, 2);
        QCOMPARE(doc.append("https://example.net", false), "domain");
        QCOMPARE(doc.append("192.0.2.1", false), "domain");
        QCOMPARE(doc.append("test.org\nTEST.ORG", false), "duplicate");
        QCOMPARE(doc.bytes, original);
        doc.remove(4, false);
        QCOMPARE(doc.append("other.example\n# конец", false), "");
        QCOMPARE(doc.bytes, original.chopped(6) + "other.example\r\n# конец\r\n");
        QCOMPARE(doc.parse("\xff\xfe", false), "encoding");
        QCOMPARE(doc.parse("192.0.2.1\n2001:db8::1\n", true), "");
        QCOMPARE(doc.append("192.0.2.1/32", true), "duplicate");
        QCOMPARE(doc.append("2001:0db8::1/128", true), "duplicate");
        QCOMPARE(doc.append("192.0.2.3/24\n192.0.2.0/24", true), "duplicate");
        for (const auto *invalid : {"1", "1.2.3", "300.2.3.4", "1.2.3.4/33", "::1/129", "host.test"})
            QCOMPARE(doc.append(invalid, true), "ip");
        QCOMPARE(doc.append("::/0\n203.0.113.113/32", true), "");
    }

    void listFiles()
    {
        const auto path = folder + "/lists/list-general-user.txt";
        const auto backup = path + ".zapretgui.bak";
        const QByteArray first = "# first\r\nabc.example\r\n";
        const QByteArray second = "def.example\n";
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::save(path, {}, first), "");
        QVERIFY(!QFile::exists(backup));
        QCOMPARE(ListFiles::save(path, {}, second), "conflict");
        QCOMPARE(ListFiles::save(path, first, second), "");
        QCOMPARE(ListFiles::read(backup, data), "");
        QCOMPARE(data.value_or(""), first);
        QCOMPARE(ListFiles::save(path, first, "changed"), "conflict");
        QCOMPARE(ListFiles::read(path, data), "");
        QCOMPARE(data.value_or(""), second);
        QCOMPARE(ListFiles::save(path, second, first), "");
        QCOMPARE(ListFiles::read(backup, data), "");
        QCOMPARE(data.value_or(""), second);
        QCOMPARE(ListFiles::exportNew(path, "overwrite"), "exportFailed");
        QCOMPARE(ListFiles::exportNew(path + ":stream.txt", first), "unsafe");
        QCOMPARE(ListFiles::exportNew(folder + "/../escape.txt", first), "unsafe");
        QCOMPARE(ListFiles::exportNew(folder + "/test.bat", first), "unsafe");
        const QString alias = folder + "/alias.txt";
        std::error_code error;
        std::filesystem::create_hard_link(path.toStdWString(), alias.toStdWString(), error);
        QVERIFY(!error);
        QCOMPARE(ListFiles::read(alias, data), "unsafe");
        QCOMPARE(ListFiles::save(path, first, second), "unsafe");
        QVERIFY(QFile::remove(alias));
        QFile locked(path);
        QVERIFY(locked.open(QIODevice::ReadOnly));
        QCOMPARE(ListFiles::save(path, first, second), "write");
        locked.close();
        QCOMPARE(ListFiles::read(backup, data), "");
        QCOMPARE(data.value_or(""), second);
        QVERIFY(QFile::remove(backup));
        QVERIFY(QDir().mkdir(backup));
        QCOMPARE(ListFiles::save(path, first, second), "backup");
        QCOMPARE(ListFiles::read(path, data), "");
        QCOMPARE(data.value_or(""), first);
        QVERIFY(QDir(folder + "/lists").entryList({"*.tmp"}, QDir::Files).isEmpty());
    }

    void listEditor()
    {
        ListEditor editor;
        const auto path = folder + "/lists/list-general-user.txt";
        const auto input = folder + "/input.txt";
        const auto output = folder + "/output.txt";
        editor.open(folder, 0);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(editor.ready() && editor.missing());
        QVERIFY(!QFile::exists(path));
        editor.add("one.example\nTwo.example");
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.rowCount(), 2);
        QVERIFY(editor.canSave());
        editor.save();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "saved");
        QVERIFY(!editor.dirty());
        editor.search("TWO");
        QCOMPARE(editor.rowCount(), 1);
        editor.removeRowAt(0);
        QTRY_VERIFY(!editor.busy());
        editor.search("");
        QCOMPARE(editor.data(editor.index(0), Qt::DisplayRole).toString(), "one.example");
        writeFile(input, "bad\nthree.example");
        editor.importFile(QUrl::fromLocalFile(input));
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "domain");
        QCOMPARE(editor.rowCount(), 1);
        writeFile(input, "# comment\nthree.example");
        editor.importFile(QUrl::fromLocalFile(input));
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.rowCount(), 3);
        editor.save();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "saved");
        editor.restore();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "restored");
        QVERIFY(editor.dirty());
        QCOMPARE(editor.rowCount(), 2);
        editor.save();
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "saved");
        editor.removeRowAt(0);
        QTRY_VERIFY(!editor.busy());
        editor.removeRowAt(0);
        QTRY_VERIFY(!editor.busy());
        QVERIFY(!editor.canSave());
        editor.add("new.example");
        QTRY_VERIFY(!editor.busy());
        writeFile(path, "outside.example\r\n");
        QTRY_VERIFY(editor.conflict());
        QVERIFY(!editor.canSave());
        editor.exportFile(QUrl::fromLocalFile(output));
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "exported");
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(output, data), "");
        QCOMPARE(data.value_or(""), "new.example\r\n");
        editor.open(folder, 0);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.data(editor.index(0), Qt::DisplayRole).toString(), "outside.example");
        QVERIFY(!editor.dirty() && !editor.conflict());
        editor.close();
        QVERIFY(!editor.ready());
        for (int i = 1; i < ListDocument::names.size(); ++i) {
            editor.open(folder, i);
            QTRY_VERIFY(!editor.busy());
            QVERIFY(editor.ready());
            QCOMPARE(editor.missing(), i < 3);
            editor.add(i % 3 == 2 ? "2001:db8::1" : "test.example");
            QTRY_VERIFY(!editor.busy());
            QVERIFY(editor.canSave());
            editor.save();
            QTRY_VERIFY(!editor.busy());
            QCOMPARE(editor.message(), "saved");
        }
        writeFile(path, "\xff\xfe");
        editor.open(folder, 0);
        QTRY_VERIFY(!editor.busy());
        QCOMPARE(editor.message(), "encoding");
        QVERIFY(!editor.ready() && !editor.canSave());
    }

    void ui_data()
    {
        QTest::addColumn<int>("theme");
        QTest::addColumn<int>("language");
        QTest::newRow("dark") << 1 << 0;
        QTest::newRow("light") << 2 << 1;
        QTest::newRow("auto") << 0 << 0;
    }

    void prepare(Connection &connection, ProcessController &controller)
    {
        connection.check(QUrl::fromLocalFile(folder));
        QTRY_VERIFY(connection.stage().isEmpty());
        connection.choose("general.bat");
        QTRY_VERIFY(controller.canToggle());
    }

    void lifecycle()
    {
        Connection c;
        FakeProcess fake;
        {
            ProcessController p(c, fake);
            prepare(c, p);
            p.toggle();
            p.toggle();
            p.restart();
            QCOMPARE(p.status(), "Starting");
            QTRY_VERIFY(p.running());
            QCOMPARE(fake.starts.load(), 1);
            c.check(QUrl::fromLocalFile(folder + "/bin"));
            c.choose("general (ALT2).bat");
            c.refresh();
            QVERIFY(c.stage().isEmpty());
            QCOMPARE(c.strategy(), "general.bat");
            p.restart();
            p.restart();
            p.toggle();
            QCOMPARE(p.status(), "Restarting");
            QTRY_VERIFY(p.running());
            QCOMPARE(fake.starts.load(), 2);
            QCOMPARE(fake.stops.load(), 1);
            fake.external = Run::State::Service;
            p.toggle();
            p.toggle();
            QCOMPARE(p.status(), "Stopping");
            QTRY_COMPARE(p.status(), "Service");
            QCOMPARE(fake.stops.load(), 2);
            QVERIFY(!p.canToggle());
            fake.external = Run::State::Off;
            p.checkStatus();
            QTRY_VERIFY(p.canToggle());
            p.toggle();
            QTRY_VERIFY(p.running());
        }
        QCOMPARE(fake.stops.load(), 3);
    }

    void externalInstance()
    {
        Connection c;
        FakeProcess fake;
        ProcessController p(c, fake);
        prepare(c, p);
        fake.external = Run::State::External;
        p.checkStatus();
        QTRY_COMPARE(p.status(), "External");
        p.toggle();
        p.restart();
        QCOMPARE(fake.attempts.load(), 0);
        fake.external = Run::State::Unavailable;
        p.checkStatus();
        QTRY_COMPARE(p.status(), "Unavailable");
        QVERIFY(!p.canToggle());
        fake.external = Run::State::Off;
        p.checkStatus();
        QTRY_VERIFY(p.canToggle());
        p.toggle();
        fake.external = Run::State::Service; // Service appeared during file validation.
        QTRY_COMPARE(p.status(), "Service");
        QCOMPARE(fake.starts.load(), 0);
        QCOMPARE(fake.stops.load(), 0);
    }

    void processErrors()
    {
        Connection c;
        FakeProcess fake;
        ProcessController p(c, fake);
        prepare(c, p);
        fake.launchResult = Run::State::Denied;
        p.toggle();
        QTRY_COMPARE(p.status(), "Denied");
        QVERIFY(!p.locked());
        fake.launchResult = Run::State::EarlyExit;
        p.toggle();
        QTRY_COMPARE(p.status(), "EarlyExit");
        fake.launchResult = Run::State::Timeout;
        p.toggle();
        QTRY_COMPARE(p.status(), "Timeout");
        fake.launchResult = Run::State::Running;
        p.toggle();
        QTRY_VERIFY(p.running());
        fake.exited = true;
        QTRY_COMPARE(p.status(), "UnexpectedExit");
        fake.exited = false;
        p.toggle();
        QTRY_VERIFY(p.running());
        fake.stopResult = Run::State::StopFailed;
        p.restart();
        QTRY_COMPARE(p.status(), "StopFailed");
        QCOMPARE(fake.starts.load(), 2);
    }

    void validateBeforeStart()
    {
        Connection c;
        FakeProcess fake;
        ProcessController p(c, fake);
        prepare(c, p);
        writeFile(folder + "/general.bat", "replacement");
        p.toggle();
        QTRY_VERIFY(!p.locked());
        QCOMPARE(c.message(), "changed");
        QVERIFY(!p.canToggle());
        QCOMPARE(fake.attempts.load(), 0);
        c.choose("general.bat");
        QTRY_VERIFY(p.canToggle());
        p.toggle();
        QTRY_VERIFY(p.running());
        QVERIFY(QFile::remove(folder + "/bin/winws2.exe"));
        p.restart();
        QTRY_VERIFY(!p.locked());
        QCOMPARE(c.message(), "missing");
        QCOMPARE(fake.starts.load(), 1);
        Run::Target target{folder, "general (ALT).bat", "bin/winws2.exe"};
        QVERIFY(target.valid());
        for (const auto *name : {"general%PATH%.bat", "general&other.bat", "../general.bat", "service.bat"}) {
            target.strategy = name;
            QVERIFY(!target.valid());
        }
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
        FakeProcess fake;
        ProcessController process(connection, fake);
        ListEditor lists;
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"platform", QVariant::fromValue(this)}, {"chrome", QVariant::fromValue(this)},
                                     {"lists", QVariant::fromValue(&lists)},
                                     {"process", QVariant::fromValue(&process)},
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
        QVERIFY(menu->mapToScene({0, 0}).y() > 0);
        QVERIFY(menu->mapToScene({0, menu->height()}).y() < button->mapToScene({0, 0}).y());
        for (int i = 0; i < 15; ++i)
            QTest::keyClick(window, Qt::Key_Down);
        capture("menu");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(connection.strategy(), connection.strategies().at(15));
        capture("ready");
        auto *power = window->findChild<QQuickItem *>("power");
        auto *restart = window->findChild<QQuickItem *>("restart");
        QVERIFY(power && restart);
        QTRY_VERIFY(power->isEnabled());
        power->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(process.running());
        QVERIFY(restart->isVisible());
        QVERIFY(!button->isEnabled());
        capture("running");
        QTest::keyClick(window, Qt::Key_2, Qt::ControlModifier);
        QTRY_VERIFY(window->findChild<QQuickItem *>("listInput"));
        QTRY_VERIFY(!lists.busy());
        QVERIFY(lists.ready());
        QCOMPARE(lists.rowCount(), 0);
        capture("emptyList");
        auto *input = window->findChild<QQuickItem *>("listInput");
        input->forceActiveFocus();
        input->setProperty("text", "one.example\ntwo.example\n# comment\n^three.example");
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!lists.busy());
        QTRY_COMPARE(lists.rowCount(), 4);
        QTRY_VERIFY(input->property("text").toString().isEmpty());
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        auto *guard = window->findChild<QObject *>("discardChanges");
        QVERIFY(guard);
        QTRY_VERIFY(guard->property("opened").toBool());
        QCOMPARE(window->property("page").toInt(), 1);
        capture("guard");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guard->property("visible").toBool());
        QTest::keyClick(window, Qt::Key_S, Qt::ControlModifier);
        QTRY_COMPARE(lists.message(), "saved");
        capture("lists");
        QCOMPARE(fake.starts.load(), 1);
        QTest::keyClick(window, Qt::Key_F, Qt::ControlModifier);
        auto *search = window->findChild<QQuickItem *>("listSearch");
        QVERIFY(search && search->hasActiveFocus());
        search->setProperty("text", "two");
        QCOMPARE(lists.rowCount(), 1);
        input->setProperty("text", "bad");
        input->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(lists.message(), "domain");
        capture("invalid");
        QVERIFY(!window->close());
        QTRY_VERIFY(guard->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guard->property("visible").toBool());
        input->setProperty("text", "");
        auto *selector = window->findChild<QQuickItem *>("listType");
        QVERIFY(selector);
        selector->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTest::qWait(220);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(lists.indexOfFile(), 2);
        QTRY_VERIFY(!lists.busy());
        input->setProperty("text", "2001:db8::/32\n192.0.2.0/24");
        capture("multi");
        input->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(lists.rowCount(), 2);
        auto *rows = window->findChild<QQuickItem *>("listRows");
        QVERIFY(rows);
        rows->forceActiveFocus();
        rows->setProperty("currentIndex", 0);
        QTest::keyClick(window, Qt::Key_Delete);
        QTRY_COMPARE(lists.rowCount(), 1);
        QCOMPARE(lists.data(lists.index(0), Qt::DisplayRole).toString(), "192.0.2.0/24");
        QStringList addresses;
        for (int i = 1; i <= 200; ++i)
            addresses.append("198.51.100." + QString::number(i));
        lists.add(addresses.join('\n'));
        QTRY_COMPARE(lists.rowCount(), 201);
        rows->forceActiveFocus();
        rows->setProperty("currentIndex", 150);
        QTRY_VERIFY(rows->property("contentY").toReal() > 4000);
        const auto top = rows->property("contentY").toReal();
        QTest::keyClick(window, Qt::Key_Delete);
        QTRY_COMPARE(lists.rowCount(), 200);
        QTest::qWait(100);
        QCOMPARE(rows->property("currentIndex").toInt(), 150);
        QVERIFY(qAbs(rows->property("contentY").toReal() - top) < 40);
        QCOMPARE(lists.data(lists.index(150), Qt::DisplayRole).toString(), "198.51.100.151");
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QTRY_VERIFY(guard->property("opened").toBool());
        auto *discard = window->findChild<QQuickItem *>("discardList");
        QVERIFY(discard);
        discard->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(window->property("page").toInt(), 0);
        power = window->findChild<QQuickItem *>("power");
        restart = window->findChild<QQuickItem *>("restart");
        QVERIFY(power && restart);
        restart->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(fake.starts.load(), 2);
        QTRY_VERIFY(process.running());
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        power->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_COMPARE(process.status(), "Off");
        const auto center = power->mapToScene({power->width() / 2, power->height() / 2}).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
        QCOMPARE(process.status(), "Off");
        QCOMPARE(fake.starts.load(), 2);
        fake.external = Run::State::External;
        process.checkStatus();
        QTRY_COMPARE(process.status(), "External");
        QVERIFY(!power->isEnabled());
        capture("external");
        fake.external = Run::State::Off;
        process.checkStatus();
        QTRY_VERIFY(power->isEnabled());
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
