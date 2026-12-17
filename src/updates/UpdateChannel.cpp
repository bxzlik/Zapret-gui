#include "UpdateChannel.h"
#include "GuiInstall.h"
#include "zapret/Flowseal.h"
#include "platform/ServiceFolder.h"
#include <QScopeGuard>
#include <QUuid>
#include <qt_windows.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QLockFile>
#include <QProcess>
#include <QtConcurrentRun>

namespace {
bool newer(const QString &version, const QString &installed)
{
    QString parsed;
    return Flowseal::checkVersion(version.toUtf8(), installed, parsed) == "newVersion" && parsed == version;
}

QString stageRunner(const QString &root, const QString &source)
{
    using namespace Service;
    QLockFile lock(root + "/running.lock");
    if (!lock.tryLock(0))
        return "conflict";
    for (const auto *name : {"ZapretUpdate.exe", "Qt6Core.dll", "Qt6Network.dll", "msvcp140.dll",
                             "msvcp140_atomic_wait.dll", "msvcp140_1.dll", "msvcp140_2.dll", "vcruntime140.dll", "vcruntime140_1.dll"}) {
        const auto src = source + "/" + name, dest = root + "/" + name;
        if (!QFileInfo::exists(src) && !src.endsWith(".exe") && !src.endsWith("/Qt6Core.dll")
            && !src.endsWith("/Qt6Network.dll"))
            continue;
        if (inspectPath(src) != FolderAccess::Protected
            || (QFileInfo::exists(dest) && !QFile::remove(dest))
            || !QFile::copy(src, dest) || inspectPath(dest) != FolderAccess::Protected)
            return "write";
    }
    return {};
}

// Only exit once the helper has opened our process and checked its inputs.
bool startRunner(const QString &job, const QString &kind)
{
    const auto dir = QFileInfo(job).path();
    const auto event = "Local\\ZapretGUI.Helper." + QUuid::createUuid().toString(QUuid::Id128);
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, event.toStdWString().c_str());
    if (!ready)
        return false;
    const auto close = qScopeGuard([&] { CloseHandle(ready); });
    const QStringList args{QString::number(QCoreApplication::applicationPid()), QFileInfo(job).fileName(), kind, event};
    qint64 pid = 0;
    if (!QProcess::startDetached(dir + "/ZapretUpdate.exe", args, dir, &pid))
        return false;
    HANDLE helper = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!helper)
        return false;
    const auto release = qScopeGuard([&] { CloseHandle(helper); });
    HANDLE handles[]{ready, helper};
    return WaitForMultipleObjects(2, handles, FALSE, 60000) == WAIT_OBJECT_0;
}
} // namespace

UpdateChannel::UpdateChannel(const QString &programFiles, Connection *connection, ServiceController *service)
    : UpdateChannel({[programFiles](const QString &kind, const QString &app, bool create) {
                         return updateDirectory(programFiles, kind, app, create);
                     }, [](const QString &path) {
                         return Service::inspectPath(path) == Service::FolderAccess::Protected;
                     }}, std::make_unique<ReleaseDownload>(), connection, service)
{
}

UpdateChannel::UpdateChannel(Storage storage, std::unique_ptr<ReleaseDownload> network, Connection *connection,
                             ServiceController *service)
    : m_storage(std::move(storage)), m_connection(connection), m_service(service), m_network(std::move(network))
{
    m_kind = connection ? QString() : packageKind(QCoreApplication::applicationDirPath());
    m_prefix = connection ? "Updates/Flowseal/" : "Updates/GUI/";
    m_interval = qBound(0, QSettings().value(m_prefix + "interval", 2).toInt(), 3);
    connect(&m_timer, &QTimer::timeout, this, &UpdateChannel::schedule);
    connect(m_network.get(), &ReleaseDownload::finished, this, &UpdateChannel::receive);
    connect(m_network.get(), &ReleaseDownload::progress, this, [this](int value) {
        m_progress = value;
        emit changed();
    });
    if (connection) {
        connect(connection, &Connection::changed, this, [this] {
            if (m_stage != "switching" && m_connection->stage().isEmpty()
                && (folder() != m_folder || m_connection->version() != m_version))
                reset();
        });
        connect(service, &ServiceController::switched, this, [this](const QString &error) {
            if (m_stage != "switching")
                return;
            if (!error.isEmpty())
                return finish(error);
            const auto path = m_job->path();
            const auto root = QFileInfo(path).path();
            const auto cache = root + "/pair";
            const auto old = m_storage.protectedPath(cache) ? Packages::read(cache, true) : Packages{};
            const auto saved = publishPair(path + "/pair", cache);
            if (saved && old.folder == m_folder && !old.retired.isEmpty())
                QThreadPool::globalInstance()->start([old, root] { old.prune(root); });
            finish({});
            reset();
            finish(!saved ? "cacheError" : m_connection->message() == "settings" ? "settings" : "installed");
        });
    }
    connect(&m_worker, &QFutureWatcher<Prepared>::finished, this, [this] {
        auto prepared = m_worker.future().takeResult();
        m_job = prepared.job;
        if (*m_stop || !prepared.error.isEmpty())
            return finish(*m_stop ? "cancelled" : prepared.error);
        m_stage = "switching";
        emit changed();
        if (m_connection) {
            auto unchanged = [data = std::move(prepared.migration)] { return data.unchanged(); };
            if (!m_service->switchRelease(std::move(prepared.target), std::move(unchanged)))
                finish("conflict");
        } else {
            m_helper.setFuture(QtConcurrent::run(startRunner, m_job->path(), m_kind));
        }
    });
    connect(&m_helper, &QFutureWatcher<bool>::finished, this, [this] {
        if (!m_helper.result())
            return finish("helper");
        m_job->setAutoRemove(false);
        emit exiting();
    });
    reset();
}

