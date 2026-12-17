#pragma once

#include "core/Connection.h"
#include "core/ServiceController.h"
#include "Packages.h"
#include "FlowMigration.h"
#include <QTimer>

class UpdateChannel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind CONSTANT)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(QString previous READ previous NOTIFY changed)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
public:
    struct Storage {
        std::function<QString(const QString &, const QString &, bool)> directory;
        std::function<bool(const QString &)> protectedPath;
    };
    UpdateChannel(const QString &programFiles, Connection *connection = nullptr, ServiceController *service = nullptr);
    UpdateChannel(Storage storage, std::unique_ptr<ReleaseDownload> network, Connection *connection,
                  ServiceController *service);
    ~UpdateChannel() override;
    QString kind() const { return m_kind; }
    QString version() const { return m_version; }
    QString latest() const { return m_latest.version; }
    QString notes() const { return m_latest.notes; }
    QString previous() const { return m_previous; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    int interval() const { return m_interval; }
    int progress() const { return m_progress; }
    void setInterval(int value);
    void start();
    Q_INVOKABLE void check();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void install(bool rollback);
    static bool due(int interval, qint64 last, qint64 now, bool startup);
signals:
    void changed();
    void available();
    void exiting();
private:
    struct Prepared {
        QString error;
        std::shared_ptr<QTemporaryDir> job;
        Inspection target;
        FlowMigration migration;
    };
    void reset();
    void schedule();
    void finish(const QString &message);
    void receive(const Release &release, const QByteArray &bytes);
    void prepare(bool rollback);
    void refreshPrevious();
    QString package() const { return m_kind == "dev" ? "portable" : m_kind; }
    QString folder() const;

    const Storage m_storage;
    Connection *m_connection;
    ServiceController *m_service;
    QString m_kind, m_prefix, m_folder, m_version, m_previous, m_message, m_stage;
    int m_interval = 2, m_progress = 0;
    bool m_checked = false;
    Release m_latest;
    std::unique_ptr<ReleaseDownload> m_network;
    QTimer m_timer;
    Packages m_files;
    QFutureWatcher<Prepared> m_worker;
    QFutureWatcher<bool> m_helper;
    std::shared_ptr<QTemporaryDir> m_job;
    std::shared_ptr<std::atomic_bool> m_stop;
};
