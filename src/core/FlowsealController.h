#pragma once

#include "zapret/Flowseal.h"

#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QTimer>

class FlowsealController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap values READ values NOTIFY changed)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY changed)

public:
    explicit FlowsealController(const QString &hostsPath);

    QVariantMap values() const { return m_settings.error.isEmpty() ? m_settings.values : QVariantMap{}; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QString latest() const { return m_latest; }
    QVariantMap preview() const;

    Q_INVOKABLE void open(const QString &folder, const QString &version);
    Q_INVOKABLE void close();
    Q_INVOKABLE void reload();
    Q_INVOKABLE bool validPorts(const QString &value) const { return Flowseal::validPorts(value); }
    Q_INVOKABLE void change(const QString &key, int index, const QString &tcp = {}, const QString &udp = {});
    Q_INVOKABLE void request(const QString &kind);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void confirm();

signals:
    void changed();
    void saved();

private:
    struct Result {
        Flowseal::Settings settings;
        Flowseal::Preview preview;
        QString message;
        bool restart = false;
    };
    void run(const QString &stage, std::function<Result()> job);
    void finish(Result result);
    void prepare(const QString &kind, const QByteArray &body);
    void watch();
    bool ready() const;

    const QString m_hostsPath;
    QString m_folder;
    QString m_stage;
    QString m_message;
    QString m_latest;
    Flowseal::Settings m_settings;
    Flowseal::Preview m_preview;
    QFileSystemWatcher m_files;
    QTimer m_debounce;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    quint64 m_generation = 0;
    bool m_pending = false;
};
