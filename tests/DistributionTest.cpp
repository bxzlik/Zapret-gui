#include "core/Connection.h"
#include "updates/UpdateChannel.h"
#include "updates/GuiInstall.h"
#include "updates/FlowMigration.h"
#include "core/DiagnosticsController.h"
#include <QJsonDocument>
#include "core/FlowsealController.h"
#include "core/ListEditor.h"
#include "core/ProcessController.h"
#include "core/ServiceController.h"
#include "platform/Instance.h"
#include "platform/ProtectedDriverCache.h"
#include "platform/DriverCleanup.h"
#include "platform/Startup.h"
#include "platform/ServiceFolder.h"
#include "zapret/ServiceCommand.h"

#include <QCryptographicHash>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
#include <QSignalSpy>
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
    if (name == "service.bat")
        return "set \"LOCAL_VERSION=2.0.0\"\r\n"
               "set bin=winws2.exe\nset game=utils\\game_filter.enabled\nset ws=utils\\youtube_ws.enabled\n"
               "set updates=utils\\check_updates.enabled\nset list=lists\\ipset-all.txt\n"
               "set discord=ACTIVE_DISCORD_UDP.bin\nset games=ACTIVE_GAME_UDP.bin\n";
    if (name.startsWith("general") && name.endsWith(".bat"))
        return "start \"Test\" /min \"%BIN%winws2.exe\" --test";
    return "fixture";
}

static void writeFile(const QString &path, const QByteArray &data)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).path()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}

