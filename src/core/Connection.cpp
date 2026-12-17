#include "Connection.h"
#include "platform/ListFiles.h"

#include <QtConcurrentRun>

Connection::Connection(const QString &releaseDirectory, DriverCache *cache)
    : m_releaseDirectory(releaseDirectory), m_trust(cache)
{
    connect(&m_trust, &DriverTrust::changed, this, &Connection::driverChanged);
    m_settings.beginGroup("Interface");
    m_folder = m_settings.value("folder").toUrl().toLocalFile();
    connect(&m_worker, &QFutureWatcher<Inspection>::finished, this, [this] {
        finish(m_worker.result());
    });
    connect(&m_download, &ReleaseDownload::progress, this, [this](int progress) {
        if (m_stage != "download" || m_progress != progress) {
            m_stage = "download";
            m_progress = progress;
            emit changed();
        }
    });
    connect(&m_download, &ReleaseDownload::finished, this, [this](const Release &release, const QByteArray &zip) {
        if (!release.error.isEmpty())
            return finish(Inspection::failure(release.error));
        m_stage = "unpack";
        m_worker.setFuture(QtConcurrent::run([zip, release, stop = m_cancelled, base = m_releaseDirectory] {
            auto result = release.unpack(zip, base, *stop);
            if (result.error.isEmpty()) {
                result.officialDigest = release.verifiedDriver(zip);
                if (result.version != release.version || result.officialDigest.isEmpty()
                    || result.officialDigest != result.driverDigest)
                    return Inspection::failure("release");
            }
            return result;
        }));
        emit changed();
    });
    if (!m_folder.isEmpty())
        refresh();
}

Connection::~Connection()
{
    if (m_cancelled)
        *m_cancelled = true;
}

void Connection::begin(const QString &stage)
{
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    m_message.clear();
    m_detail.clear();
    m_stage = stage;
    m_progress = 0;
    emit changed();
}

void Connection::check(const QUrl &url)
{
    if (!m_locked && m_stage.isEmpty()) {
        m_userSelected = true;
        scan(url.toLocalFile());
    }
}

void Connection::refresh()
{
    if (!m_locked && m_stage.isEmpty() && !m_folder.isEmpty())
        scan(m_folder);
}

void Connection::choose(const QString &name)
{
    if (!m_locked && m_stage.isEmpty() && m_active.strategies.contains(name)) {
        m_userSelected = true;
        scan(m_folder, name);
    }
}

void Connection::connectService(const QString &folder, const QString &strategy)
{
    if (m_locked || m_userSelected || !m_stage.isEmpty())
        return;
    if (QDir::cleanPath(folder).compare(m_folder, Qt::CaseInsensitive) == 0
        && supports(strategy)) {
        if (m_message != "changed" && m_strategy != strategy)
            rememberStrategy(strategy);
        return;
    }
    m_discovering = true;
    scan(folder, strategy);
}

void Connection::rememberStrategy(const QString &name)
{
    if (!m_active.strategies.contains(name))
        return;
    m_strategy = name;
    m_settings.setValue("strategy", name);
    m_settings.sync();
    m_message = m_settings.status() == QSettings::NoError ? "" : "settings";
    m_detail.clear();
    emit changed();
}

void Connection::scan(const QString &path, const QString &choice)
{
    m_rechecking = QDir::cleanPath(path).compare(m_folder, Qt::CaseInsensitive) == 0;
    m_choice = choice;
    begin("checking");
    m_worker.setFuture(QtConcurrent::run([path, choice, discovery = m_discovering, stop = m_cancelled] {
        if (discovery) {
            // Validate local ancestors before scanning a path obtained from SCM.
            ListFiles::Snapshot manager;
            if (!ListFiles::read(path + "/service.bat", manager).isEmpty() || !manager
                || !compatibleManager(*manager))
                return Inspection::failure("unrecognizedService");
        }
        auto result = inspectFolder(path, *stop);
        if (discovery && !result.compatibleStrategies.contains(choice))
            return Inspection::failure("unrecognizedService");
        return result;
    }));
}

void Connection::finish(Inspection result)
{
    m_stage.clear();
    if (*m_cancelled) {
        if (result.staging)
            result.staging->remove();
        m_message = "cancelled";
    } else if (!result.error.isEmpty()) {
        m_message = result.error;
        m_detail = result.detail;
        if (m_rechecking && !m_discovering) {
            m_active = {};
            m_trust.select(m_active, false);
            m_strategy.clear();
        }
    } else {
        const auto expected = m_settings.value("fingerprint").toString();
        const bool same = m_discovering || (m_rechecking && result.fingerprint == expected);
        const auto candidate = m_choice.isEmpty() ? m_settings.value("strategy").toString() : m_choice;
        m_strategy = same && result.strategies.contains(candidate) ? candidate : QString();
        if (m_rechecking && !candidate.isEmpty() && m_strategy.isEmpty())
            m_message = "changed";
        if (result.staging) {
            result.staging->setAutoRemove(false);
            result.staging.reset();
        }
        m_active = std::move(result);
        m_folder = m_active.folder;
        m_trust.select(m_active, m_choice.isEmpty());
        m_settings.setValue("folder", QUrl::fromLocalFile(m_folder));
        m_settings.setValue("strategy", m_strategy);
        m_settings.setValue("fingerprint", m_active.fingerprint);
        m_settings.sync();
        if (m_settings.status() != QSettings::NoError)
            m_message = "settings";
    }
    m_rechecking = false;
    m_discovering = false;
    m_choice.clear();
    emit changed();
}

void Connection::adopt(Inspection release)
{
    m_userSelected = true;
    m_discovering = true;
    m_choice = m_strategy;
    m_message.clear();
    m_detail.clear();
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    finish(std::move(release));
}

void Connection::cancel()
{
    if (m_stage.isEmpty())
        return;
    *m_cancelled = true;
    if (m_stage == "query" || m_stage == "download") {
        m_download.cancel();
        finish(Inspection::failure("cancelled"));
    }
}

void Connection::download()
{
    if (m_locked || !m_stage.isEmpty())
        return;
    m_userSelected = true;
    begin("query");
    m_download.start();
}