UpdateChannel::~UpdateChannel()
{
    if (m_stop)
        *m_stop = true;
    m_worker.waitForFinished();
    m_helper.waitForFinished();
}

QString UpdateChannel::folder() const
{
    return m_connection ? QDir::fromNativeSeparators(m_connection->folder()) : QCoreApplication::applicationDirPath();
}

void UpdateChannel::refreshPrevious()
{
    const auto root = m_storage.directory(m_kind, m_folder, false);
    m_previous.clear();
    if (root.isEmpty() || !m_storage.protectedPath(root + "/pair"))
        return;
    const auto pair = Packages::read(root + "/pair", true);
    if (pair.current.release.version == m_version && pair.folder == m_folder)
        m_previous = pair.previous.release.version;
}

void UpdateChannel::reset()
{
    m_network->cancel();
    if (m_stop)
        *m_stop = true;
    m_files = {};
    m_folder = folder();
    m_version = m_connection ? m_connection->version() : QCoreApplication::applicationVersion();
    m_latest = {};
    m_checked = false;
    m_message.clear();
    m_stage.clear();
    QSettings settings;
    if (settings.value(m_prefix + "installed").toString() == m_version) {
        const auto known = settings.value(m_prefix + "latest").toString();
        if (newer(known, m_version)) {
            m_latest.version = known;
            m_latest.notes = settings.value(m_prefix + "notes").toString();
        }
    }
    refreshPrevious();
    emit changed();
    if (m_timer.isActive())
        QTimer::singleShot(0, this, &UpdateChannel::schedule);
}

void UpdateChannel::setInterval(int value)
{
    if (value < 0 || value > 3 || value == m_interval)
        return;
    m_interval = value;
    QSettings settings;
    settings.setValue(m_prefix + "interval", value);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        m_message = "settings";
    emit changed();
    if (m_timer.isActive())
        schedule();
}

bool UpdateChannel::due(int interval, qint64 last, qint64 now, bool startup)
{
    if (interval == 1)
        return startup;
    return (interval == 2 || interval == 3)
        && (last <= 0 || now < last || now - last >= (interval == 2 ? 86400 : 604800));
}

void UpdateChannel::start()
{
    m_timer.start(60000);
    // The helper commits the cache only after this GUI reports a successful start.
    if (!m_connection)
        QTimer::singleShot(2000, this, [this] { refreshPrevious(); emit changed(); });
    QTimer::singleShot(0, this, &UpdateChannel::schedule);
}

void UpdateChannel::schedule()
{
    QSettings settings;
    const auto last = settings.value(m_prefix + "installed").toString() == m_version
        ? settings.value(m_prefix + "checked").toLongLong() : 0;
    if (due(m_interval, last, QDateTime::currentSecsSinceEpoch(), !m_checked))
        check();
}

void UpdateChannel::check()
{
    if (!m_stage.isEmpty() || !releaseVersion(m_version))
        return;
    m_checked = true;
    m_stage = "checking";
    m_message.clear();
    emit changed();
    m_network->start({}, package(), true);
}

void UpdateChannel::finish(const QString &message)
{
    m_files = {};
    m_job.reset();
    m_message = message;
    m_stage.clear();
    emit changed();
}

void UpdateChannel::cancel()
{
    if (m_stage.isEmpty() || m_stage == "switching")
        return;
    if (m_stage == "preparing") {
        *m_stop = true;
        return;
    }
    m_network->cancel();
    finish("cancelled");
}

