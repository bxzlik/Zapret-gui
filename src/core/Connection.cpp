#include "Connection.h"
#include "platform/ListFiles.h"

#include <QNetworkReply>
#include <QtConcurrentRun>

Connection::Connection(const QString &releaseDirectory)
    : m_releaseDirectory(releaseDirectory)
{
    m_settings.beginGroup("Interface");
    m_folder = m_settings.value("folder").toUrl().toLocalFile();
    connect(&m_worker, &QFutureWatcher<Inspection>::finished, this, [this] {
        finish(m_worker.result());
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
        && m_active.version == "2.0.0" && m_active.executable == "bin/winws2.exe"
        && m_active.strategies.contains(strategy)) {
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
                || flowsealVersion(*manager) != "2.0.0")
                return Inspection::failure("unrecognizedService");
        }
        auto result = inspectFolder(path, *stop);
        if (discovery && (result.version != "2.0.0" || result.executable != "bin/winws2.exe"
                          || !result.strategies.contains(choice)))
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

void Connection::cancel()
{
    if (m_stage.isEmpty())
        return;
    *m_cancelled = true;
    if (m_reply)
        m_reply->abort();
}

void Connection::download()
{
    if (m_locked || !m_stage.isEmpty())
        return;
    m_userSelected = true;
    begin("query");
    request(QUrl("https://api.github.com/repos/Flowseal/zapret-discord-youtube/releases/latest"), true);
}

void Connection::request(const QUrl &url, bool metadata)
{
    QNetworkRequest req(url);
    req.setTransferTimeout(30000);
    req.setMaximumRedirectsAllowed(5);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::UserVerifiedRedirectPolicy);
    req.setRawHeader("User-Agent", "ZapretGUI");
    req.setRawHeader("Accept-Encoding", "identity");
    auto *reply = m_network.get(req);
    m_reply = reply;
    connect(reply, &QNetworkReply::redirected, this, [reply, metadata](const QUrl &target) {
        if (!metadata && target.scheme() == "https"
            && (target.host() == "release-assets.githubusercontent.com"
                || target.host() == "objects.githubusercontent.com"))
            reply->redirectAllowed();
        else
            reply->abort();
    });

    const auto body = std::make_shared<QByteArray>();
    const qint64 limit = metadata ? 1024 * 1024 : m_release.size;
    reply->setReadBufferSize(128 * 1024);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, body, limit, metadata] {
        body->append(reply->readAll());
        if (body->size() > limit) {
            reply->abort();
            return;
        }
        if (!metadata) {
            const int percent = int(100 * body->size() / limit);
            if (percent != m_progress) {
                m_progress = percent;
                emit changed();
            }
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, body, metadata, limit] {
        reply->deleteLater();
        m_reply.clear();
        if (body->size() > limit) {
            finish(Inspection::failure("limit"));
        } else if (reply->error() != QNetworkReply::NoError
                   || reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) {
            finish(Inspection::failure("network"));
        } else if (metadata) {
            m_release = Release::parse(*body);
            if (!m_release.error.isEmpty()) {
                finish(Inspection::failure(m_release.error));
                return;
            }
            m_stage = "download";
            request(m_release.url, false);
            emit changed();
        } else {
            m_stage = "unpack";
            m_worker.setFuture(QtConcurrent::run([body, release = m_release, stop = m_cancelled, base = m_releaseDirectory] {
                return release.unpack(*body, base, *stop);
            }));
            emit changed();
        }
    });
}
