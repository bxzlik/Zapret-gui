#pragma once

#include "ProcessController.h"

namespace Service {
struct Snapshot {
    QString state = "checking";
    QString command;
    QString strategy;
    bool automatic = false;

    bool operator==(const Snapshot &) const = default;
    bool belongsTo(const QString &folder) const;
};

struct Request {
    QString action;
    Snapshot expected;
    Run::Target target;
    QString fingerprint;
    QString command;
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual Snapshot inspect() const = 0;
    virtual QString apply(const Request &request) = 0;
};
} // namespace Service

class ServiceController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString strategy READ strategy NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QStringList actions READ actions NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    ServiceController(Connection &connection, ProcessController &process, Service::Backend &backend);
    ~ServiceController() override;
    QString state() const;
    QString strategy() const { return m_snapshot.strategy; }
    bool automatic() const { return m_snapshot.automatic; }
    QString message() const { return m_message; }
    bool busy() const { return m_busy; }
    int revision() const { return m_revision; }
    QStringList actions() const;
    Q_INVOKABLE void execute(const QString &action, int revision);
    Q_INVOKABLE void refresh();

signals:
    void changed();

private:
    struct Result { Service::Snapshot snapshot; QString message; };
    Connection &m_connection;
    ProcessController &m_process;
    Service::Backend &m_backend;
    Service::Snapshot m_snapshot;
    QTimer m_timer;
    QFutureWatcher<Result> m_worker;
    QString m_message;
    int m_revision = 0;
    bool m_pending = false;
    bool m_busy = false;
};
