#include "ServiceController.h"

#include "Connection.h"
#include "zapret/ServiceCommand.h"
#include <QtConcurrentRun>

bool Service::Snapshot::belongsTo(const QString &folder) const
{
    const Run::Target target{folder, strategy, "bin/winws2.exe"};
    return target.valid() && command.startsWith(Flowseal::servicePrefix(folder) + " ", Qt::CaseInsensitive);
}

QString Service::Backend::perform(const Request &input)
{
    auto request = input;
    const auto action = request.action;
    const auto original = request.expected;
    const bool creating = original.state == "missing";
    const bool removing = action == "remove";
    if (!creating && (!original.belongsTo(request.target.folder)
                      || (original.state != "running" && original.state != "stopped")))
        return "conflict";
    if (action == "auto" || action == "manual")
        return creating ? QString("conflict") : apply(request);
    if ((removing && creating) || (action == "enable" && original.state == "running")
        || (action == "restart" && original.state != "running")
        || (!removing && action != "enable" && action != "restart"))
        return "conflict";
    if (!removing) {
        const auto error = Flowseal::serviceCommand(request.target, request.fingerprint, request.command);
        if (!error.isEmpty())
            return error;
    }
    const auto step = [&](const QString &name) {
        request.action = name;
        return apply(request);
    };
    if (original.state == "running") {
        if (const auto error = step("stop"); !error.isEmpty())
            return error;
        request.expected.state = "stopped";
    }
    if (removing)
        return step("remove");

    if (creating || original.command != request.command || original.strategy != request.target.strategy) {
        if (const auto error = step(creating ? "install" : "reinstall"); !error.isEmpty())
            return error;
        request.expected = {"stopped", request.command, request.target.strategy, request.automatic};
    }
    const auto error = step("start");
    if (!error.isEmpty() && creating && inspect() == request.expected) {
        if (!step("rollback").isEmpty())
            return "cleanup";
    }
    return error;
}

ServiceController::ServiceController(Connection &connection, ProcessController &process, Service::Backend &backend)
    : m_connection(connection), m_process(process), m_backend(backend)
{
    m_automatic = QSettings().value("Interface/serviceAutomatic", true).toBool();
    connect(&connection, &Connection::changed, this, [this] {
        m_message.clear();
        emit changed();
    });
    connect(&process, &ProcessController::changed, this, &ServiceController::changed);
    connect(&m_worker, &QFutureWatcher<Result>::finished, this, [this] {
        const auto result = m_worker.result();
        m_pending = false;
        if (m_snapshot != result.snapshot) {
            m_snapshot = result.snapshot;
            if (m_snapshot.state != "missing" || m_message != "driverKept")
                m_message.clear();
        }
        if (busy()) {
            const auto action = m_action;
            if (installed() && (action == "enable" || action == "restart")
                && result.message.isEmpty())
                m_connection.rememberStrategy(strategy());
            m_message = result.message;
            if (installed() && m_automatic != m_snapshot.automatic)
                rememberMode(m_snapshot.automatic);
            m_action.clear();
            m_connection.releaseRun();
            m_process.setServiceBusy(false);
            m_process.checkStatus();
            if (action == "restart" && running() && result.message.isEmpty())
                emit restarted();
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
    if (busy()) {
        m_connection.releaseRun();
        m_process.setServiceBusy(false);
    }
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

QString ServiceController::status() const
{
    if (m_action == "remove")
        return "Stopping";
    if (m_action == "enable")
        return "Starting";
    if (m_action == "restart")
        return "Restarting";
    const auto current = state();
    if (current == "running")
        return "Running";
    if (current == "otherRunning" || current == "otherStopped" || current == "stopped")
        return current;
    if (current == "missing")
        return m_process.status() == "Service" ? "Detecting" : m_process.status();
    if (current == "checking" || current == "pending" || current == "deleting")
        return "Detecting";
    return "Unavailable";
}

bool ServiceController::idle() const
{
    return !busy() && !m_process.locked() && m_connection.stage().isEmpty();
}

bool ServiceController::supported() const
{
    return m_connection.version() == "2.0.0" && m_connection.executable() == "bin/winws2.exe";
}

bool ServiceController::canToggle() const
{
    return idle() && (running() || ((state() == "missing" || state() == "stopped")
        && supported() && m_process.readyToStart()));
}

bool ServiceController::canRestart() const
{
    return idle() && running() && supported() && !m_connection.strategy().isEmpty()
        && m_connection.strategies().contains(strategy());
}

bool ServiceController::canConfigure() const
{
    return idle() && (state() == "missing" || installed());
}

void ServiceController::toggle()
{
    if (canToggle())
        execute(running() ? "remove" : "enable");
}

void ServiceController::remove()
{
    if (idle() && state() == "stopped")
        execute("remove");
}

void ServiceController::restart()
{
    if (canRestart())
        execute("restart", strategy());
}

void ServiceController::choose(const QString &name)
{
    if (!idle() || !m_connection.strategies().contains(name))
        return;
    if (!running()) {
        m_connection.choose(name);
        return;
    }
    if (supported() && (name != strategy() || name != m_connection.strategy()))
        execute("restart", name);
}

void ServiceController::rememberMode(bool value)
{
    m_automatic = value;
    QSettings settings;
    settings.setValue("Interface/serviceAutomatic", value);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        m_message = "settings";
}

void ServiceController::setAutomatic(bool value)
{
    if (!canConfigure() || automatic() == value)
        return;
    if (installed()) {
        execute(value ? "auto" : "manual");
    } else {
        m_message.clear();
        rememberMode(value);
        emit changed();
    }
}

void ServiceController::execute(const QString &action, const QString &choice)
{
    auto previous = m_worker.future();
    Service::Request request{action, m_snapshot,
        {m_connection.folder(), choice.isEmpty() ? m_connection.strategy() : choice, m_connection.executable()},
        m_connection.fingerprint(), {}, automatic()};
    m_pending = true;
    m_action = action;
    m_message.clear();
    if (action == "remove" && m_automatic != automatic())
        rememberMode(automatic());
    m_connection.lockForOperation();
    m_process.setServiceBusy(true);
    emit changed();
    m_worker.setFuture(QtConcurrent::run([this, request, previous]() mutable {
        previous.waitForFinished();
        auto error = m_backend.perform(request);
        auto snapshot = m_backend.inspect();
        if (error.isEmpty() && (request.action == "enable" || request.action == "restart")
            && (snapshot.state != "running" || snapshot.strategy != request.target.strategy
                || !snapshot.belongsTo(request.target.folder)))
            error = "failed";
        return Result{snapshot, error};
    }));
}
