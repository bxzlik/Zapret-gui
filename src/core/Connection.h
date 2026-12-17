#pragma once

#include "updates/DriverTrust.h"
#include <QDir>
#include <QFutureWatcher>
#include <QSettings>

class Connection final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(bool compatible READ compatible NOTIFY changed)
    Q_PROPERTY(bool strategyCompatible READ strategyCompatible NOTIFY changed)
    Q_PROPERTY(QString version READ version NOTIFY changed)
    Q_PROPERTY(QStringList strategies READ strategies NOTIFY changed)
    Q_PROPERTY(QString strategy READ strategy NOTIFY changed)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(QString driverStatus READ driverStatus NOTIFY driverChanged)
    Q_PROPERTY(bool launchBlocked READ launchBlocked NOTIFY driverChanged)
    Q_PROPERTY(int progress READ progress NOTIFY changed)

public:
    explicit Connection(const QString &releaseDirectory = {}, DriverCache *cache = nullptr);
    ~Connection() override;

    QString folder() const { return QDir::toNativeSeparators(m_folder); }
    bool compatible() const { return m_active.compatible(); }
    bool strategyCompatible() const { return supports(m_strategy); }
    QStringList compatibleStrategies() const { return m_active.compatibleStrategies; }
    bool supports(const QString &name) const { return m_active.compatibleStrategies.contains(name); }
    QString version() const { return m_active.version; }
    QStringList strategies() const { return m_active.strategies; }
    QString strategy() const { return m_strategy; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QString detail() const { return m_detail; }
    QString driverStatus() const { return m_trust.status(); }
    bool launchBlocked() const { return driverStatus() == "driverMismatch" || driverStatus() == "driverChecking"; }
    QByteArray trustedDriver() const { return m_trust.digest(); }
    int progress() const { return m_progress; }
    QString executable() const { return m_active.executable; }
    QString fingerprint() const { return m_active.fingerprint; }

    void adopt(Inspection release);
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
    void driverChanged();

private:
    void scan(const QString &path, const QString &choice = {});
    void finish(Inspection result);
    void begin(const QString &stage);

    QSettings m_settings;
    QString m_releaseDirectory;
    ReleaseDownload m_download;
    DriverTrust m_trust;
    QFutureWatcher<Inspection> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancelled;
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
