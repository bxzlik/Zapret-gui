#pragma once

#include "updates/Release.h"
#include <QDir>
#include <QFutureWatcher>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSettings>

class Connection final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QStringList strategies READ strategies NOTIFY changed)
    Q_PROPERTY(QString strategy READ strategy NOTIFY changed)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)

public:
    explicit Connection(const QString &releaseDirectory = {});
    ~Connection() override;

    QString folder() const { return QDir::toNativeSeparators(m_folder); }
    QString version() const { return m_active.version; }
    QStringList strategies() const { return m_active.strategies; }
    QString strategy() const { return m_strategy; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QString detail() const { return m_detail; }
    int progress() const { return m_progress; }
    QString executable() const { return m_active.executable; }
    QString fingerprint() const { return m_active.fingerprint; }

    void connectService(const QString &folder, const QString &strategy);
    void rememberStrategy(const QString &name);
    void lockForOperation() { m_locked = true; }
    void releaseRun() { m_locked = false; }

    Q_INVOKABLE void check(const QUrl &url);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void choose(const QString &name);
    Q_INVOKABLE void download();
    Q_INVOKABLE void cancel();

signals:
    void changed();

private:
    void scan(const QString &path, const QString &choice = {});
    void request(const QUrl &url, bool metadata);
    void finish(Inspection result);
    void begin(const QString &stage);

    QSettings m_settings;
    QString m_releaseDirectory;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QFutureWatcher<Inspection> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancelled;
    Release m_release;
    Inspection m_active;
    QString m_folder;
    QString m_choice;
    QString m_strategy;
    QString m_stage;
    QString m_message;
    QString m_detail;
    bool m_rechecking = false;
    bool m_discovering = false;
    bool m_userSelected = false;
    bool m_locked = false;
    int m_progress = 0;
};
