#pragma once

#include "Connection.h"
#include "ServiceController.h"
#include "zapret/StrategyTests.h"

class DiagnosticsController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantMap system READ system NOTIFY systemChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY systemChanged)
    Q_PROPERTY(QString stage READ stage NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QStringList hosts READ hosts NOTIFY changed)
    Q_PROPERTY(QStringList strategies READ strategies NOTIFY changed)
    Q_PROPERTY(bool dpi READ dpi NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(QVariantList scores READ scores NOTIFY changed)
    Q_PROPERTY(QVariantList events READ events NOTIFY eventsChanged)

public:
    DiagnosticsController(Connection &connection, ProcessController &process, ServiceController &service,
                          Run::Backend &engine, const Diagnostics::Backend &tools);
    ~DiagnosticsController() override;
    QVariantMap system() const { return m_system; }
    bool scanning() const { return m_scanning; }
    QString stage() const { return m_stage; }
    QString message() const { return m_message; }
    QStringList hosts() const;
    QStringList strategies() const { return m_plan.strategies; }
    bool dpi() const { return m_plan.dpi; }
    int total() const { return int(m_plan.checks.size()); }
    QVariantList scores() const { return m_scores; }
    QVariantList events() const { return m_events; }
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void invalidateResults();
    Q_INVOKABLE void prepare(bool all, bool dpi);
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void clearEvents();

signals:
    void changed();
    void systemChanged();
    void eventsChanged();

private:
    void log(const QString &code, int number = 0);
    void update(const Diagnostics::Score &score);
    void finish(const QString &code);
    bool available() const;
    Connection &m_connection;
    ProcessController &m_process;
    ServiceController &m_service;
    Run::Backend &m_engine;
    const Diagnostics::Backend &m_tools;
    struct Scan { QVariantMap system; QByteArray inputs; };
    struct RunResult { QString code; QByteArray inputs; };
    QFutureWatcher<Scan> m_scan;
    QFutureWatcher<Diagnostics::Plan> m_prepare;
    QFutureWatcher<RunResult> m_run;
    QByteArray m_inputs;
    std::atomic_bool m_cancel{false};
    Diagnostics::Plan m_plan;
    QString m_stage, m_message;
    QVariantMap m_system;
    QVariantList m_scores, m_events;
    bool m_scanning = false;
    bool m_compareScan = false;
    QString m_scanFolder, m_scanFingerprint;
};
