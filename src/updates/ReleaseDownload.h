#pragma once

#include "Release.h"
#include <QNetworkAccessManager>
#include <QPointer>

class ReleaseDownload final : public QObject
{
    Q_OBJECT
public:
    void start(const QString &version = {});
    void cancel();

signals:
    void progress(int percent);
    void finished(const Release &release, const QByteArray &zip);

private:
    void request(const QUrl &url, bool metadata);
    void fail(const QString &error);
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    Release m_release;
    QString m_version;
    bool m_retryWithPrefix = false;
};
