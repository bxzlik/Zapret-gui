#pragma once

#include "Release.h"
#include <QNetworkAccessManager>
#include <QPointer>

class ReleaseDownload : public QObject
{
    Q_OBJECT
public:
    virtual void start(const QString &version = {}, const QString &kind = {}, bool checkOnly = false);
    virtual void fetch(const Release &release);
    virtual void cancel();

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
    QString m_kind;
    bool m_checkOnly = false;
    bool m_prefixed = false;
    bool m_retryWithPrefix = false;
};