void UpdateChannel::install(bool rollback)
{
    if (!m_stage.isEmpty() || m_worker.isRunning() || m_kind == "dev" || (rollback ? m_previous : latest()).isEmpty())
        return;
    m_progress = 0;
    m_message.clear();
    m_stop = std::make_shared<std::atomic_bool>(false);
    if (rollback)
        return prepare(true);
    m_stage = "downloading";
    emit changed();
    // Never use a URL from writable settings. Resolve a remembered version by tag.
    if (m_latest.url.isEmpty())
        m_network->start(latest(), package());
    else
        m_network->fetch(m_latest);
}

void UpdateChannel::receive(const Release &release, const QByteArray &bytes)
{
    if (m_stage == "checking") {
        QSettings settings;
        settings.setValue(m_prefix + "checked", QDateTime::currentSecsSinceEpoch());
        settings.setValue(m_prefix + "installed", m_version);
        if (!release.error.isEmpty()) {
            if (release.error == "noRelease" || release.error == "digest" || release.error == "release")
                m_latest = {};
            settings.setValue(m_prefix + "latest", latest());
            settings.setValue(m_prefix + "notes", notes());
            return finish(release.error);
        }
        const bool update = newer(release.version, m_version);
        const bool notify = update && release.version != latest();
        m_latest = update ? release : Release{};
        settings.setValue(m_prefix + "latest", latest());
        settings.setValue(m_prefix + "notes", notes());
        finish(update ? "available" : "current");
        if (notify)
            emit available();
        return;
    }
    if (!release.error.isEmpty())
        return finish(m_stage == "baseline" && release.error == "noRelease" ? "noBaseline" : release.error);
    if (m_stage == "downloading" && release.version == latest()) {
        m_files.current = {release, bytes};
        m_stage = "baseline";
        m_progress = 0;
        emit changed();
        m_network->start(m_version, package());
    } else if (m_stage == "baseline" && release.version == m_version) {
        m_files.previous = {release, bytes};
        prepare(false);
    } else {
        finish("release");
    }
}

void UpdateChannel::prepare(bool rollback)
{
    m_stage = "preparing";
    emit changed();
    const auto strategy = m_connection ? m_connection->strategy() : QString();
    const auto fingerprint = m_connection ? m_connection->fingerprint() : QString();
    m_worker.setFuture(QtConcurrent::run([rollback, files = std::move(m_files), kind = m_kind, app = m_folder,
        storage = m_storage, version = m_version, previous = m_previous, strategy, fingerprint,
        stop = m_stop]() mutable -> Prepared {
        const auto root = storage.directory(kind, app, true);
        if (root.isEmpty())
            return {"unsafe"};
        if (rollback) {
            if (!storage.protectedPath(root + "/pair"))
                return {"unsafe"};
            files = Packages::read(root + "/pair");
            if (files.folder != app || files.current.release.version != version
                || files.previous.release.version != previous)
                return {"hash"};
            std::swap(files.current, files.previous);
        }
        auto job = std::make_shared<QTemporaryDir>(root + "/job-XXXXXX");
        if (!job->isValid() || !storage.protectedPath(job->path()))
            return {"write"};
        Inspection target;
        FlowMigration transfer;
        if (kind.isEmpty()) {
            const auto installed = inspectFolder(app, *stop);
            if (installed.fingerprint != fingerprint)
                return {"changed"};
            const auto unpack = [&](const Package &package, const QString &dir) {
                auto result = package.release.unpack(package.bytes, dir, *stop);
                if (result.error.isEmpty()) {
                    result.officialDigest = package.release.verifiedDriver(package.bytes);
                    if (result.version != package.release.version || result.officialDigest.isEmpty()
                        || result.driverDigest != result.officialDigest)
                        return Inspection::failure("incompatible");
                }
                return result;
            };
            const auto baseline = unpack(files.previous, job->path());
            if (!baseline.error.isEmpty())
                return {baseline.error};
            target = unpack(files.current, root);
            if (!target.error.isEmpty())
                return {target.error};
            if (auto error = transfer.prepare(installed, baseline, target, strategy, *stop); !error.isEmpty())
                return {error};
            const auto cache = root + "/pair";
            const auto last = storage.protectedPath(cache) ? Packages::read(cache, true) : Packages{};
            files.track(app, target, last);
        } else {
            files.folder = app;
            if (auto error = GuiInstall::prepare(files, kind, job->path(), *stop); !error.isEmpty())
                return {error};
            const auto source = kind == "portable" ? job->path() + "/old/ZapretGUI" : app;
            if (auto error = stageRunner(root, source); !error.isEmpty())
                return {error};
        }
        if (*stop || !files.save(job->path() + "/pair"))
            return {"write"};
        return {{}, job, target, std::move(transfer)};
    }));
}
