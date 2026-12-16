#include "DiagnosticsController.h"

#include <QRegularExpression>
#include <QTime>
#include <QtConcurrentRun>

using namespace Diagnostics;

namespace {
QVariantMap report(const System &system, const QString &folder, const QString &fingerprint)
{
    QVariantMap result{{"bfe", system.bfe}, {"driver", system.driver}, {"proxy", system.proxy},
                       {"servicesKnown", system.servicesKnown}, {"conflicts", system.conflicts},
                       {"curl", system.curl ? "found" : "missingFile"},
                       {"ping", system.ping ? "found" : "missingFile"}};
    if (folder.isEmpty())
        return result;

    const auto release = inspectFolder(folder, false);
    result["files"] = !release.error.isEmpty() ? "badFiles"
                      : release.fingerprint != fingerprint ? "changed" : "ok";
    if (release.error == "missing")
        result["missing"] = release.detail; // Fixed component names from Inspection only.
    const auto cloud = qEnvironmentVariable("OneDrive");
    result["path"] = !cloud.isEmpty() && (folder + "\\").startsWith(cloud + "\\", Qt::CaseInsensitive)
                   ? "cloud" : folder.contains(QRegularExpression(R"([^\x20-\x7e]|[!%&^()])")) ? "pathHint" : "ok";
    return result;
}
} // namespace

DiagnosticsController::DiagnosticsController(Connection &connection, ProcessController &process,
                                             ServiceController &service, Run::Backend &engine, const Backend &tools)
    : m_connection(connection), m_process(process), m_service(service), m_engine(engine), m_tools(tools)
{
    connect(&m_scan, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        m_scanning = false;
        if (m_scanFolder != m_connection.folder() || m_scanFingerprint != m_connection.fingerprint()) {
            m_system.clear();
            refresh();
            return;
        }
        m_system = m_scan.result();
        log("scanned");
        emit systemChanged();
    });
    connect(&m_prepare, &QFutureWatcher<Plan>::finished, this, [this] {
        m_plan = m_prepare.result();
        if (m_cancel || !m_plan.error.isEmpty()) {
            finish(m_cancel ? "cancelled" : m_plan.error);
            return;
        }
        m_stage = "confirm";
        emit changed();
    });
    connect(&m_run, &QFutureWatcher<QString>::finished, this, [this] {
        finish(m_run.result());
    });
}

DiagnosticsController::~DiagnosticsController()
{
    m_cancel = true;
    m_run.waitForFinished();
    m_prepare.waitForFinished();
    m_scan.waitForFinished();
    if (m_stage == "running" || m_stage == "stopping")
        m_process.endTests();
}

void DiagnosticsController::refresh()
{
    if (m_scanning || !m_stage.isEmpty())
        return;
    m_scanning = true;
    m_process.checkStatus();
    m_service.refresh();
    m_scanFolder = m_connection.folder();
    m_scanFingerprint = m_connection.fingerprint();
    m_scan.setFuture(QtConcurrent::run([this, folder = m_scanFolder, fingerprint = m_scanFingerprint] {
        return report(m_tools.inspect(), folder, fingerprint);
    }));
    emit systemChanged();
}

bool DiagnosticsController::available() const
{
    return m_service.state() == "missing" && !m_service.busy() && m_connection.version() == "2.0.0"
        && m_connection.executable() == "bin/winws2.exe" && m_process.canToggle() && !m_process.running();
}

void DiagnosticsController::prepare(bool all, bool dpi)
{
    if (!m_stage.isEmpty() || !available())
        return;
    m_cancel = false;
    m_message.clear();
    m_scores.clear();
    m_stage = "preparing";
    m_plan = {m_connection.folder(), m_connection.fingerprint(),
              all ? m_connection.strategies() : QStringList{m_connection.strategy()}, dpi};
    m_prepare.setFuture(QtConcurrent::run([this, plan = m_plan] {
        return Diagnostics::prepare(plan, m_tools, m_cancel);
    }));
    log(dpi ? "dpiTest" : "standardTest");
    emit changed();
}

QStringList DiagnosticsController::hosts() const
{
    QStringList names;
    for (const auto &check : m_plan.checks) {
        if (!names.contains(check.host))
            names << check.host;
    }
    return names;
}

void DiagnosticsController::confirm()
{
    if (m_stage != "confirm")
        return;
    if (!available() || m_connection.folder() != m_plan.folder
        || m_connection.fingerprint() != m_plan.fingerprint || !m_process.beginTests()) {
        finish("conflict");
        return;
    }
    m_stage = "running";
    m_run.setFuture(QtConcurrent::run([this] {
        return Diagnostics::run(m_plan, m_engine, m_tools, m_cancel, [this](Score score) {
            QMetaObject::invokeMethod(this, [this, score] { update(score); }, Qt::QueuedConnection);
        });
    }));
    emit changed();
}

void DiagnosticsController::update(const Score &score)
{
    const auto row = score.row(m_plan.strategies.at(score.index));
    if (score.index == m_scores.size())
        m_scores.append(row);
    else
        m_scores[score.index] = row;
    if (score.status != "measuring")
        log(score.status, score.index + 1);
    emit changed();
}

void DiagnosticsController::finish(const QString &code)
{
    if (m_stage == "running" || m_stage == "stopping")
        m_process.endTests();
    m_message = code;
    m_stage.clear();
    log(code);
    emit changed();
}

void DiagnosticsController::cancel()
{
    if (m_stage == "confirm") {
        finish("cancelled");
    } else if (m_stage == "preparing" || m_stage == "running") {
        m_cancel = true;
        if (m_stage == "running")
            m_stage = "stopping";
        emit changed();
    }
}

void DiagnosticsController::log(const QString &code, int number)
{
    // Never log a path, command, target, tool output, strategy name or user list.
    m_events.prepend(QVariantMap{{"time", QTime::currentTime().toString("HH:mm:ss")},
                                 {"code", code}, {"number", number}});
    if (m_events.size() > 200)
        m_events.removeLast();
    emit eventsChanged();
}

void DiagnosticsController::clearEvents()
{
    m_events.clear();
    emit eventsChanged();
}
