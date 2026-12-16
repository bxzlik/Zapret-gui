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
    bool automatic = true;
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual Snapshot inspect() const = 0;
    // All steps recheck the expected SCM snapshot. A failed start must not leave
    // a newly created automatic service behind.
    virtual QString perform(const Request &request);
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
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool canToggle READ canToggle NOTIFY changed)
    Q_PROPERTY(bool canRestart READ canRestart NOTIFY changed)
    Q_PROPERTY(bool canConfigure READ canConfigure NOTIFY changed)

public:
    ServiceController(Connection &connection, ProcessController &process, Service::Backend &backend);
    ~ServiceController() override;
    QString state() const;
    QString strategy() const { return m_snapshot.strategy; }
    bool automatic() const { return installed() ? m_snapshot.automatic : m_automatic; }
    QString message() const { return m_message; }
    bool busy() const { return !m_action.isEmpty(); }
    QString status() const;
    bool running() const { return state() == "running"; }
    bool installed() const { return running() || state() == "stopped"; }
    bool canToggle() const;
    bool canRestart() const;
    bool canConfigure() const;
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void remove();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void choose(const QString &strategy);
    Q_INVOKABLE void setAutomatic(bool value);
    Q_INVOKABLE void refresh();

signals:
    void changed();
    void restarted();

private:
    bool idle() const;
    bool supported() const;
    void execute(const QString &action, const QString &choice = {});
    void rememberMode(bool value);
    struct Result { Service::Snapshot snapshot; QString message; };
    Connection &m_connection;
    ProcessController &m_process;
    Service::Backend &m_backend;
    Service::Snapshot m_snapshot;
    QTimer m_timer;
    QFutureWatcher<Result> m_worker;
    QString m_message;
    QString m_action;
    bool m_automatic = true;
    bool m_pending = false;
};
