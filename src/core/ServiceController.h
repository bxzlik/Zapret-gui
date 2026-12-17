#pragma once

#include "ProcessController.h"
#include "zapret/Inspection.h"
#include <optional>

namespace Service {
inline const QString guiLabel = "Zapret GUI - ";

struct Snapshot {
    QString state = "checking";
    QString command;
    QString strategy;
    bool automatic = false;
    bool flowseal = false;

    // service.bat stores the BAT stem separately from the service command.
    static Snapshot fromConfig(const QString &state, const QString &command, bool automatic,
                               const QString &display, const QString &marker, bool ownProcess,
                               const QString &account);
    QString flowsealFolder() const;

    bool operator==(const Snapshot &) const = default;
    bool belongsTo(const QString &folder) const;
};

enum class FolderAccess { Protected, Writable, Invalid };

struct Request {
    QString action;
    Snapshot expected;
    Run::Target target;
    QString fingerprint;
    QString command;
    bool automatic = true;
    bool writableConfirmed = false;
    QByteArray trustedDriver;
    bool driverMismatch = false;
    QString recovery;
    QString sourceFolder;
    QString sourceFingerprint;
    std::function<bool()> unchanged;
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual Snapshot inspect() const = 0;
    // All steps recheck the expected SCM snapshot. A failed start must not leave
    // a newly created automatic service behind.
    virtual QString perform(Request &request);
private:
    QString migrate(Request &request);

protected:
    virtual FolderAccess folderAccess(const QString &folder) const = 0;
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
    Q_PROPERTY(QString recovery READ recovery NOTIFY changed)
    Q_PROPERTY(bool restartPending READ restartPending NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool fromBatch READ fromBatch NOTIFY changed)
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
    QString recovery() const { return m_recovery; }
    bool restartPending() const;
    Q_INVOKABLE void configurationSaved();
    bool busy() const { return !m_action.isEmpty(); }
    QString status() const;
    bool running() const { return state() == "running"; }
    bool installed() const { return running() || state() == "stopped"; }
    bool fromBatch() const { return m_snapshot.flowseal && installed(); }
    bool canToggle() const;
    bool canRestart() const;
    bool canConfigure() const;
    bool switchRelease(Inspection target, std::function<bool()> unchanged = {});
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void remove();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void choose(const QString &strategy);
    Q_INVOKABLE void setAutomatic(bool value);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void resolveWarning(bool proceed);

signals:
    void changed();
    void switched(QString error);
    void warningRequested(QString action, QString folder, QString strategy, bool automatic);

private:
    void discover();
    bool idle() const;
    bool supported() const;
    void execute(const QString &action, const QString &choice = {});
    void rememberMode(bool value);
    void rememberPending(const QString &folder);
    void submit(const Service::Request &request);
    void finishOperation();
    struct Result {
        Service::Snapshot snapshot;
        QString message;
        std::optional<Service::Request> warning;
        QString recovery;
    };
    Connection &m_connection;
    ProcessController &m_process;
    Service::Backend &m_backend;
    Inspection m_target;
    Service::Snapshot m_snapshot;
    QTimer m_timer;
    QFutureWatcher<Result> m_worker;
    QString m_message;
    QString m_recovery;
    QString m_pendingFolder;
    QString m_action;
    std::optional<Service::Request> m_warning;
    bool m_automatic = true;
    bool m_pending = false;
    bool m_discover = true;
};
