#include "ServiceController.h"

#include "Connection.h"
#include "zapret/ServiceCommand.h"
#include <QRegularExpression>
#include <QtConcurrentRun>

Service::Snapshot Service::Snapshot::fromConfig(const QString &state, const QString &command, bool automatic,
                                                const QString &display, const QString &marker, bool ownProcess,
                                                const QString &account)
{
    Snapshot result{state, command, {}, automatic};
    if (!ownProcess || account.compare("LocalSystem", Qt::CaseInsensitive) != 0)
        return result;
    if (display.startsWith(guiLabel)) {
        result.strategy = display.mid(guiLabel.size());
    } else if (display == "zapret" && !marker.isEmpty()) {
        result.strategy = marker + ".bat";
        result.flowseal = true;
        if (result.flowsealFolder().isEmpty()) {
            result.flowseal = false;
            result.strategy.clear();
        }
    }
    return result;
}

QString Service::Snapshot::flowsealFolder() const
{
    if (!flowseal)
        return {};
    static const QRegularExpression pattern(
        R"re(^"([A-Za-z]:\\[^":\r\n]+)\\bin\\winws2\.exe" --chdir +--[a-z])re",
        QRegularExpression::CaseInsensitiveOption);
    const auto folder = QDir::fromNativeSeparators(pattern.match(command).captured(1));
    if (folder.isEmpty() || QDir::cleanPath(folder) != folder || !belongsTo(folder))
        return {};
    return folder;
}

bool Service::Snapshot::belongsTo(const QString &folder) const
{
    const Run::Target target{folder, strategy, "bin/winws2.exe"};
    return target.valid() && command.startsWith(Flowseal::servicePrefix(folder) + " ", Qt::CaseInsensitive);
}

QString Service::Backend::perform(Request &input)
{
    input.recovery.clear();
    if (input.action == "migrate")
        return migrate(input);
    auto request = input;
    const auto action = request.action;
    const auto original = request.expected;
    const bool creating = original.state == "missing";
    const bool removing = action == "remove";
    if (!creating && (!original.belongsTo(request.target.folder)
                      || (original.state != "running" && original.state != "stopped")))
        return "conflict";
    if (action == "manual")
        return creating ? QString("conflict") : apply(request);
    const bool autoStart = action == "auto";
    if (autoStart && creating)
        return "conflict";
    if ((removing && creating) || (action == "enable" && original.state == "running")
        || (action == "restart" && original.state != "running")
        || (!removing && !autoStart && action != "enable" && action != "restart"))
        return "conflict";
    if (!removing) {
        const auto access = folderAccess(request.target.folder);
        if (access == FolderAccess::Invalid)
            return "unsafe";
        if (autoStart) {
            if (request.fingerprint.isEmpty()
                || inspectFolder(request.target.folder, false).fingerprint != request.fingerprint)
                return "changed";
        } else {
            const auto error = Flowseal::serviceCommand(request.target, request.fingerprint, request.command);
            if (!error.isEmpty())
                return error;
            if (input.writableConfirmed && input.command != request.command)
                return "changed";
        }
        // No service changes, including stopping the current strategy, before consent.
        if (access == FolderAccess::Writable && !input.writableConfirmed) {
            input.command = request.command;
            return "confirmFolder";
        }
        if (autoStart)
            return apply(request);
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

    // Only restore a known running strategy. Rebuild its command from the
    // verified files, never replay a command read from SCM without validation.
    const auto recover = [&](const QString &error) {
        if (action != "restart" || original.strategy == input.target.strategy)
            return error;
        input.recovery = "restoreSkipped";
        if (error == "conflict" || error == "timeout" || inspect() != request.expected)
            return error;
        const auto access = folderAccess(request.target.folder);
        if (access == FolderAccess::Invalid || (access == FolderAccess::Writable && !request.writableConfirmed))
            return error;
        request.target.strategy = original.strategy;
        request.automatic = original.automatic;
        if (!Flowseal::serviceCommand(request.target, request.fingerprint, request.command).isEmpty()
            || request.command != original.command || inspect() != request.expected)
            return error;
        input.recovery = "restoreFailed";
        if (request.expected.strategy != original.strategy) {
            if (!step("reinstall").isEmpty())
                return error;
            request.expected = original;
            request.expected.state = "stopped";
        }
        if (inspect() == request.expected && step("start").isEmpty() && inspect() == original)
            input.recovery = "restored";
        return error;
    };
    if (creating || original.command != request.command || original.strategy != request.target.strategy) {
        if (const auto error = step(creating ? "install" : "reinstall"); !error.isEmpty())
            return recover(error);
        request.expected = {"stopped", request.command, request.target.strategy, request.automatic, original.flowseal};
    }
    const auto error = step("start");
    if (!error.isEmpty() && !creating)
        return recover(error);
    if (error.isEmpty() && action == "restart" && original.strategy != input.target.strategy
        && inspect() == request.expected)
        return recover("serviceExited");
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
    m_pendingFolder = QSettings().value("Interface/restartFolder").toString();
    connect(&connection, &Connection::changed, this, [this] {
        m_message.clear();
        m_recovery.clear();
        discover();
        emit changed();
    });
    connect(&process, &ProcessController::changed, this, &ServiceController::changed);
    connect(&m_worker, &QFutureWatcher<Result>::finished, this, [this] {
        const auto result = m_worker.result();
        m_pending = false;
        if (m_snapshot != result.snapshot) {
            m_snapshot = result.snapshot;
            m_recovery.clear();
            if (m_snapshot.state != "missing" || m_message != "driverKept")
                m_message.clear();
        }
        discover();
        if (m_snapshot.state == "missing" || m_snapshot.state == "stopped")
            rememberPending({});
        if (result.warning) {
            m_warning = result.warning;
            const auto &r = *m_warning;
            emit warningRequested(r.action, r.action == "migrate" ? r.sourceFolder : r.target.folder, r.target.strategy, r.automatic);
            emit changed();
            return;
        }
        if (m_action == "migrate") {
            if (result.message.isEmpty()) {
                m_connection.adopt(std::move(m_target));
                rememberPending({});
            } else if (m_target.staging && (result.snapshot.belongsTo(m_target.folder)
                       || result.recovery == "restoreFailed" || result.recovery == "restoreSkipped")) {
                // A failed SCM recovery may still refer to the new directory.
                m_target.staging->setAutoRemove(false);
            }
            m_target = {};
            m_message = result.message;
            m_recovery = result.recovery;
            finishOperation();
            emit switched(result.message);
        } else if (busy()) {
            const auto action = m_action;
            if (installed() && (action == "enable" || action == "restart")
                && result.message.isEmpty())
                m_connection.rememberStrategy(strategy());
            m_message = result.message;
            m_recovery = result.recovery;
            if (installed() && m_automatic != m_snapshot.automatic)
                rememberMode(m_snapshot.automatic);
            finishOperation();
            if (action == "restart" && running() && result.message.isEmpty())
                rememberPending({});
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
    if (m_pending || m_warning)
        return;
    m_pending = true;
    m_worker.setFuture(QtConcurrent::run([this] { return Result{m_backend.inspect(), {}}; }));
}

void ServiceController::discover()
{
    // Do this once, after both the saved connection and the initial SCM query
    // are ready. Later status polls must never replace a user's open editor.
    if (!m_discover || !m_connection.stage().isEmpty() || m_snapshot.state == "checking"
        || m_snapshot.state == "pending")
        return;
    m_discover = false;
    const auto folder = m_snapshot.flowsealFolder();
    if (!folder.isEmpty() && (m_snapshot.state == "running" || m_snapshot.state == "stopped"))
        m_connection.connectService(folder, strategy());
}

QString ServiceController::state() const
{
    if ((m_snapshot.state == "running" || m_snapshot.state == "stopped")
        && (!m_snapshot.belongsTo(m_connection.folder())
            || (m_snapshot.flowseal && (!supported() || !m_connection.supports(strategy())))))
        return m_snapshot.state == "running" ? "otherRunning" : "otherStopped";
    return m_snapshot.state;
}

QString ServiceController::status() const
{
    if (m_warning)
        return "Confirming";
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
    return m_connection.compatible();
}

bool ServiceController::canToggle() const
{
    return idle() && (running() || ((state() == "missing" || state() == "stopped")
        && m_connection.strategyCompatible() && m_process.readyToStart()));
}

bool ServiceController::canRestart() const
{
    return idle() && running() && !m_connection.launchBlocked()
        && m_connection.strategyCompatible() && m_connection.supports(strategy());
}

bool ServiceController::canConfigure() const
{
    return idle() && (state() == "missing" || (installed() && (automatic() || !m_connection.launchBlocked())));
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
    if (supported() && !m_connection.launchBlocked() && (name != strategy() || name != m_connection.strategy()))
        execute("restart", name);
}

bool ServiceController::restartPending() const
{
    return running() && !m_pendingFolder.isEmpty()
        && m_pendingFolder.compare(m_connection.folder(), Qt::CaseInsensitive) == 0;
}

void ServiceController::rememberPending(const QString &folder)
{
    if (folder == m_pendingFolder)
        return;
    m_pendingFolder = folder;
    QSettings settings;
    if (folder.isEmpty())
        settings.remove("Interface/restartFolder");
    else
        settings.setValue("Interface/restartFolder", folder);
    settings.sync();
    if (settings.status() != QSettings::NoError)
        m_message = "settings";
}

void ServiceController::configurationSaved()
{
    if (running()) {
        rememberPending(m_connection.folder());
        emit changed();
    }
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
    Service::Request request{action, m_snapshot,
        {m_connection.folder(), choice.isEmpty() ? m_connection.strategy() : choice, m_connection.executable()},
        m_connection.fingerprint(), {}, automatic()};
    if (action == "auto") {
        request.target.strategy = m_snapshot.strategy;
        request.automatic = true;
    }
    if (action == "remove") {
        request.trustedDriver = m_connection.trustedDriver();
        request.driverMismatch = m_connection.driverStatus() == "driverMismatch";
    }
    m_action = action;
    m_message.clear();
    m_recovery.clear();
    if (action == "remove" && m_automatic != automatic())
        rememberMode(automatic());
    m_connection.lockForOperation();
    m_process.setServiceBusy(true);
    submit(request);
}

void ServiceController::finishOperation()
{
    m_action.clear();
    m_connection.releaseRun();
    m_process.setServiceBusy(false);
    m_process.checkStatus();
}

void ServiceController::resolveWarning(bool proceed)
{
    if (!m_warning)
        return;
    auto request = std::move(*m_warning);
    m_warning.reset();
    if (!proceed) {
        const bool switching = m_action == "migrate";
        m_target = {};
        finishOperation();
        if (switching)
            emit switched("cancelled");
        emit changed();
        refresh();
        return;
    }
    request.writableConfirmed = true;
    submit(request);
}

void ServiceController::submit(const Service::Request &request)
{
    auto previous = m_worker.future();
    m_pending = true;
    emit changed();
    m_worker.setFuture(QtConcurrent::run([this, request = request, previous]() mutable {
        previous.waitForFinished();
        if (request.writableConfirmed) {
            auto current = m_backend.inspect();
            if (current != request.expected)
                return Result{current, "conflict"};
        }
        auto error = m_backend.perform(request);
        auto snapshot = m_backend.inspect();
        if (error == "confirmFolder") {
            if (snapshot != request.expected)
                return Result{snapshot, "conflict"};
            return Result{snapshot, {}, request};
        }
        if (error.isEmpty() && (request.action == "enable" || request.action == "restart")
            && (snapshot.state != "running" || snapshot.strategy != request.target.strategy
                || !snapshot.belongsTo(request.target.folder)))
            error = "failed";
        if (error.isEmpty() && request.action == "migrate"
            && (snapshot.state != request.expected.state || (snapshot.state != "missing"
                && (!snapshot.belongsTo(request.target.folder) || snapshot.automatic != request.expected.automatic
                    || snapshot.flowseal != request.expected.flowseal || snapshot.strategy != request.expected.strategy))))
            error = "conflict";
        if (request.recovery == "restored" && snapshot != request.expected)
            request.recovery = "restoreFailed";
        return Result{snapshot, error, {}, request.recovery};
    }));
}

bool ServiceController::switchRelease(Inspection target, std::function<bool()> unchanged)
{
    if (!idle() || !target.compatible() || m_connection.launchBlocked()
        || (!installed() && (state() != "missing" || m_process.status() != "Off")))
        return false;
    const auto choice = installed() ? strategy() : m_connection.strategy();
    if (!choice.isEmpty() && !target.compatibleStrategies.contains(choice))
        return false;
    Service::Request request{"migrate", m_snapshot, {target.folder, choice, target.executable},
                             target.fingerprint, {}, automatic()};
    request.unchanged = std::move(unchanged);
    request.sourceFolder = m_connection.folder();
    request.sourceFingerprint = m_connection.fingerprint();
    m_target = std::move(target);
    m_action = "migrate";
    m_message.clear();
    m_recovery.clear();
    m_connection.lockForOperation();
    m_process.setServiceBusy(true);
    submit(request);
    return true;
}

QString Service::Backend::migrate(Request &input)
{
    const auto original = input.expected;
    if (inspect() != original || input.sourceFolder.isEmpty() || input.sourceFingerprint.isEmpty()
        || input.fingerprint.isEmpty() || input.sourceFolder == input.target.folder)
        return "conflict";
    if (folderAccess(input.target.folder) != FolderAccess::Protected)
        return "unsafe";
    if (inspectFolder(input.sourceFolder, false).fingerprint != input.sourceFingerprint
        || inspectFolder(input.target.folder, false).fingerprint != input.fingerprint)
        return "changed";
    if (input.unchanged && !input.unchanged())
        return "changed";
    if (original.state == "missing")
        return inspect() == original ? QString() : "conflict";
    if (!original.belongsTo(input.sourceFolder) || original.strategy != input.target.strategy
        || (original.state != "running" && original.state != "stopped"))
        return "conflict";

    auto next = input;
    next.automatic = original.automatic;
    auto old = next;
    old.target.folder = input.sourceFolder;
    old.fingerprint = input.sourceFingerprint;
    old.sourceFolder.clear();
    const auto access = folderAccess(old.target.folder);
    if (access == FolderAccess::Invalid)
        return "unsafe";
    if (!Flowseal::serviceCommand(old.target, old.fingerprint, old.command).isEmpty()
        || old.command != original.command)
        return "serviceChanged";
    if (!Flowseal::serviceCommand(next.target, next.fingerprint, next.command).isEmpty()
        || (input.writableConfirmed && input.command != next.command))
        return "changed";
    if (access == FolderAccess::Writable && !input.writableConfirmed) {
        input.command = next.command;
        return "confirmFolder";
    }
    const auto step = [this](Request &request, const QString &action) {
        request.action = action;
        return apply(request);
    };
    const bool running = original.state == "running";
    if (input.unchanged && !input.unchanged())
        return "changed";
    if (running) {
        if (auto error = step(old, "stop"); !error.isEmpty())
            return error;
        next.expected.state = "stopped";
    }
    const auto stopped = next.expected;
    auto error = step(next, "reinstall");
    if (error.isEmpty()) {
        next.expected.command = next.command;
        if (running)
            error = step(next, "start");
        auto wanted = next.expected;
        wanted.state = original.state;
        if (error.isEmpty() && inspect() == wanted)
            return {};
        if (error.isEmpty())
            error = "serviceExited";
    }

    // Only undo our own change, while the service is known to be stopped.
    input.recovery = "restoreSkipped";
    if (error == "conflict" || error == "timeout" || inspect() != next.expected)
        return error;
    QString checked;
    if (!Flowseal::serviceCommand(old.target, old.fingerprint, checked).isEmpty() || checked != original.command)
        return error;
    input.recovery = "restoreFailed";
    old.expected = next.expected;
    if (old.expected != stopped) {
        old.sourceFolder = next.target.folder;
        if (!step(old, "reinstall").isEmpty())
            return error;
    }
    old.expected = stopped;
    if ((!running || step(old, "start").isEmpty()) && inspect() == original)
        input.recovery = "restored";
    return error;
}
