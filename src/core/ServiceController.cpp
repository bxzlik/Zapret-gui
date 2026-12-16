#include "ServiceController.h"

#include "Connection.h"
#include "zapret/ServiceCommand.h"
#include <QtConcurrentRun>

bool Service::Snapshot::belongsTo(const QString &folder) const
{
    const Run::Target target{folder, strategy, "bin/winws2.exe"};
    return target.valid() && command.startsWith(Flowseal::servicePrefix(folder) + " ", Qt::CaseInsensitive);
}

ServiceController::ServiceController(Connection &connection, ProcessController &process, Service::Backend &backend)
    : m_connection(connection), m_process(process), m_backend(backend)
{
    connect(&m_connection, &Connection::changed, this, [this] {
        ++m_revision;
        m_message.clear();
        emit changed();
    });
    connect(&process, &ProcessController::changed, this, &ServiceController::changed);
    connect(&m_worker, &QFutureWatcher<Result>::finished, this, [this] {
        const auto result = m_worker.result();
        m_pending = false;
        if (m_snapshot != result.snapshot) {
            ++m_revision;
            m_snapshot = result.snapshot;
            m_message.clear();
        }
        if (m_busy) {
            m_busy = false;
            m_message = result.message;
            m_process.setServiceBusy(false);
            m_process.checkStatus();
        }
        emit changed();
    });
    connect(&m_timer, &QTimer::timeout, this, &ServiceController::refresh);
    m_timer.start(2000);
    refresh();
}

ServiceController::~ServiceController()
{
    m_worker.waitForFinished();
}

void ServiceController::refresh()
{
    if (m_pending)
        return;
    m_pending = true;
    m_worker.setFuture(QtConcurrent::run([this] { return Result{m_backend.inspect(), {}}; }));
}

QString ServiceController::state() const
{
    if ((m_snapshot.state == "running" || m_snapshot.state == "stopped")
        && !m_snapshot.belongsTo(m_connection.folder()))
        return m_snapshot.state == "running" ? "otherRunning" : "otherStopped";
    return m_snapshot.state;
}

QStringList ServiceController::actions() const
{
    if (m_busy || m_process.locked() || !m_connection.stage().isEmpty())
        return {};
    const auto current = state();
    if (current == "running")
        return {"stop"};
    if (current != "missing" && current != "stopped")
        return {};
    QStringList result;
    if (current == "stopped")
        result << "remove";
    if (current == "stopped" && (automatic() || m_connection.version() == "2.0.0"))
        result.prepend(automatic() ? "manual" : "auto");
    if (m_process.status() == "External" || m_process.status() == "Service"
        || m_process.status() == "Unavailable" || m_process.status() == "Detecting"
        || m_connection.version() != "2.0.0" || m_connection.executable() != "bin/winws2.exe"
        || m_connection.strategy().isEmpty())
        return result;
    result.prepend(current == "missing" ? "install" : "reinstall");
    if (current == "stopped" && strategy() == m_connection.strategy())
        result.prepend("start");
    return result;
}

void ServiceController::execute(const QString &action, int revision)
{
    if (revision != m_revision || !actions().contains(action))
        return;
    // Take the operation lock now, even when a status poll is still in flight.
    auto previous = m_worker.future();
    Service::Request request{action, m_snapshot,
        {m_connection.folder(), m_connection.strategy(), m_connection.executable()}, m_connection.fingerprint()};
    m_pending = m_busy = true;
    ++m_revision;
    m_message.clear();
    m_process.setServiceBusy(true);
    emit changed();
    m_worker.setFuture(QtConcurrent::run([this, request, previous]() mutable {
        previous.waitForFinished();
        QString error;
        if (request.action == "install" || request.action == "reinstall" || request.action == "start") {
            error = Flowseal::serviceCommand(request.target, request.fingerprint, request.command);
            if (error.isEmpty() && request.action == "start" && request.command != request.expected.command)
                error = "outdated";
        }
        if (error.isEmpty())
            error = m_backend.apply(request);
        return Result{m_backend.inspect(), error.isEmpty() ? "done" : error};
    }));
}
