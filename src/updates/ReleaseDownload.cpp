#include "ReleaseDownload.h"
#include <QNetworkReply>

namespace {
const QString api = "https://api.github.com/repos/Flowseal/zapret-discord-youtube/releases/";
}

void ReleaseDownload::start(const QString &version)
{
    cancel();
    m_version = version;
    m_retryWithPrefix = !version.isEmpty();
    if (!version.isEmpty() && !releaseVersion(version))
        return fail("release");
    request(QUrl(api + (version.isEmpty() ? QString("latest") : "tags/" + version)), true);
}

void ReleaseDownload::cancel()
{
    auto reply = m_reply;
    m_reply.clear();
    if (reply)
        reply->abort();
}

void ReleaseDownload::fail(const QString &error)
{
    Release result;
    result.error = error;
    emit finished(result, {});
}

void ReleaseDownload::request(const QUrl &url, bool metadata)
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
            emit progress(percent);
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, body, metadata, limit] {
        reply->deleteLater();
        if (m_reply != reply)
            return;
        m_reply.clear();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (body->size() > limit) {
            fail("limit");
        } else if (metadata && status == 404 && m_retryWithPrefix) {
            m_retryWithPrefix = false;
            request(QUrl(api + "tags/v" + m_version), true);
        } else if (reply->error() != QNetworkReply::NoError || status != 200) {
            fail("network");
        } else if (metadata) {
            m_release = Release::parse(*body);
            if (!m_release.error.isEmpty())
                return fail(m_release.error);
            if (!m_version.isEmpty() && m_release.version != m_version)
                return fail("release");
            request(m_release.url, false);
            emit progress(0);
        } else {
            emit finished(m_release, *body);
        }
    });
}