static QByteArray archive(const QStringList &names, const QMap<QString, QByteArray> &overrides = {})
{
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 0))
        return {};
    for (const auto &name : names) {
        const auto data = overrides.value(name, sample(name.section('/', -1)));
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

struct TestCache final : DriverCache {
    QMap<QString, QByteArray> hashes;
    bool writable = true;
    QByteArray read(const QString &version) const override { return hashes.value(version); }
    bool save(const QString &version, const QByteArray &digest) override
    {
        if (writable)
            hashes[version] = digest;
        return writable;
    }
};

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
    std::atomic_int tests{0};
    std::atomic_int starts{0};
    std::atomic_int stops{0};

    State probe() const override { return external; }
    State run(const Run::Target &target, const std::atomic_bool &stop,
              const std::function<void()> &ready) override
    {
        ++attempts;
        if (target.testing)
            ++tests;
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

class FakeService final : public Service::Backend
{
public:
    Service::Snapshot snapshot{"missing"};
    std::atomic_int calls{0};
    QString error, failAction;
    std::function<void()> onFailure;
    QStringList steps;
    bool keepDriver = false;
    Service::FolderAccess access = Service::FolderAccess::Protected;
    Service::FolderAccess folderAccess(const QString &) const override { return access; }
    Service::Snapshot inspect() const override { return snapshot; }
    QString apply(const Service::Request &request) override
    {
        ++calls;
        steps << request.action;
        if (!error.isEmpty() && (failAction.isEmpty() || failAction == request.action)) {
            const auto code = error;
            if (onFailure)
                onFailure();
            return code;
        }
        if (request.expected != snapshot)
            return "conflict";
        const auto action = request.action;
        if (action == "install" || action == "reinstall")
            snapshot = {"stopped", request.command, request.target.strategy, request.automatic, request.expected.flowseal};
        else if (action == "remove" || action == "rollback") {
            snapshot = {"missing"};
            if (action == "remove" && keepDriver)
                return "driverKept";
        }
        else if (action == "start" || action == "stop")
            snapshot.state = action == "start" ? "running" : "stopped";
        else
            snapshot.automatic = action == "auto";
        return {};
    }
};

class FakeTools final : public Diagnostics::Backend
{
public:
    Diagnostics::System system{"running", "missing", "enabled", {"VPN", "SmartByte"}, true, true, true};
    mutable std::atomic_int calls{0};
    std::atomic_int failAt{-1}, holdAt{-1};
    Diagnostics::System inspect() const override { return system; }
    QByteArray suite(const std::atomic_bool &) const override { return R"([{"host":"example.org"}])"; }
    Diagnostics::Outcome check(const Diagnostics::Check &check, const std::atomic_bool &cancel) const override
    {
        using namespace Diagnostics;
        const int call = ++calls;
        if (call == failAt)
            return Outcome::ToolError;
        while (!cancel && holdAt >= 0 && call >= holdAt)
            QThread::msleep(5);
        if (cancel)
            return Outcome::Cancelled;
        if (check.protocol == Protocol::Tls13)
            return Outcome::Unsupported;
        if (check.protocol == Protocol::Tls12)
            return check.dpi ? Outcome::Blocked : Outcome::Timeout;
        return Outcome::Ok;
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
        auto tagged = json;
        tagged.replace("\"tag_name\":\"2.0.0\"", "\"tag_name\":\"v2.0.0\"");
        tagged.replace("/download/2.0.0/", "/download/v2.0.0/");
        QVERIFY(Release::parse(tagged).error.isEmpty());
        QCOMPARE(Release::parse(tagged).version, "2.0.0");
        QCOMPARE(flowsealVersion("set LOCAL_VERSION=v2.1.0"), "2.1.0");
        json.replace("github.com", "example.org");
        QCOMPARE(Release::parse(json).error, "release");
    }

    void compatibleRelease()
    {
        const auto manager = sample("service.bat").replace("2.0.0", "3.1.12");
        writeFile(folder + "/service.bat", manager);
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        auto info = inspectFolder(folder, false);
        QVERIFY(info.compatible());
        QCOMPARE(info.compatibleStrategies.size(), 3);
        QString latest;
        QCOMPARE(Flowseal::checkVersion("3.1.12", info.version, latest), "current");
        QCOMPARE(Flowseal::checkVersion("3.1.9", info.version, latest), "current");
        QCOMPARE(Flowseal::checkVersion("3.1.13", info.version, latest), "newVersion");
        QVERIFY(Flowseal::Settings::read(folder).error.isEmpty());

        FakeProcess fake;
        FakeService backend;
        backend.snapshot = Service::Snapshot::fromConfig("running", Flowseal::servicePrefix(folder) + " --test",
            true, "zapret", "general", true, "LocalSystem");
        Connection c;
        ProcessController process(c, fake);
        ServiceController service(c, process, backend);
        QTRY_VERIFY(service.fromBatch());
        QCOMPARE(c.version(), "3.1.12");
        QVERIFY(service.canRestart());
        QCOMPARE(backend.calls.load(), 0);
        service.restart();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(backend.steps, QStringList({"stop", "start"}));
        QCOMPARE(fake.attempts.load(), 0);

        writeFile(folder + "/general.bat", "start \"Test\" /min \"%BIN%winws2.exe\" --new=%UnknownMode%");
        info = inspectFolder(folder, false);
        QVERIFY(!info.compatibleStrategies.contains("general.bat"));
        QVERIFY(info.compatibleStrategies.contains("general (ALT2).bat"));
        c.refresh();
        QTRY_VERIFY(c.stage().isEmpty());
        c.choose("general.bat");
        QTRY_COMPARE(c.strategy(), "general.bat");
        QVERIFY(!c.strategyCompatible());
        QCOMPARE(c.compatibleStrategies().size(), 2);
        QVERIFY(!service.canRestart());
        QCOMPARE(backend.calls.load(), 2);
        QString command;
        QCOMPARE(Flowseal::serviceCommand({folder, "general.bat", info.executable}, info.fingerprint, command), "format");
        writeFile(folder + "/service.bat", QByteArray(manager).replace("game_filter.enabled", "other.enabled"));
        QVERIFY(!inspectFolder(folder, false).compatible());
        QCOMPARE(Flowseal::Settings::read(folder).error, "unsupported");
        QVERIFY(!releaseVersion("../2.1.0"));
        QVERIFY(!releaseVersion("unknown"));
    }

    void verifiedDriver()
    {
        const QString version = "2.3.15";
        const QByteArray manager = sample("service.bat").replace("2.0.0", version.toLatin1());
        const QByteArray dll("changed release dll");
        const auto hash = QCryptographicHash::hash(dll, QCryptographicHash::Sha256);
        const QMap<QString, QByteArray> overrides{{"service.bat", manager}, {"bin/WinDivert.dll", dll}};
        const auto zip = archive(files, overrides);
        auto release = releaseFor(zip);
        release.version = version;
        QCOMPARE(release.verifiedDriver(zip), hash);
        auto changed = zip;
        changed[0] = 'X';
        QVERIFY(release.verifiedDriver(changed).isEmpty());
        release.version = "2.3.16";
        QVERIFY(release.verifiedDriver(zip).isEmpty());
        release.version = version;
        for (auto names : {QStringList{"service.bat"}, QStringList{"service.bat", "other/bin/WinDivert.dll"},
                           QStringList{"service.bat", "bin/WinDivert.dll", "bin/windivert.dll"}}) {
            const auto bad = archive(names, overrides);
            auto invalid = releaseFor(bad);
            invalid.version = version;
            QVERIFY(invalid.verifiedDriver(bad).isEmpty());
        }

        writeFile(folder + "/service.bat", manager);
        writeFile(folder + "/bin/WinDivert.dll", dll);
        auto info = inspectFolder(folder, false);
        QCOMPARE(info.driverDigest, hash);
        TestCache cache;
        DriverTrust trust(&cache);
        info.officialDigest = release.verifiedDriver(zip);
        trust.select(info, false);
        QCOMPARE(cache.read(version), hash);
        QCOMPARE(trust.digest(), hash);
        QVERIFY(cache.read("2.3.16").isEmpty());
        info.driverDigest = QByteArray(32, 'x');
        trust.select(info, true);
        QCOMPARE(trust.status(), "driverMismatch");
        QVERIFY(trust.digest().isEmpty());
        QCOMPARE(cache.read(version), hash);
        info.driverDigest = QByteArray(32, 'z');
        info.officialDigest = QByteArray("bad digest");
        trust.select(info, true);
        QCOMPARE(trust.status(), "driverUnverified");
        info.officialDigest = hash;
        info.driverDigest = hash;
        cache.writable = false;
        trust.select(info, true);
        QCOMPARE(trust.status(), "driverSession");
        QCOMPARE(trust.digest(), hash);
        trust.select({}, false);
        QVERIFY(trust.digest().isEmpty());

        // Reopening the version with a cache hit must not start a download.
        Connection offline({}, &cache);
        offline.check(QUrl::fromLocalFile(folder));
        QTRY_VERIFY(offline.stage().isEmpty());
        QCOMPARE(offline.trustedDriver(), hash);
        QVERIFY(offline.driverStatus().isEmpty());
        Service::Request removal{"remove", {}, {folder, "general.bat", info.executable}, info.fingerprint};
        removal.trustedDriver = offline.trustedDriver();
        const auto sys = folder + "/bin/WinDivert64.sys";
        int calls = 0;
        const Service::DriverProbe probe{[](const QString &) { return false; },
            [&](const QByteArray &data) { ++calls; return data == dll; }};
        removal.driverMismatch = true;
        QVERIFY(!Service::canRemoveDriver(removal, sys, true, probe));
        removal.driverMismatch = false;
        QVERIFY(Service::canRemoveDriver(removal, sys, true, probe));
        writeFile(folder + "/bin/WinDivert.dll", "replaced");
        removal.fingerprint = inspectFolder(folder, false).fingerprint;
        QVERIFY(!Service::canRemoveDriver(removal, sys, true, probe));
        QCOMPARE(calls, 1);

        ProtectedDriverCache unprotected(folder);
        QVERIFY(!unprotected.save(version, hash));
        QVERIFY(!unprotected.save("../invalid", hash));
        QVERIFY(unprotected.read(version).isEmpty());
        QVERIFY(!QFileInfo::exists(folder + "/ZapretGUI"));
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

    void flowsealModes()
    {
        using Flowseal::Settings;
        auto settings = Settings::read(folder);
        QCOMPARE(settings.error, "");
        QCOMPARE(settings.values["game"].toInt(), 0);
        QCOMPARE(settings.values["youtube"].toInt(), 2);
        QVERIFY(!QFile::exists(folder + "/utils/youtube_ws.enabled"));
        for (auto ports : {"0", "012", "65536", "1--2", "7-2", "12,", "1&2", "1\n2", "1%2"})
            QCOMPARE(settings.change("game", 1, ports, "123"), "ports");
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(settings.change("game", i, "1, 23-65535", "53"), "");
            QCOMPARE(settings.change("youtube", i), "");
            settings = Settings::read(folder);
            QCOMPARE(settings.values["game"].toInt(), i);
            QCOMPARE(settings.values["tcp"].toString(), "1,23-65535");
            QCOMPARE(settings.values["udp"].toString(), "53");
            QCOMPARE(settings.values["youtube"].toInt(), i);
        }
        QCOMPARE(settings.change("updates", 1), "");
        settings = Settings::read(folder);
        QCOMPARE(settings.values["updates"].toInt(), 1);
        QCOMPARE(settings.change("updates", 0), "");
        QCOMPARE(Settings::read(folder).values["updates"].toInt(), 0);
        writeFile(folder + "/utils/game_filter.enabled", "tcp\r\n");
        QCOMPARE(settings.change("game", 0), "conflict");
        QCOMPARE(Settings::read(folder).values["game"].toInt(), 2);
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=unknown");
        QCOMPARE(Settings::read(folder).error, "format");
        writeFile(folder + "/service.bat", "rem custom");
        QCOMPARE(settings.change("game", 3), "conflict");
        QCOMPARE(Settings::read(folder).error, "unsupported");
    }

    void flowsealIPSet()
    {
        using Flowseal::Settings;
        const auto path = folder + "/lists/ipset-all.txt";
        const QByteArray original = "# local\n192.0.2.0/24\n";
        writeFile(path, original);
        auto settings = Settings::read(folder);
        for (int mode : {1, 2, 0, 2, 1, 0}) {
            QCOMPARE(settings.change("ipset", mode), "");
            settings = Settings::read(folder);
            QCOMPARE(settings.values["ipset"].toInt(), mode);
            QCOMPARE(inspectFolder(folder, std::atomic_bool{false}).error, "");
            if (mode == 0)
                QCOMPARE(settings.files["lists/ipset-all.txt"].value(), original);
        }
        Flowseal::Preview update;
        for (auto invalid : {"", "# empty", "<html>", "203.0.113.113/32", "1.1.1.1\nbad"})
            QCOMPARE(update.prepareIPSet(settings, invalid), "invalidDownload");
        QCOMPARE(update.prepareIPSet(settings, "198.51.100.1\n"), "");
        QCOMPARE(update.count, 1);
        QCOMPARE(update.apply(), "");
        QCOMPARE(update.apply(), "conflict");
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(path + ".zapretgui.bak", data), "");
        QCOMPARE(data.value(), original);
        writeFile(path, "");
        QVERIFY(QFile::remove(path + ".backup"));
        QCOMPARE(Settings::read(folder).change("ipset", 0), "missingIPSet");
        writeFile(path, "203.0.113.113/32\n192.0.2.1");
        QCOMPARE(Settings::read(folder).change("ipset", 2), "mixed");
        writeFile(path + ".backup", original);
        QCOMPARE(Settings::read(folder).change("ipset", 0), "mixed");
        QCOMPARE(Settings::read(folder).files.value("lists/ipset-all.txt").value(), "203.0.113.113/32\n192.0.2.1");
        writeFile(path, "# 203.0.113.113/32\n192.0.2.1");
        QCOMPARE(Settings::read(folder).values.value("ipset").toInt(), 0);
        writeFile(path, "203.0.113.113/32 # local\n192.0.2.1");
        QCOMPARE(Settings::read(folder).change("ipset", 0), "mixed");
    }

    void flowsealFakes()
    {
        using Flowseal::Settings;
        writeFile(folder + "/bin/ACTIVE_GAME_UDP.bin", "a");
        writeFile(folder + "/bin/one.bin", "a");
        writeFile(folder + "/bin/two.bin", "b");
        auto settings = Settings::read(folder);
        QCOMPARE(settings.candidates.size(), 2);
        QCOMPARE(settings.values["games"].toInt(), 0);
        QCOMPARE(settings.values["discord"].toInt(), -1);
        QCOMPARE(settings.change("discord", 0), "");
        QCOMPARE(settings.change("games", 1), "");
        QCOMPARE(Settings::read(folder).values["games"].toInt(), 1);
        QCOMPARE(Settings::read(folder).values["discord"].toInt(), 0);
        writeFile(folder + "/bin/two.bin", "modified");
        QCOMPARE(settings.change("discord", 1), "conflict");
    }

    void flowsealHosts()
    {
        const auto path = folder + "/system/hosts";
        const QByteArray old = "# local\r\n127.0.0.1 localhost Existing.example. # comment";
        const QByteArray remote = "192.0.2.1 existing.example\n192.0.2.1 new.example\n192.0.2.2 new.example\n";
        writeFile(path, old);
        Flowseal::Preview preview;
        QCOMPARE(preview.prepareHosts(path, remote, false), "");
        QCOMPARE(preview.skipped, 1);
        QCOMPARE(preview.count, 2);
        QCOMPARE(preview.lines.size(), 2);
        QVERIFY(!QFile::exists(path + ".zapretgui.bak"));
        writeFile(path, old + "!");
        QCOMPARE(preview.apply(), "conflict");
        writeFile(path, old);
        QCOMPARE(preview.apply(), "");
        Flowseal::Preview check;
        QCOMPARE(check.prepareHosts(path, remote, false), "alreadySet");
        Flowseal::Preview restore;
        QCOMPARE(restore.prepareHosts(path, {}, true), "");
        QCOMPARE(restore.replacement, old);
        QCOMPARE(restore.apply(), "");
        QCOMPARE(preview.apply(), "");
        const QByteArray added = "127.0.0.1 other.example\n";
        writeFile(path, preview.replacement + added);
        Flowseal::Preview change;
        QCOMPARE(change.prepareHosts(path, "192.0.2.3 host.example\n", false), "");
        QCOMPARE(change.apply(), "");
        Flowseal::Preview back;
        QCOMPARE(back.prepareHosts(path, {}, true), "");
        QCOMPARE(back.replacement, preview.replacement + added);
        QCOMPARE(back.apply(), "");
        Flowseal::Preview bad;
        QCOMPARE(bad.prepareHosts(path, "127.0.0.1 not-valid\n", false), "invalidDownload");
        writeFile(path, preview.replacement.replace("new.example", "other.example"));
        QCOMPARE(bad.prepareHosts(path, {}, true), "hostsChanged");
    }

    void flowsealController()
    {
        QString version;
        QCOMPARE(Flowseal::checkVersion("2.0.0\r\n", "2.0.0", version), "current");
        QCOMPARE(Flowseal::checkVersion("2.0.10", "2.0.0", version), "newVersion");
        QCOMPARE(Flowseal::checkVersion("2.0.0-beta", "2.0.0", version), "invalidDownload");
        FlowsealController model(folder + "/system/hosts");
        model.open(folder, "unknown");
        QCOMPARE(model.message(), "unsupported");
        QVERIFY(model.values().isEmpty());
        model.open(folder, "2.0.0");
        QTRY_VERIFY(model.stage().isEmpty());
        QCOMPARE(model.values()["game"].toInt(), 0);
        writeFile(folder + "/utils/game_filter.enabled", "mode=udp\r\n");
        QTRY_COMPARE(model.values()["game"].toInt(), 3);
        QFile reader(folder + "/utils/game_filter.enabled");
        QVERIFY(reader.open(QIODevice::ReadOnly));
        model.change("game", 1);
        QTimer::singleShot(45, &reader, &QFile::close);
        QTRY_COMPARE(model.message(), "saved");
        model.close();
        model.open(folder, "2.0.0");
        QTRY_VERIFY(model.stage().isEmpty());
        QCOMPARE(model.values()["game"].toInt(), 1);
        writeFile(folder + "/service.bat", "set LOCAL_VERSION=3.0.0");
        QTRY_COMPARE(model.message(), "unsupported");
        QVERIFY(model.values().isEmpty());
    }


    void ui_data()
    {
        QTest::addColumn<int>("theme");
        QTest::addColumn<int>("language");
        QTest::addColumn<bool>("batch");
        QTest::newRow("dark") << 1 << 0 << false;
        QTest::newRow("light") << 2 << 1 << false;
        QTest::newRow("auto") << 0 << 0 << false;
        QTest::newRow("batchRunning") << 0 << 0 << true;
        QTest::newRow("batchStopped") << 2 << 1 << true;
    }

    void prepare(Connection &connection, ProcessController &controller)
    {
        connection.check(QUrl::fromLocalFile(folder));
        QTRY_VERIFY(connection.stage().isEmpty());
        connection.choose("general.bat");
        QTRY_VERIFY(controller.readyToStart());
    }

    void diagnosticOverview()
    {
        Connection connection;
        FakeProcess fake;
        ProcessController process(connection, fake);
        FakeService backend;
        ServiceController service(connection, process, backend);
        FakeTools tools;
        DiagnosticsController model(connection, process, service, fake, tools);
        model.refresh();
        QTRY_VERIFY(!model.scanning());
        QVERIFY(!model.system().contains("files"));
        QCOMPARE(model.system()["conflicts"].toStringList().size(), 2);
        model.prepare(true, false);
        QVERIFY(model.stage().isEmpty());
        prepare(connection, process);
        model.refresh();
        QTRY_VERIFY(!model.scanning());
        QCOMPARE(model.system()["files"], "ok");
        QVERIFY(QFile::remove(folder + "/bin/WinDivert64.sys"));
        model.refresh();
        QTRY_VERIFY(!model.scanning());
        QCOMPARE(model.system()["missing"], "bin/WinDivert64.sys");
        model.prepare(false, false);
        QTRY_COMPARE(model.message(), "changed");
        QCOMPARE(fake.attempts.load(), 0);
        QCOMPARE(backend.calls.load(), 0);
    }

    void diagnosticTests()
    {
        Connection connection;
        FakeProcess fake;
        ProcessController process(connection, fake);
        FakeService backend;
        ServiceController service(connection, process, backend);
        FakeTools tools;
        DiagnosticsController model(connection, process, service, fake, tools);
        prepare(connection, process);
        QTRY_COMPARE(service.state(), "missing");
        model.prepare(true, false);
        QTRY_COMPARE(model.stage(), "confirm");
        QCOMPARE(model.total(), 52);
        QCOMPARE(model.hosts().size(), 16);
        QCOMPARE(fake.attempts.load(), 0);
        QCOMPARE(tools.calls.load(), 0);
        model.confirm();
        model.confirm();
        service.toggle();
        connection.choose("general (ALT2).bat");
        QCOMPARE(process.status(), "Testing");
        QVERIFY(!service.canToggle());
        QTRY_COMPARE(model.message(), "done");
        QCOMPARE(fake.starts.load(), 3);
        QCOMPARE(fake.stops.load(), 3);
        QCOMPARE(model.scores().size(), 3);
        QCOMPARE(fake.tests.load(), 3);
        for (const auto &row : model.scores()) {
            const auto score = row.toMap();
            QCOMPARE(score["ok"], 12);
            QCOMPARE(score["failed"], 12);
            QCOMPARE(score["timeouts"], 12);
            QCOMPARE(score["unsupported"], 12);
            QCOMPARE(score["ping"], 16);
            QCOMPARE(score["status"], "done");
        }
        QCOMPARE(connection.strategy(), "general.bat");
        QTRY_VERIFY(process.readyToStart());
        model.prepare(false, true);
        QTRY_COMPARE(model.message(), "needAny");
        writeFile(folder + "/lists/ipset-all.txt", "");
        model.prepare(false, true);
        QTRY_COMPARE(model.stage(), "confirm");
        QCOMPARE(model.total(), 3);
        model.confirm();
        QTRY_COMPARE(model.message(), "done");
        QCOMPARE(model.scores().first().toMap()["blocked"], 1);
        QCOMPARE(QFileInfo(folder + "/lists/ipset-all.txt").size(), 0);
        const auto log = QJsonDocument::fromVariant(model.events()).toJson();
        QVERIFY(log.contains("done"));
        for (auto secret : {"general", ".bat", "example.org", "discord", "fixture", "diagnosticTests"})
            QVERIFY(!log.contains(secret));
        model.clearEvents();
        QVERIFY(model.events().isEmpty());
    }

    void diagnosticInvalidation()
    {
        Connection c;
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        ServiceController service(c, process, backend);
        FakeTools tools;
        DiagnosticsController model(c, process, service, fake, tools);
        prepare(c, process);
        QTRY_COMPARE(service.state(), "missing");
        for (int i = 0; i < 3; ++i) {
            QTRY_VERIFY(process.readyToStart());
            model.prepare(true, false);
            QTRY_COMPARE(model.stage(), "confirm");
            model.confirm();
            QTRY_COMPARE(model.message(), "done");
            QCOMPARE(model.scores().size(), 3);
            model.refresh();
            QTRY_VERIFY(!model.scanning());
            QCOMPARE(model.scores().size(), 3);
            if (i == 2) {
                for (const auto &name : files)
                    writeFile(folder + "/other/" + name, sample(name));
                c.check(QUrl::fromLocalFile(folder + "/other"));
                QTRY_VERIFY(c.stage().isEmpty());
            } else {
                writeFile(folder + (i ? "/utils/game_filter.enabled" : "/lists/list-general-user.txt"),
                          i ? "mode=tcp" : "test.example.org");
                model.refresh();
                QTRY_VERIFY(!model.scanning());
            }
            QVERIFY(model.scores().isEmpty());
            QVERIFY(model.message().isEmpty());
            QVERIFY(!model.events().isEmpty());
        }
    }

    void diagnosticErrors()
    {
        using namespace Diagnostics;
        QCOMPARE(curlOutcome(0, "403 0 0", false), Outcome::Ok);
        QCOMPARE(curlOutcome(0, "bad output", false), Outcome::ToolError);
        QCOMPARE(curlOutcome(28, {}, false), Outcome::Timeout);
        QCOMPARE(curlOutcome(28, "000 512 0", true), Outcome::Blocked);
        QCOMPARE(curlOutcome(35, {}, true), Outcome::Unsupported);
        QCOMPARE(curlOutcome(60, {}, true), Outcome::Failed);
        for (auto host : {"127.0.0.1", "localhost", "-o.evil", "a.example/url", "name@example.org", "a.test:80",
                          "host.local", "a.test&bad.org", "a.test b.org"})
            QVERIFY(dpiHosts(QByteArray("[{\"host\":\"") + host + "\"}]").isEmpty());
        Connection connection;
        FakeProcess fake;
        ProcessController process(connection, fake);
        FakeService backend;
        ServiceController service(connection, process, backend);
        FakeTools tools;
        DiagnosticsController model(connection, process, service, fake, tools);
        prepare(connection, process);
        QTRY_COMPARE(service.state(), "missing");
        tools.system.curl = false;
        model.prepare(true, false);
        QTRY_COMPARE(model.message(), "tools");
        tools.system.curl = true;
        auto start = [&] {
            QTRY_VERIFY(process.readyToStart());
            model.prepare(true, false);
            QTRY_COMPARE(model.stage(), "confirm");
            model.confirm();
        };
        fake.launchResult = Run::State::Timeout;
        start();
        QTRY_COMPARE(model.message(), "partial");
        QCOMPARE(model.scores().size(), 3);
        QCOMPARE(model.scores().last().toMap()["status"], "Timeout");
        QCOMPARE(tools.calls.load(), 0);
        fake.launchResult = Run::State::Running;
        tools.holdAt = 60;
        start();
        QTRY_VERIFY(tools.calls >= 60);
        model.cancel();
        QTRY_COMPARE(model.message(), "cancelled");
        QCOMPARE(model.scores().size(), 2);
        QCOMPARE(model.scores().first().toMap()["completed"], 52);
        QCOMPARE(model.scores().last().toMap()["completed"], 7);
        QCOMPARE(fake.stops.load(), 2);
        tools.holdAt = -1;
        tools.failAt = tools.calls + 5;
        start();
        QTRY_COMPARE(model.message(), "tools");
        QCOMPARE(model.scores().size(), 1);
        QCOMPARE(fake.stops.load(), 3);
        QTRY_VERIFY(process.readyToStart());
        model.prepare(false, false);
        QTRY_COMPARE(model.stage(), "confirm");
        model.cancel();
        QCOMPARE(model.message(), "cancelled");
        QCOMPARE(fake.attempts.load(), 6);
        backend.snapshot.state = "stopped";
        service.refresh();
        QTRY_COMPARE(service.state(), "otherStopped");
        model.prepare(true, false);
        QVERIFY(model.stage().isEmpty());
        backend.snapshot.state = "missing";
        service.refresh();
        QTRY_COMPARE(service.state(), "missing");
        model.prepare(true, false);
        QTRY_COMPARE(model.stage(), "confirm");
        writeFile(folder + "/general.bat", "modified");
        model.confirm();
        QTRY_COMPARE(model.message(), "changed");
        QCOMPARE(fake.starts.load(), 3);
        QCOMPARE(backend.calls.load(), 0);
    }
    void serviceLifecycle()
    {
        const QByteArray strategy =
            "start \"Test\" /min \"%BIN%winws2.exe\" --tcp=%GameFilterTCP% ^\r\n\r\n"
            "--udp=%GameFilterUDP% --list=\"%LISTS%user.txt\" %YoutubeWSProfile%\r\n";
        writeFile(folder + "/general.bat", strategy);
        writeFile(folder + "/general (ALT2).bat", strategy + "\r\n");
        writeFile(folder + "/general (ALT10).bat", "unrecognized command");
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        writeFile(folder + "/utils/game_filter.enabled", "mode=tcp\ntcp=88\n");
        Connection c;
        FakeProcess fake;
        ProcessController process(c, fake);
        prepare(c, process);
        FakeService backend;
        ServiceController service(c, process, backend);
        QTRY_COMPARE(service.state(), "missing");
        QVERIFY(service.automatic());
        service.setAutomatic(false);
        {
            ServiceController reopened(c, process, backend);
            QTRY_COMPARE(reopened.state(), "missing");
            QVERIFY(!reopened.automatic());
        }
        QCOMPARE(backend.calls.load(), 0);
        service.toggle();
        service.toggle();
        service.restart();
        QCOMPARE(service.status(), "Starting");
        QVERIFY(!process.readyToStart());
        c.choose("general (ALT2).bat");
        c.check(QUrl::fromLocalFile(folder + "/bin"));
        QVERIFY(c.stage().isEmpty());
        QTRY_VERIFY(!service.busy());
        QCOMPARE(service.state(), "running");
        QCOMPARE(backend.steps, QStringList({"install", "start"}));
        QVERIFY(backend.snapshot.command.contains("--tcp=88 --udp=12 --list=\"..\\lists\\user.txt\""));
        QVERIFY(!service.automatic());
        service.setAutomatic(true);
        QTRY_VERIFY(service.automatic());
        QVERIFY(service.running());
        writeFile(folder + "/utils/game_filter.enabled", "mode=udp\nudp=77\n");
        service.restart();
        service.restart();
        QCOMPARE(service.status(), "Restarting");
        QTRY_VERIFY(!service.busy());
        QCOMPARE(backend.steps.mid(3), QStringList({"stop", "reinstall", "start"}));
        QVERIFY(backend.snapshot.command.contains("--tcp=12 --udp=77"));
        service.choose("general (ALT2).bat");
        QTRY_COMPARE(service.strategy(), "general (ALT2).bat");
        QCOMPARE(c.strategy(), service.strategy());
        QVERIFY(service.automatic());
        QCOMPARE(backend.steps.mid(6), QStringList({"stop", "reinstall", "start"}));
        service.choose("general (ALT10).bat"); // Malformed strategy cannot stop a working service.
        QTRY_COMPARE(service.message(), "format");
        QCOMPARE(backend.calls.load(), 9);
        QCOMPARE(c.strategy(), "general (ALT2).bat");
        fake.external = Run::State::Service;
        process.checkStatus();
        QTRY_COMPARE(process.status(), "Service");
        {
            ServiceController reopened(c, process, backend);
            QTRY_COMPARE(reopened.status(), "Running");
            QVERIFY(reopened.canToggle());
        }
        QCOMPARE(backend.calls.load(), 9);
        backend.error = "denied";
        service.toggle();
        QTRY_COMPARE(service.message(), "denied");
        QVERIFY(service.running());
        backend.error.clear();
        backend.keepDriver = true;
        fake.external = Run::State::Off;
        service.toggle();
        service.toggle();
        QCOMPARE(service.status(), "Stopping");
        QTRY_COMPARE(service.state(), "missing");
        QCOMPARE(service.message(), "driverKept");
        QCOMPARE(backend.steps.mid(10), QStringList({"stop", "remove"}));
        QTRY_VERIFY(service.canToggle());
        QVERIFY(service.automatic());
        QCOMPARE(fake.attempts.load(), 0);
    }

    void restartReminder()
    {
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        Connection c;
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        prepare(c, process);
        backend.snapshot = {"running", Flowseal::servicePrefix(folder) + " --test", "general.bat", true};
        {
            ServiceController service(c, process, backend);
            QTRY_VERIFY(service.running());
            service.configurationSaved();
            QVERIFY(service.restartPending());
        }
        ServiceController reopened(c, process, backend);
        QTRY_VERIFY(reopened.restartPending());
        reopened.restart();
        QTRY_VERIFY(!reopened.busy());
        QVERIFY(reopened.running());
        QVERIFY(!reopened.restartPending());
        QVERIFY(!QSettings().contains("Interface/restartFolder"));
    }

    void movedStartup()
    {
        const auto old = folder + "/old/ZapretStartup.exe";
        const auto next = folder + "/new/ZapretStartup.exe";
        writeFile(old, "fixture");
        writeFile(next, "fixture");
        QSettings run(folder + "/run.ini", QSettings::IniFormat);
        Startup first(run, old);
        first.setEnabled(true);
        const auto original = run.value("ZapretGUI");
        Startup moved(run, next);
        QVERIFY(moved.previousPath().isEmpty());
        QVERIFY(QFile::remove(old));
        moved.refresh();
        QCOMPARE(moved.previousPath(), QDir::toNativeSeparators(old));
        moved.setEnabled(true);
        QCOMPARE(run.value("ZapretGUI"), original);
        run.setValue("ZapretGUI", "another entry");
        moved.repair(moved.previousPath());
        QCOMPARE(run.value("ZapretGUI").toString(), "another entry");
        run.setValue("ZapretGUI", original);
        moved.refresh();
        moved.repair(moved.previousPath());
        QVERIFY(moved.enabled());
        QVERIFY(!moved.failed());
        QVERIFY(moved.previousPath().isEmpty());
    }

    void startupAndInstance()
    {
        const auto name = QString("Local\\ZapretGUI.Test.%1").arg(QCoreApplication::applicationPid()).toStdWString();
        Instance first(name.c_str());
        QVERIFY(first.primary());
        QSignalSpy restored(&first, &Instance::requested);
        Instance second(name.c_str());
        QVERIFY(second.notified());
        QTRY_COMPARE(restored.count(), 1);
        QSettings run(folder + "/run.ini", QSettings::IniFormat);
        Startup startup(run, folder + "/helper.bat");
        QVERIFY(!startup.enabled());
        startup.setEnabled(true);
        QVERIFY(startup.enabled());
        Startup reopened(run, folder + "/helper.bat");
        QVERIFY(reopened.enabled());
        reopened.setEnabled(false);
        QVERIFY(!run.contains("ZapretGUI"));
        run.setValue("ZapretGUI", "another entry");
        startup.setEnabled(true);
        QVERIFY(startup.failed());
        QCOMPARE(run.value("ZapretGUI").toString(), "another entry");
        writeFile(folder + "/lists/list-general-user.txt", "keep.test");
        QCOMPARE(Flowseal::initializeLists(folder), "");
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(folder + "/lists/list-general-user.txt", data), "");
        QCOMPARE(data.value(), "keep.test");
        QVERIFY(QFileInfo::exists(folder + "/lists/ipset-exclude-user.txt"));
    }

    void serviceIdentity()
    {
        const auto root = QDir::toNativeSeparators(folder);
        const auto sys = root + "\\bin\\WinDivert64.sys";
        QVERIFY(Flowseal::matchesDriver(root, sys));
        QVERIFY(Flowseal::matchesDriver(root, "\\??\\" + sys));
        QVERIFY(Flowseal::matchesDriver(root, '"' + sys.toUpper() + '"'));
        QVERIFY(!Flowseal::matchesDriver(root, root + "\\other\\bin\\WinDivert64.sys"));
        QVERIFY(!Flowseal::matchesDriver(root, sys + ".old"));
        QVERIFY(!Flowseal::matchesDriver(root, sys + " --options"));
        FakeService backend;
        backend.snapshot = {"running", Flowseal::servicePrefix(folder + "/other") + " --test", "general.bat"};
        Service::Request removal{"remove", backend.snapshot, {root, "general.bat", "bin/winws2.exe"}};
        QCOMPARE(backend.perform(removal), "conflict");
        QCOMPARE(backend.calls.load(), 0);
    }

    void serviceBatchConfig()
    {
        const auto command = Flowseal::servicePrefix(folder) + " --test";
        auto config = [](const QString &line, const QString &stem, const QString &display = "zapret",
                         bool own = true, const QString &account = "LocalSystem") {
            return Service::Snapshot::fromConfig("running", line, true, display, stem, own, account);
        };
        const auto valid = config(command, "general (ALT2)");
        QVERIFY(valid.flowseal);
        QCOMPARE(valid.strategy, "general (ALT2).bat");
        QCOMPARE(valid.flowsealFolder(), folder);
        QVERIFY(valid.belongsTo(folder));
        for (const auto &invalid : {
                 config(command, ""), config(command, "../general"), config(command, "service"),
                 config(command, "general", "another"), config(command, "general", "zapret", false),
                 config(command, "general", "zapret", true, "LocalService"),
                 config("\"C:\\other.exe\" --chdir --test", "general"),
                 config("\"C:\\bad\\..\\bin\\winws2.exe\" --chdir --test", "general"),
                 config("\"\\\\server\\share\\bin\\winws2.exe\" --chdir --test", "general"),
                 config(Flowseal::servicePrefix(folder) + "Extra --test", "general")}) {
            QVERIFY(!invalid.flowseal);
            QVERIFY(!invalid.belongsTo(folder));
            QVERIFY(invalid.flowsealFolder().isEmpty());
        }
    }

    void serviceBatchDiscovery_data()
    {
        QTest::addColumn<QString>("state");
        QTest::addColumn<bool>("saved");
        QTest::newRow("running") << QString("running") << false;
        QTest::newRow("stopped") << QString("stopped") << true;
    }

    void serviceBatchDiscovery()
    {
        QFETCH(QString, state);
        QFETCH(bool, saved);
        if (saved) {
            Connection previous;
            previous.check(QUrl::fromLocalFile(folder));
            QTRY_VERIFY(previous.stage().isEmpty());
            previous.choose("general.bat");
            QTRY_COMPARE(previous.strategy(), "general.bat");
        }

        const auto root = folder + "/Flowseal 2.0.0";
        for (const auto &name : files)
            writeFile(root + "/" + name, sample(name));
        const auto bat = "start \"Test\" /min \"%BIN%winws2.exe\" --test";
        writeFile(root + "/general (ALT2).bat", bat);
        writeFile(root + "/general.bat", QByteArray(bat) + " --other");
        writeFile(root + "/utils/youtube_ws.enabled", "mode=disabled");
        const auto list = root + "/lists/list-general-user.txt";
        writeFile(list, "keep.example\r\n");
        FakeProcess fake;
        FakeService backend;
        backend.snapshot = Service::Snapshot::fromConfig(state, Flowseal::servicePrefix(root) + " --test",
            !saved, "zapret", "general (ALT2)", true, "LocalSystem");
        const auto initial = backend.snapshot;
        {
            Connection c;
            ProcessController process(c, fake);
            ServiceController service(c, process, backend);
            QTRY_COMPARE(c.strategy(), "general (ALT2).bat");
            QCOMPARE(c.folder(), QDir::toNativeSeparators(root));
            QCOMPARE(service.state(), state);
            QVERIFY(service.fromBatch());
            QCOMPARE(service.automatic(), !saved);
            QCOMPARE(service.running(), state == "running");
            QTRY_VERIFY(service.canToggle());
            QCOMPARE(service.canRestart(), state == "running");
            QCOMPARE(backend.calls.load(), 0);
            QVERIFY(backend.snapshot == initial);
            QVERIFY(!QFileInfo::exists(root + "/lists/ipset-exclude-user.txt"));
        }
        QCOMPARE(backend.calls.load(), 0);
        Connection reopened;
        ProcessController process(reopened, fake);
        ServiceController service(reopened, process, backend);
        QTRY_COMPARE(service.state(), state);
        QTRY_VERIFY(service.canToggle());
        QCOMPARE(reopened.strategy(), initial.strategy);
        QCOMPARE(backend.calls.load(), 0);
        if (!service.running()) {
            service.toggle();
            QTRY_VERIFY(service.running());
            QCOMPARE(backend.steps, QStringList({"start"}));
        }
        service.restart();
        QTRY_VERIFY(!service.busy());
        QCOMPARE(backend.steps.last(2), QStringList({"stop", "start"}));
        service.choose("general.bat");
        QTRY_COMPARE(service.strategy(), "general.bat");
        QVERIFY(backend.snapshot.flowseal);
        QVERIFY(service.running());
        QCOMPARE(backend.steps.last(3), QStringList({"stop", "reinstall", "start"}));
        QCOMPARE(service.automatic(), !saved);
        service.setAutomatic(saved);
        QTRY_COMPARE(service.automatic(), saved);
        service.toggle();
        QTRY_COMPARE(service.state(), "missing");
        QCOMPARE(backend.steps.last(2), QStringList({"stop", "remove"}));
        QCOMPARE(fake.attempts.load(), 0);
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(list, data), "");
        QCOMPARE(data.value(), "keep.example\r\n");
    }

    void serviceBatchSavedFolder()
    {
        {
            Connection previous;
            previous.check(QUrl::fromLocalFile(folder));
            QTRY_VERIFY(previous.stage().isEmpty());
            QVERIFY(previous.strategy().isEmpty());
        }
        FakeProcess fake;
        FakeService backend;
        backend.snapshot = Service::Snapshot::fromConfig("stopped", Flowseal::servicePrefix(folder) + " --test",
            true, "zapret", "general (ALT2)", true, "LocalSystem");
        Connection c;
        ProcessController process(c, fake);
        ServiceController service(c, process, backend);
        QTRY_COMPARE(c.strategy(), "general (ALT2).bat");
        QVERIFY(service.fromBatch());
        service.choose("general.bat");
        QTRY_COMPARE(c.strategy(), "general.bat");
        service.refresh();
        QTRY_COMPARE(service.state(), "stopped");
        QCOMPARE(c.strategy(), "general.bat");
        QCOMPARE(backend.calls.load(), 0);
    }

    void serviceBatchMissingStrategy()
    {
        FakeProcess fake;
        FakeService backend;
        backend.snapshot = Service::Snapshot::fromConfig("running", Flowseal::servicePrefix(folder) + " --test",
            true, "zapret", "general (ALT999)", true, "LocalSystem");
        Connection c;
        ProcessController process(c, fake);
        ServiceController service(c, process, backend);
        QTRY_COMPARE(c.message(), "unrecognizedService");
        QCOMPARE(service.state(), "otherRunning");
        QVERIFY(c.folder().isEmpty());
        QVERIFY(!service.canToggle());
        QVERIFY(!service.canConfigure());
        service.toggle();
        service.restart();
        QCOMPARE(backend.calls.load(), 0);
        QCOMPARE(fake.attempts.load(), 0);
    }

    void serviceFolderAccess()
    {
        // Only the isolated user-writable fixture is inspected, never the SCM.
        QCOMPARE(Service::inspectTree(folder), Service::FolderAccess::Writable);
        QCOMPARE(Service::inspectTree(folder + "/missing"), Service::FolderAccess::Invalid);
        QCOMPARE(Service::inspectTree(folder + "/bin/.."), Service::FolderAccess::Invalid);
        QCOMPARE(Service::inspectTree("relative"), Service::FolderAccess::Invalid);
    }

    void driverCleanup()
    {
        const auto sys = folder + "/bin/WinDivert64.sys";
        const auto dll = folder + "/bin/WinDivert.dll";
        // An unknown DLL with a matching discovery
        // fingerprint is still untrusted. Neither probe may be called.
        writeFile(dll, QByteArray(4096, 'x'));
        Service::Request request{"remove", {}, {folder, "general.bat", "bin/winws2.exe"},
                                 inspectFolder(folder, false).fingerprint};
        QVERIFY(!request.fingerprint.isEmpty());
        QCOMPARE(Service::inspectPath(folder), Service::FolderAccess::Writable);
        int calls = 0;
        const Service::DriverProbe probe{[&](const QString &) { ++calls; return true; },
                                         [&](const QByteArray &) { ++calls; return true; }};
        QVERIFY(!Service::canRemoveDriver(request, sys, true, probe));
        QVERIFY(Service::canRemoveDriver(request, sys, false, probe));
        QVERIFY(!Service::canRemoveDriver(request, folder + "/other/bin/WinDivert64.sys", false, probe));
        request.action = "restart";
        QVERIFY(!Service::canRemoveDriver(request, sys, false, probe));
        request.action = "remove";
        writeFile(dll, "changed");
        QVERIFY(!Service::canRemoveDriver(request, sys, false, probe));
        request.fingerprint.clear();
        QVERIFY(!Service::canRemoveDriver(request, sys, false, probe));
        QCOMPARE(calls, 0);
    }

    void serviceFolderWarning()
    {
        const auto bat = "start \"Test\" /min \"%BIN%winws2.exe\" --test";
        writeFile(folder + "/general.bat", bat);
        writeFile(folder + "/general (ALT2).bat", QByteArray(bat) + " --other");
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        Connection c;
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        backend.access = Service::FolderAccess::Writable;
        ServiceController service(c, process, backend);
        QSignalSpy warnings(&service, &ServiceController::warningRequested);
        prepare(c, process);
        QTRY_VERIFY(service.canToggle());
        service.toggle();
        QTRY_COMPARE(warnings.size(), 1);
        QCOMPARE(service.status(), "Confirming");
        QCOMPARE(warnings.last().at(1).toString(), c.folder());
        QCOMPARE(warnings.last().at(2).toString(), "general.bat");
        QVERIFY(warnings.last().at(3).toBool());
        service.toggle();
        service.setAutomatic(false);
        QVERIFY(!process.readyToStart());
        service.resolveWarning(false);
        QVERIFY(!service.busy());
        QCOMPARE(backend.calls.load(), 0);

        service.toggle();
        QTRY_COMPARE(warnings.size(), 2);
        service.resolveWarning(true);
        service.resolveWarning(true);
        QTRY_VERIFY(service.running());
        QCOMPARE(backend.steps, QStringList({"install", "start"}));
        service.choose("general (ALT2).bat");
        QTRY_COMPARE(warnings.size(), 3);
        QCOMPARE(warnings.last().at(2).toString(), "general (ALT2).bat");
        QVERIFY(service.running());
        QCOMPARE(backend.calls.load(), 2);
        service.resolveWarning(false);
        QCOMPARE(service.strategy(), "general.bat");
        service.choose("general (ALT2).bat");
        QTRY_COMPARE(warnings.size(), 4);
        service.resolveWarning(true);
        QTRY_COMPARE(service.strategy(), "general (ALT2).bat");
        QCOMPARE(backend.steps.last(3), QStringList({"stop", "reinstall", "start"}));

        service.setAutomatic(false);
        QTRY_VERIFY(!service.automatic());
        QCOMPARE(warnings.size(), 4);
        service.setAutomatic(true);
        QTRY_COMPARE(warnings.size(), 5);
        QCOMPARE(warnings.last().at(0).toString(), "auto");
        service.resolveWarning(true);
        QTRY_VERIFY(service.automatic());
        const int before = backend.calls.load();
        service.restart();
        QTRY_COMPARE(warnings.size(), 6);
        backend.access = Service::FolderAccess::Invalid;
        service.resolveWarning(true);
        QTRY_COMPARE(service.message(), "unsafe");
        QCOMPARE(backend.calls.load(), before);
        QVERIFY(service.running());
        backend.access = Service::FolderAccess::Writable;
        service.restart();
        QTRY_COMPARE(warnings.size(), 7);
        backend.snapshot.automatic = false;
        service.resolveWarning(true);
        QTRY_COMPARE(service.message(), "conflict");
        QCOMPARE(backend.calls.load(), before);
        service.restart();
        QTRY_COMPARE(warnings.size(), 8);
        writeFile(folder + "/general.bat", "changed");
        service.resolveWarning(true);
        QTRY_COMPARE(service.message(), "changed");
        QCOMPARE(backend.calls.load(), before);
        service.toggle();
        QTRY_COMPARE(service.state(), "missing");
        QCOMPARE(warnings.size(), 8);
        QCOMPARE(fake.attempts.load(), 0);
    }

    void strategyRecovery()
    {
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        writeFile(folder + "/general (ALT2).bat", sample("general.bat") + " --other");
        const auto info = inspectFolder(folder, false);
        const auto command = Flowseal::servicePrefix(folder) + " --test";
        for (bool batch : {false, true}) {
            for (const auto &step : QStringList{"start", "reinstall"}) {
                FakeService backend;
                backend.snapshot = {"running", command, "general.bat", !batch, batch};
                const auto before = backend.snapshot;
                backend.error = "denied";
                backend.failAction = step;
                backend.onFailure = [&] { backend.error.clear(); };
                Service::Request change{"restart", before, {folder, "general (ALT2).bat", info.executable},
                                        info.fingerprint, {}, before.automatic};
                QCOMPARE(backend.perform(change), "denied");
                QCOMPARE(change.recovery, "restored");
                QVERIFY(backend.snapshot == before);
                QCOMPARE(backend.steps.last(), "start");
            }
        }
        FakeService backend;
        backend.snapshot = {"running", command, "general.bat", true};
        backend.error = "failed";
        backend.failAction = "start";
        backend.onFailure = [&] { backend.snapshot.command = "other.exe"; };
        Service::Request change{"restart", backend.snapshot, {folder, "general (ALT2).bat", info.executable},
                                info.fingerprint};
        QCOMPARE(backend.perform(change), "failed");
        QCOMPARE(change.recovery, "restoreSkipped");
        QCOMPARE(backend.steps.size(), 3);
        QCOMPARE(backend.snapshot.command, "other.exe");

        backend.snapshot = change.expected;
        backend.onFailure = {};
        QCOMPARE(backend.perform(change), "failed");
        QCOMPARE(change.recovery, "restoreFailed");
        QCOMPARE(backend.snapshot.strategy, "general.bat");
        QCOMPARE(backend.snapshot.state, "stopped");
        backend.snapshot = change.expected;
        backend.onFailure = [&] { writeFile(folder + "/general.bat", "changed"); };
        QCOMPARE(backend.perform(change), "failed");
        QCOMPARE(change.recovery, "restoreSkipped");
        QCOMPARE(backend.snapshot.strategy, "general (ALT2).bat");
    }

    void serviceFailures()
    {
        writeFile(folder + "/general.bat", "start \"Test\" /min \"%BIN%winws2.exe\" --test");
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        Connection c;
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        ServiceController service(c, process, backend);
        prepare(c, process);
        QTRY_VERIFY(service.canToggle());
        backend.error = "denied";
        backend.failAction = "start";
        service.toggle();
        QTRY_COMPARE(service.message(), "denied");
        QCOMPARE(backend.steps, QStringList({"install", "start", "rollback"}));
        QCOMPARE(service.state(), "missing");
        backend.error.clear();
        fake.external = Run::State::External;
        process.checkStatus();
        QTRY_COMPARE(service.status(), "External");
        service.toggle();
        service.restart();
        QCOMPARE(backend.calls.load(), 3);
        fake.external = Run::State::Unavailable;
        process.checkStatus();
        QTRY_COMPARE(service.status(), "Unavailable");
        QVERIFY(!service.canToggle());
        fake.external = Run::State::Off;
        process.checkStatus();
        QTRY_VERIFY(service.canToggle());

        backend.snapshot = {"running", "other.exe", "general.bat"};
        service.toggle(); // Foreign installation after the last poll.
        QTRY_COMPARE(service.state(), "otherRunning");
        QCOMPARE(service.message(), "conflict");
        QVERIFY(!service.canToggle());
        QVERIFY(!service.canConfigure());
        service.remove();
        service.setAutomatic(true);
        QCOMPARE(backend.calls.load(), 4);
        backend.snapshot = {"stopped", Flowseal::servicePrefix(folder) + " --test", "general.bat", true};
        service.refresh();
        QTRY_COMPARE(service.state(), "stopped");
        service.toggle();
        QTRY_COMPARE(service.state(), "running");
        writeFile(folder + "/general.bat", "changed");
        service.restart();
        QTRY_COMPARE(service.message(), "changed");
        QVERIFY(service.running());
        QVERIFY(QFile::remove(folder + "/bin/winws2.exe"));
        c.refresh();
        QTRY_COMPARE(c.message(), "missing");
        QVERIFY(service.canToggle());
        QVERIFY(!service.canRestart());
        backend.error = "failed";
        backend.failAction = "remove";
        service.toggle();
        QTRY_COMPARE(service.message(), "failed");
        QCOMPARE(service.state(), "stopped");
        backend.error.clear();
        service.remove();
        QTRY_COMPARE(service.state(), "missing");
        QCOMPARE(fake.attempts.load(), 0);
        Run::Target target{folder, "general (ALT).bat", "bin/winws2.exe"};
        QVERIFY(target.valid());
        for (const auto *name : {"general%PATH%.bat", "general&other.bat", "../general.bat", "service.bat"}) {
            target.strategy = name;
            QVERIFY(!target.valid());
        }
    }

    void updatePackages()
    {
        const auto digest = QByteArray(64, 'b');
        for (const QString &kind : {"portable", "exe", "msi"}) {
            const QString name = "ZapretGUI-1.0.2" + (kind == "portable" ? "-portable.zip" : "." + kind);
            const auto body = QString("{\"tag_name\":\"v1.0.2\",\"body\":\"<img src=bad>\",\"assets\":[{\"name\":\"%1\",\"size\":123,\"digest\":\"sha256:%2\",\"browser_download_url\":\"https://github.com/bxzlik/Zapret-gui/releases/download/v1.0.2/%1\"}]}")
                                  .arg(name, QString::fromLatin1(digest)).toUtf8();
            auto release = Release::parse(body, kind);
            QVERIFY(release.error.isEmpty());
            QCOMPARE(release.version, "1.0.2");
            QCOMPARE(release.notes, "<img src=bad>");
            QCOMPARE(Release::parse(body, kind == "exe" ? "portable" : "exe").error, "release");
            QCOMPARE(Release::parse(QByteArray(body).replace("github.com", "example.org"), kind).error, "release");
            QCOMPARE(Release::parse(QByteArray(body).replace(digest, "bad"), kind).error, "digest");
            QCOMPARE(Release::parse(QByteArray(body).replace("\"body\":", "\"prerelease\":true,\"body\":"), kind).error, "release");
        }
        QVERIFY(!UpdateChannel::due(0, 0, 100000, true));
        QVERIFY(UpdateChannel::due(1, 0, 100000, true));
        QVERIFY(!UpdateChannel::due(1, 0, 100000, false));
        QVERIFY(UpdateChannel::due(2, 1, 86401, false));
        QVERIFY(!UpdateChannel::due(2, 1, 86400, false));
        QVERIFY(!UpdateChannel::due(3, 1, 86401, false));
        QVERIFY(UpdateChannel::due(3, 1, 604801, false));
        QVERIFY(UpdateChannel::due(3, 100, 1, false));
    }

    void channelRoundTrip()
    {
        struct Source final : ReleaseDownload {
            int checks = 0, downloads = 0;
            QString version;
            void start(const QString &tag, const QString &, bool check) override {
                check ? ++checks : ++downloads;
                version = tag;
            }
            void fetch(const Release &release) override {
                ++downloads;
                version = release.version;
            }
        };
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        writeFile(folder + "/lists/list-general-user.txt", "first.example\n");
        Connection c;
        c.check(QUrl::fromLocalFile(folder));
        QTRY_COMPARE(c.version(), "2.0.0");
        c.choose("general.bat");
        QTRY_COMPARE(c.strategy(), "general.bat");
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        ServiceController service(c, process, backend);
        QTRY_COMPARE(process.status(), "Off");
        QTRY_COMPARE(service.state(), "missing");
        const auto root = temp.filePath("channel-cache");
        QVERIFY(QDir().mkdir(root));
        UpdateChannel::Storage store{[root](const QString &, const QString &, bool) { return root; },
                                     [root](const QString &p) { return p.startsWith(root + "/"); }};
        auto network = std::make_unique<Source>();
        auto *source = network.get();
        UpdateChannel updates(store, std::move(network), &c, &service);
        QSignalSpy offered(&updates, &UpdateChannel::available);
        const auto baseline = archive(files);
        auto old = releaseFor(baseline);
        old.version = "2.0.0";
        const auto zip = archive(files, {{"service.bat", sample("service.bat").replace("2.0.0", "2.4.0")}});
        auto next = releaseFor(zip);
        next.version = "2.4.0";
        next.notes = "changes";
        next.url = QUrl("https://example.org/release.zip");
        updates.start();
        QTRY_COMPARE(source->checks, 1);
        emit source->finished(next, {});
        QCOMPARE(updates.notes(), "changes");
        QCOMPARE(offered.size(), 1);
        QCOMPARE(source->downloads, 0);
        updates.check();
        emit source->finished(next, {});
        QCOMPARE(offered.size(), 1);
        updates.setInterval(0);
        updates.install(false);
        emit source->progress(47);
        QCOMPARE(updates.progress(), 47);
        updates.cancel();
        QCOMPARE(updates.message(), "cancelled");
        QCOMPARE(c.version(), "2.0.0");
        updates.install(false);
        QCOMPARE(source->version, "2.4.0");
        emit source->finished(next, "corrupt");
        emit source->finished(old, baseline);
        QTRY_COMPARE(updates.message(), "hash");
        QCOMPARE(c.version(), "2.0.0");
        updates.install(false);
        emit source->finished(next, zip);
        QCOMPARE(source->version, "2.0.0");
        emit source->finished(old, baseline);
        QTRY_VERIFY(updates.stage().isEmpty());
        QCOMPARE(updates.message(), "installed");
        QCOMPARE(c.version(), "2.4.0");
        QCOMPARE(updates.previous(), "2.0.0");
        QCOMPARE(updates.latest(), "");
        const auto saved = c.folder();
        writeFile(saved + "/lists/list-general-user.txt", "after.example\n");
        auto offline = std::make_unique<Source>();
        auto *requests = offline.get();
        UpdateChannel reopened(store, std::move(offline), &c, &service);
        QCOMPARE(reopened.previous(), "2.0.0");
        reopened.install(true);
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.message(), "installed");
        QCOMPARE(reopened.version(), "2.0.0");
        QCOMPARE(reopened.previous(), "2.4.0");
        QCOMPARE(requests->downloads, 0);
        QCOMPARE(c.strategy(), "general.bat");
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(c.folder() + "/lists/list-general-user.txt", data), "");
        QCOMPARE(data.value(), "after.example\n");
        QCOMPARE(ListFiles::read(folder + "/lists/list-general-user.txt", data), "");
        QCOMPARE(data.value(), "first.example\n");
        QCOMPARE(backend.calls.load(), 0);
        QCOMPARE(fake.starts.load(), 0);
    }

    void portableUpdate()
    {
        const auto app = folder + "/app";
        const QStringList names{"ZapretGUI/ZapretGUI.exe", "ZapretGUI/ZapretUpdate.exe",
            "ZapretGUI/ZapretStartup.exe", "ZapretGUI/Qt6Core.dll", "ZapretGUI/Qt6Network.dll",
            "ZapretGUI/qml/QtQuick/Controls/images/indicator@2x.png", "ZapretGUI/package.txt"};
        const auto old = archive(names + QStringList{"ZapretGUI/old.dll"},
                                 {{"ZapretGUI/package.txt","portable"}, {"ZapretGUI/ZapretGUI.exe","first"}});
        const auto next = archive(names + QStringList{"ZapretGUI/plugins/new.dll"},
                                  {{"ZapretGUI/package.txt","portable"}, {"ZapretGUI/ZapretGUI.exe","second"}});
        Packages pair{{releaseFor(old), old}, {releaseFor(next), next}, app};
        pair.previous.release.version = "1.0.0";
        pair.current.release.version = "1.0.1";
        QVERIFY(pair.save(folder + "/pending"));
        QVERIFY(publishPair(folder + "/pending", folder + "/pair"));
        QCOMPARE(Packages::read(folder + "/pair", true).previous.release.version, "1.0.0");
        QCOMPARE(Packages::read(folder + "/pair").current.bytes, next);
        QVERIFY(pair.previous.release.extract(old, folder, false, true).isEmpty());
        QVERIFY(QDir().rename(folder + "/ZapretGUI", app));
        QCOMPARE(packageKind(app), "portable");
        writeFile(app + "/personal.txt", "keep");
        QCOMPARE(GuiInstall::prepare(pair, "portable", folder, false), "");
        QStringList starts;
        const auto failed = GuiInstall::apply("portable", app, folder, {}, [&](const QString &version) {
            starts << version;
            return version == "1.0.0";
        }, pair);
        QCOMPARE(failed, "restored");
        QCOMPARE(starts, QStringList({"1.0.1", "1.0.0"}));
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(app + "/ZapretGUI.exe", data), "");
        QCOMPARE(data.value(), "first");
        QVERIFY(!QFileInfo::exists(app + "/plugins/new.dll"));
        writeFile(app + "/plugins/new.dll", "local");
        QCOMPARE(GuiInstall::replacePortable(app, folder + "/old/ZapretGUI", folder + "/next/ZapretGUI"), "conflict");
        QCOMPARE(ListFiles::read(app + "/ZapretGUI.exe", data), "");
        QCOMPARE(data.value(), "first");
        QVERIFY(QFile::remove(app + "/plugins/new.dll"));
        QCOMPARE(GuiInstall::apply("portable", app, folder, {}, [](const QString &) { return true; }, pair), "");
        QVERIFY(!QFileInfo::exists(app + "/old.dll"));
        QCOMPARE(ListFiles::read(app + "/ZapretGUI.exe", data), "");
        QCOMPARE(data.value(), "second");
        QCOMPARE(ListFiles::read(app + "/personal.txt", data), "");
        QCOMPARE(data.value(), "keep");
        QFile corrupt(folder + "/pair");
        QVERIFY(corrupt.open(QIODevice::ReadWrite) && corrupt.seek(corrupt.size() - 3));
        QVERIFY(corrupt.write("xyz") == 3);
        corrupt.close();
        QVERIFY(Packages::read(folder + "/pair").previous.bytes.isEmpty());
        QCOMPARE(GuiInstall::prepare(pair, "portable", folder, true), "cancelled");
    }

    void installerUpdate()
    {
        for (const QString &kind : {"exe", "msi"}) {
            Packages pair{{releaseFor("old"), "old"}, {releaseFor("new"), "new"}, folder};
            pair.previous.release.version = "1.0.0";
            pair.current.release.version = "1.0.1";
            QCOMPARE(GuiInstall::prepare(pair, kind, folder, false), "");
            QStringList attempts;
            auto run = [&](const QString &type, const QString &path) {
                attempts.append(QFileInfo(path).fileName());
                return type == kind && path.endsWith("old." + type);
            };
            QCOMPARE(GuiInstall::apply(kind, folder, folder, run, [](const QString &v) { return v == "1.0.0"; }, pair), "restored");
            QCOMPARE(attempts, QStringList({"next." + kind, "old." + kind}));
            writeFile(folder + "/next." + kind, "changed");
            attempts.clear();
            QCOMPARE(GuiInstall::apply(kind, folder, folder, run, [](const QString &) { return true; }, pair), "restored");
            QVERIFY(attempts.isEmpty());
        }
    }

    void flowMigration()
    {
        QMap<QString, QByteArray> changes{{"lists/list-general.txt","a.example\nb.example\nc.example\n"},
                                          {"utils/youtube_ws.enabled","mode=disabled"},
                                          {"bin/udp.bin","fake"}};
        const auto names = files + QStringList{"utils/youtube_ws.enabled","bin/udp.bin"};
        const auto old = archive(names, changes);
        changes["service.bat"] = sample("service.bat").replace("2.0.0", "2.1.0");
        changes["lists/list-general.txt"] = "a.example\nc.example\nnew.example\n";
        changes["bin/udp.bin"] = "newfake";
        const auto zip = archive(names, changes);
        const auto base = releaseFor(old).unpack(old, temp.path(), false);
        const auto active = releaseFor(old).unpack(old, temp.path(), false);
        const auto target = releaseFor(zip).unpack(zip, temp.path(), false);
        QVERIFY(base.compatible() && active.compatible() && target.compatible());
        writeFile(active.folder + "/lists/list-general.txt", "# comment\nb.example\nc.example\nmy.example\n");
        writeFile(active.folder + "/lists/list-general-user.txt", "# user\r\none.example\r\n");
        writeFile(active.folder + "/lists/ipset-all.txt", "");
        writeFile(active.folder + "/lists/ipset-all.txt.backup", "192.0.2.1\n");
        writeFile(active.folder + "/bin/ACTIVE_GAME_UDP.bin", "fake");
        writeFile(active.folder + "/utils/game_filter.enabled", "mode=all\ntcp=123\nudp=80");
        writeFile(active.folder + "/utils/check_updates.enabled", "ENABLED");
        FlowMigration migration;
        QCOMPARE(migration.prepare(active, base, target, "missing.bat", false), "incompatible");
        QCOMPARE(migration.prepare(active, base, target, "general.bat", false), "");
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(target.folder + "/lists/list-general.txt", data), "");
        QCOMPARE(data.value(), "# comment\nc.example\nmy.example\nnew.example\n");
        QCOMPARE(ListFiles::read(target.folder + "/lists/list-general-user.txt", data), "");
        QCOMPARE(data.value(), "# user\r\none.example\r\n");
        QCOMPARE(ListFiles::read(target.folder + "/bin/ACTIVE_GAME_UDP.bin", data), "");
        QCOMPARE(data.value(), "newfake");
        const auto migrated = Flowseal::Settings::read(target.folder);
        QCOMPARE(migrated.values["ipset"].toInt(), 2);
        QCOMPARE(migrated.values["game"].toInt(), 1);
        QCOMPARE(migrated.values["updates"].toInt(), 1);
        QCOMPARE(migrated.values["tcp"].toString(), "123");
        QCOMPARE(migrated.files["lists/ipset-all.txt.backup"].value(), "192.0.2.1\n");
        QVERIFY(migration.unchanged());
        writeFile(active.folder + "/lists/list-general-user.txt", "changed");
        QVERIFY(!migration.unchanged());
    }

    void switchRelease()
    {
        writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
        const auto zip = archive(files + QStringList{"utils/youtube_ws.enabled"},
            {{"service.bat", sample("service.bat").replace("2.0.0", "2.1.0")},
             {"utils/youtube_ws.enabled", "mode=disabled"}});
        auto next = releaseFor(zip).unpack(zip, temp.path(), false);
        QVERIFY(next.compatible());
        Connection c;
        c.check(QUrl::fromLocalFile(folder));
        QTRY_COMPARE(c.version(), "2.0.0");
        c.choose("general.bat");
        QTRY_COMPARE(c.strategy(), "general.bat");
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        backend.snapshot = {"running", Flowseal::servicePrefix(folder) + " --test", c.strategy(), true, true};
        const auto old = backend.snapshot;
        ServiceController service(c, process, backend);
        QTRY_VERIFY(service.running());
        QVERIFY(service.switchRelease(next, [] { return false; }));
        QTRY_VERIFY(!service.busy());
        QCOMPARE(service.message(), "changed");
        QCOMPARE(backend.calls.load(), 0);
        QSignalSpy switched(&service, &ServiceController::switched);
        backend.error = "denied";
        backend.failAction = "start";
        backend.onFailure = [&] { backend.error.clear(); };
        QVERIFY(service.switchRelease(next));
        QVERIFY(!service.switchRelease(next));
        QTRY_COMPARE(switched.size(), 1);
        QCOMPARE(service.recovery(), "restored");
        QVERIFY(backend.snapshot == old);
        QCOMPARE(c.version(), "2.0.0");
        QCOMPARE(backend.steps, QStringList({"stop","reinstall","start","reinstall","start"}));
        backend.steps.clear();
        backend.error = "failed";
        backend.onFailure = [&] { backend.snapshot.command = "external"; };
        QVERIFY(service.switchRelease(next));
        QTRY_COMPARE(switched.size(), 2);
        QCOMPARE(service.recovery(), "restoreSkipped");
        QCOMPARE(backend.snapshot.command, "external");
        QCOMPARE(backend.steps, QStringList({"stop","reinstall","start"}));
        backend.error.clear();
        backend.snapshot = old;
        service.refresh();
        QTRY_VERIFY(service.running());
        QVERIFY(service.switchRelease(next));
        QTRY_COMPARE(switched.size(), 3);
        QCOMPARE(c.version(), "2.1.0");
        QVERIFY(service.running() && service.automatic() && service.fromBatch());
        QCOMPARE(c.strategy(), "general.bat");
        QVERIFY(backend.snapshot.belongsTo(next.folder));
        Connection reopened;
        QTRY_COMPARE(reopened.version(), "2.1.0");
        QTRY_COMPARE(reopened.strategy(), "general.bat");
        QCOMPARE(fake.starts.load(), 0);
        backend.snapshot.state = "stopped";
        service.refresh();
        QTRY_COMPARE(service.state(), "stopped");
        backend.steps.clear();
        QVERIFY(service.switchRelease(inspectFolder(folder, false)));
        QTRY_COMPARE(switched.size(), 4);
        QCOMPARE(backend.steps, QStringList({"reinstall"}));
        QCOMPARE(c.version(), "2.0.0");
        QCOMPARE(service.state(), "stopped");
        QVERIFY(service.automatic());
    }

    void ui()
    {
        QFETCH(int, theme);
        QFETCH(int, language);
        QFETCH(bool, batch);
        QSettings settings;
        settings.setValue("Interface/appearance", theme);
        settings.setValue("Interface/language", language);
        writeFile(folder + "/service.bat", sample("service.bat") +
            "call :youtube_ws_mode ws-disorder2 \"test\" \"\"\n"
            "set \"YoutubeWSOptions=--test\"\nset \"YoutubeWSProfile=--test=%YoutubeWSActions%\"\n");
        for (int i = 11; i <= 30; ++i)
            writeFile(folder + QString("/general (ALT%1).bat").arg(i),
                      "start \"Test\" /min \"%BIN%winws2.exe\" --test");

        Connection connection;
        FakeProcess fake;
        ProcessController process(connection, fake);
        FakeService backend;
        if (batch) {
            writeFile(folder + "/utils/youtube_ws.enabled", "mode=disabled");
            backend.snapshot = Service::Snapshot::fromConfig(language ? "stopped" : "running",
                Flowseal::servicePrefix(folder) + " --test", true, "zapret", "general (ALT12)", true, "LocalSystem");
        }
        ServiceController service(connection, process, backend);
        FakeTools tools;
        DiagnosticsController diagnostics(connection, process, service, fake, tools);
        QSettings run(folder + "/run.ini", QSettings::IniFormat);
        Startup startup(run, folder + "/helper.bat");
        ListEditor lists;
        FlowsealController controls(folder + "/system/hosts");
        UpdateChannel guiUpdates({});
        UpdateChannel flowUpdates({}, &connection, &service);
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"platform", QVariant::fromValue(this)}, {"chrome", QVariant::fromValue(this)},
                                     {"diagnosticsModel", QVariant::fromValue(&diagnostics)},
                                     {"guiUpdates", QVariant::fromValue(&guiUpdates)},
                                     {"flowUpdates", QVariant::fromValue(&flowUpdates)},
                                     {"startup", QVariant::fromValue(&startup)},
                                     {"service", QVariant::fromValue(&service)},
                                     {"lists", QVariant::fromValue(&lists)},
                                     {"controls", QVariant::fromValue(&controls)},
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
        if (batch) {
            QTRY_VERIFY(service.fromBatch());
            QTRY_VERIFY(service.canToggle());
            auto *choice = window->findChild<QQuickItem *>("strategy");
            auto *power = window->findChild<QQuickItem *>("power");
            QVERIFY(choice && power && power->isEnabled());
            QCOMPARE(choice->property("text").toString(), "general (ALT12).bat");
            QCOMPARE(power->property("primary").toBool(), language == 0);
            capture("batch");
            backend.access = Service::FolderAccess::Writable;
            auto *warning = window->findChild<QObject *>("serviceWarning");
            auto *cancel = window->findChild<QQuickItem *>("cancelServiceWarning");
            auto *accept = window->findChild<QQuickItem *>("acceptServiceWarning");
            QVERIFY(warning && cancel && accept);
            if (language) {
                window->hide();
                auto *toggle = window->findChild<QObject *>("trayToggle");
                QVERIFY(toggle && QMetaObject::invokeMethod(toggle, "triggered"));
            } else {
                service.restart();
            }
            QTRY_VERIFY_WITH_TIMEOUT(service.status() == "Confirming" || !service.busy(), 2000);
            QVERIFY2(service.status() == "Confirming", qPrintable(service.message()));
            QTRY_VERIFY(window->isVisible());
            QTRY_VERIFY(warning->property("opened").toBool());
            QTRY_VERIFY(cancel->hasActiveFocus());
            QCOMPARE(accept->property("text").toString(), language ? "Turn on Zapret" : "Перезапустить");
            capture("warning");
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY(!service.busy());
            QCOMPARE(backend.calls.load(), 0);
            if (language) {
                power->forceActiveFocus();
                QTest::keyClick(window, Qt::Key_Return);
                QTRY_VERIFY(warning->property("opened").toBool());
                accept->forceActiveFocus();
                QTest::keyClick(window, Qt::Key_Return);
                QTRY_VERIFY(service.running());
                QCOMPARE(backend.steps, QStringList({"start"}));
            }
            window->close();
            QCOMPARE(backend.calls.load(), language ? 1 : 0);
            QCOMPARE(fake.attempts.load(), 0);
            return;
        }
        capture("initial");
        QTest::keyClick(window, Qt::Key_4, Qt::ControlModifier);
        QTRY_COMPARE(window->property("page").toInt(), 3);
        QTRY_VERIFY(!diagnostics.scanning());
        QVERIFY(!diagnostics.system().contains("files"));
        QVERIFY(!window->findChild<QQuickItem *>("prepareTest")->isEnabled());
        capture("noRelease");
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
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
        QTRY_VERIFY(!popup->property("visible").toBool());
        capture("ready");
        const auto hosts = folder + "/system/hosts";
        const QByteArray original = "127.0.0.1 localhost\n";
        writeFile(hosts, original);
        writeFile(folder + "/bin/fixture.bin", "fake");
        Flowseal::Preview changes;
        QCOMPARE(changes.prepareHosts(hosts, "192.0.2.1 new.example\n", false), "");
        QCOMPARE(changes.apply(), "");
        QTest::keyClick(window, Qt::Key_3, Qt::ControlModifier);
        QTRY_COMPARE(window->property("page").toInt(), 2);
        QTRY_VERIFY(!controls.values().isEmpty());
        capture("filters");
        const auto findVisual = [](auto &find, QQuickItem *parent, const QString &name) -> QQuickItem * {
            if (parent->objectName() == name)
                return parent;
            for (auto *child : parent->childItems()) {
                if (auto *item = find(find, child, name))
                    return item;
            }
            return nullptr;
        };
        auto press = [&](const char *name) {
            auto *item = findVisual(findVisual, window->contentItem(), name);
            QVERIFY2(item && item->isVisible() && item->isEnabled(), name);
            item->forceActiveFocus(Qt::TabFocusReason);
            QTest::keyClick(window, Qt::Key_Return);
        };
        press("editPorts");
        auto *tcp = window->findChild<QQuickItem *>("tcp");
        QVERIFY(tcp);
        QTRY_VERIFY(tcp->hasActiveFocus());
        tcp->setProperty("text", "0");
        QVERIFY(!window->findChild<QQuickItem *>("savePorts")->isEnabled());
        tcp->setProperty("text", "1,3-4");
        capture("ports");
        press("savePorts");
        QTRY_COMPARE(controls.values()["tcp"].toString(), "1,3-4");
        press("youtubePicker");
        auto *wsMenu = window->findChild<QObject *>("youtubeMenu");
        QVERIFY(wsMenu);
        QTRY_VERIFY(wsMenu->property("opened").toBool());
        capture("youtube");
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(controls.values()["youtube"].toInt(), 3);
        QTRY_VERIFY(!wsMenu->property("visible").toBool());
        window->setProperty("controlTab", 1);
        capture("updates");
        QTRY_VERIFY(controls.stage().isEmpty());
        press("restoreHosts");
        auto *review = window->findChild<QObject *>("reviewFiles");
        QVERIFY(review);
        QTRY_VERIFY(review->property("opened").toBool());
        capture("review");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(controls.preview()["kind"].toString().isEmpty());
        ListFiles::Snapshot data;
        QCOMPARE(ListFiles::read(hosts, data), "");
        QCOMPARE(data.value(), changes.replacement);
        press("restoreHosts");
        QTRY_VERIFY(review->property("opened").toBool());
        press("applyFiles");
        QTRY_COMPARE(controls.message(), "saved");
        QCOMPARE(ListFiles::read(hosts, data), "");
        QCOMPARE(data.value(), original);
        QCOMPARE(fake.starts.load(), 0);
        window->setProperty("page", 4);
        capture("settingsTop");
        press("openUpdates");
        auto *updates = window->findChild<QObject *>("updates");
        QTRY_VERIFY(updates && updates->property("opened").toBool());
        press("updateInterval0");
        QCOMPARE(guiUpdates.interval(), 0);
        QCOMPARE(flowUpdates.interval(), 2);
        press("updateComponent1");
        press("updateInterval3");
        QCOMPARE(flowUpdates.interval(), 3);
        QCOMPARE(QSettings().value("Updates/Flowseal/interval").toInt(), 3);
        QCOMPARE(QSettings().value("Updates/GUI/interval").toInt(), 0);
        capture("channels");
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!updates->property("visible").toBool());
        press("serviceStartup0");
        QVERIFY(!service.automatic());
        QCOMPARE(backend.calls.load(), 0);
        press("autoGui1");
        QVERIFY(startup.enabled());
        press("startInTray1");
        press("closeToTray1");
        press("notifications0");
        capture("settings");
        QVERIFY(!window->property("startHidden").toBool());
        window->setProperty("trayReady", true);
        QVERIFY(window->property("startHidden").toBool());
        QTest::keyClick(window, Qt::Key_1, Qt::ControlModifier);
        QTRY_VERIFY(window->findChild<QQuickItem *>("power"));
        button = window->findChild<QQuickItem *>("strategy");
        QVERIFY(button);
        auto *power = window->findChild<QQuickItem *>("power");
        auto *restart = window->findChild<QQuickItem *>("restart");
        QVERIFY(power && restart);
        QTRY_VERIFY(power->isEnabled());
        power->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(service.running());
        QVERIFY(restart->isVisible());
        QVERIFY(button->isEnabled());
        QVERIFY(!service.automatic());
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
        QCOMPARE(fake.starts.load(), 0);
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
        QVERIFY(!window->isVisible());
        auto *exit = window->findChild<QObject *>("trayExit");
        auto *toggle = window->findChild<QObject *>("trayToggle");
        QVERIFY(exit && toggle && !toggle->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(exit, "triggered"));
        QTRY_VERIFY(window->isVisible());
        QCOMPARE(input->property("text").toString(), "bad");
        QTRY_VERIFY(guard->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guard->property("visible").toBool());
        window->setProperty("trayReady", false);
        QVERIFY(!window->close());
        QTRY_VERIFY(guard->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!guard->property("visible").toBool());
        window->setProperty("trayReady", true);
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
        QTRY_VERIFY(!service.busy());
        QCOMPARE(backend.steps.count("start"), 2);
        QTRY_VERIFY(service.running());
        QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
        power->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Space);
        QTRY_COMPARE(service.state(), "missing");
        const auto center = power->mapToScene({power->width() / 2, power->height() / 2}).toPoint();
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center);
        QCOMPARE(service.status(), "Off");
        QCOMPARE(fake.starts.load(), 0);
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
        QTRY_VERIFY(!diagnostics.scanning());
        capture("overview");
        press("diagnosticsTab1");
        capture("tests");
        press("prepareTest");
        QTRY_COMPARE(diagnostics.stage(), "confirm");
        QVERIFY(!toggle->property("enabled").toBool());
        capture("confirm");
        press("confirmTest");
        QTRY_COMPARE(diagnostics.message(), "done");
        QTRY_VERIFY(process.readyToStart());
        capture("results");
        press("diagnosticsTab2");
        capture("events");
        auto *open = window->findChild<QObject *>("trayOpen");
        QVERIFY(open);
        window->close();
        QVERIFY(!window->isVisible());
        QVERIFY(!window->property("allowClose").toBool());
        QVERIFY(toggle->property("enabled").toBool());
        QVERIFY(QMetaObject::invokeMethod(toggle, "triggered"));
        QTRY_VERIFY(service.running());
        QCOMPARE(fake.starts.load(), 1);
        QCOMPARE(backend.steps.count("start"), 3);
        auto *choice = window->findChild<QObject *>("trayStrategy16");
        QVERIFY(choice);
        QVERIFY(QMetaObject::invokeMethod(choice, "triggered"));
        QTRY_COMPARE(service.strategy(), connection.strategies().at(16));
        QVERIFY(service.running());
        QCOMPARE(connection.strategy(), service.strategy());
        QCOMPARE(backend.steps.count("start"), 4);
        QCOMPARE(fake.starts.load(), 1);
        QVERIFY(QMetaObject::invokeMethod(open, "triggered"));
        QTRY_VERIFY(window->isVisible());
        QVERIFY(QMetaObject::invokeMethod(exit, "triggered"));
        QTRY_VERIFY(!window->isVisible());
        QVERIFY(service.running());
    }

    void githubSettings()
    {
        if (!qEnvironmentVariableIsSet("ZAPRET_TEST_GITHUB"))
            QSKIP("Opt in to the live settings check with ZAPRET_TEST_GITHUB");
        const auto hosts = folder + "/system/hosts";
        writeFile(hosts, "127.0.0.1 localhost\n");
        FlowsealController model(hosts);
        model.open(folder, "2.0.0");
        QTRY_VERIFY(!model.values().isEmpty());
        Connection c;
        c.check(QUrl::fromLocalFile(folder));
        QTRY_COMPARE(c.version(), "2.0.0");
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        ServiceController service(c, process, backend);
        UpdateChannel channel({}, &c, &service);
        channel.check();
        channel.cancel();
        QCOMPARE(channel.message(), "cancelled");
        channel.check();
        QTRY_VERIFY_WITH_TIMEOUT(channel.stage().isEmpty(), 30000);
        QVERIFY2(channel.message() == "current" || channel.message() == "available", qPrintable(channel.message()));
        for (auto kind : {"ipset", "hosts"}) {
            model.request(kind);
            QTRY_VERIFY_WITH_TIMEOUT(model.stage().isEmpty(), 30000);
            QVERIFY2(model.preview()["kind"].toString() == kind, qPrintable(model.message()));
            QVERIFY(model.preview()["count"].toInt() > 0);
            qInfo() << kind << model.preview()["count"].toInt();
            model.confirm();
            QTRY_COMPARE(model.message(), "saved");
        }
    }


    void github()
    {
        if (!qEnvironmentVariableIsSet("ZAPRET_TEST_GITHUB"))
            QSKIP("Opt in to the live release check with ZAPRET_TEST_GITHUB");
        TestCache cache;
        Connection c(temp.filePath("download"), &cache);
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
        QCOMPARE(c.trustedDriver().size(), 32);
        QCOMPARE(cache.read(c.version()), c.trustedDriver());
        // A mismatching local DLL must trigger the matching tag, never latest.
        auto local = inspectFolder(c.folder(), false);
        local.driverDigest = QByteArray(32, 'x');
        DriverTrust trust(&cache);
        trust.select(local, false);
        QCOMPARE(trust.status(), "driverChecking");
        QTRY_VERIFY_WITH_TIMEOUT(trust.status() != "driverChecking", 90000);
        QCOMPARE(trust.status(), "driverMismatch");
        QVERIFY(trust.digest().isEmpty());
        QCOMPARE(cache.read(c.version()), c.trustedDriver());
        c.choose(c.strategies().first());
        QTRY_VERIFY(c.stage().isEmpty());
        Connection reopened;
        QTRY_VERIFY(reopened.stage().isEmpty());
        QCOMPARE(reopened.strategy(), c.strategies().first());
        QVERIFY(c.compatible());
        {
            // Exercise the real DLL hash on isolated download data only.
            // No library is loaded and neither probe talks to Windows services.
            const auto sys = c.folder() + "/bin/WinDivert64.sys";
            Service::Request removal{"remove", {}, {c.folder(), c.strategy(), c.executable()}, c.fingerprint()};
            removal.trustedDriver = c.trustedDriver();
            bool idle = true;
            int installed = 0, copies = 0;
            const Service::DriverProbe probe{
                [&](const QString &) { ++installed; return false; },
                [&](const QByteArray &bytes) { ++copies; return idle && !bytes.isEmpty(); }
            };
            QVERIFY(Service::canRemoveDriver(removal, sys, true, probe));
            idle = false;
            QVERIFY(!Service::canRemoveDriver(removal, sys, true, probe));
            QVERIFY(!Service::canRemoveDriver(removal, sys + ".old", true, probe));
            QVERIFY(Service::canRemoveDriver(removal, sys, false, probe));
            QCOMPARE(installed, 0);
            QCOMPARE(copies, 2);
            const auto actual = Flowseal::Settings::read(c.folder());
            QCOMPARE(actual.error, "");
            for (const auto &name : c.strategies()) {
                QString command;
                const auto error = Flowseal::serviceCommand({c.folder(), name, c.executable()}, c.fingerprint(), command);
                QVERIFY2(error.isEmpty(), qPrintable(name + " " + error));
                QVERIFY(command.contains("--chdir "));
                QVERIFY(!command.contains('%'));
            }
            QVERIFY(!actual.candidates.isEmpty());
            qInfo() << "Available .bin files" << actual.candidates.size();
        }
        qInfo() << "Verified release" << c.version() << c.strategies().size() << "strategies";
        // Only alter the isolated download. All service and process calls are fakes.
        writeFile(c.folder() + "/bin/WinDivert.dll", "mismatched fixture");
        c.refresh();
        QTRY_VERIFY(c.stage().isEmpty());
        QVERIFY(c.launchBlocked());
        c.choose(c.compatibleStrategies().first());
        QTRY_VERIFY(c.stage().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(c.driverStatus(), "driverMismatch", 90000);
        QVERIFY(c.strategyCompatible());
        FakeProcess fake;
        ProcessController process(c, fake);
        FakeService backend;
        ServiceController service(c, process, backend);
        QTRY_COMPARE(process.status(), "Off");
        QTRY_COMPARE(service.state(), "missing");
        QVERIFY(!service.canToggle());
        QVERIFY(!process.beginTests());
        backend.snapshot = {"running", Flowseal::servicePrefix(c.folder()) + " --test", c.strategy(), false};
        service.refresh();
        QTRY_VERIFY(service.running());
        QVERIFY(!service.canRestart());
        service.setAutomatic(true);
        service.choose(c.compatibleStrategies().last());
        QCOMPARE(backend.calls.load(), 0);
        QVERIFY(service.canToggle());
        service.toggle();
        QTRY_COMPARE(service.state(), "missing");
        QCOMPARE(backend.steps, QStringList({"stop", "remove"}));
    }
};

QTEST_MAIN(DistributionTest)
#include "DistributionTest.moc"
