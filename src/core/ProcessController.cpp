#include "ProcessController.h"
#include "Connection.h"

#include <QMetaEnum>
#include <QRegularExpression>
#include <QtConcurrentRun>

using Run::State;

bool Run::Target::valid() const
{
    // Only the basename goes to cmd.exe. The directory is passed as a separate argument.
    static const QRegularExpression bat(R"(^general[ a-zA-Z0-9_().+-]*\.bat\z)",
                                        QRegularExpression::CaseInsensitiveOption);
    const QString path = QDir::fromNativeSeparators(folder);
    return path.size() > 2 && path[0].isLetter() && path.mid(1, 2) == ":/"
        && !path.contains(QRegularExpression(R"([%!"&|<>^\r\n])"))
        && bat.match(strategy).hasMatch()
        && (executable == "bin/winws2.exe" || executable == "bin/winws.exe");
}

static bool blocked(State state)
{
    return state == State::External || state == State::Service
        || state == State::Unavailable || state == State::Detecting;
}

ProcessController::ProcessController(Connection &connection, Run::Backend &backend)
    : m_connection(connection), m_backend(backend)
{
    connect(&m_connection, &Connection::verifiedForRun, this, &ProcessController::launch);
    connect(&m_connection, &Connection::changed, this, [this] {
        if (!locked() && !blocked(m_state) && !m_connection.stage().isEmpty())
            m_state = State::Off;
        emit changed();
    });
    connect(&m_session, &QFutureWatcher<State>::finished, this, &ProcessController::finished);
    connect(&m_probe, &QFutureWatcher<State>::finished, this, [this] {
        if (locked())
            return;
        const State found = m_probe.result();
        if (found != State::Off || blocked(m_state))
            setState(found);
    });
    connect(&m_poll, &QTimer::timeout, this, &ProcessController::checkStatus);
    m_poll.start(2000);
    checkStatus();
}

ProcessController::~ProcessController()
{
    m_stop = true;
    m_session.waitForFinished();
    m_probe.waitForFinished();
    m_connection.releaseRun();
}

void ProcessController::checkStatus()
{
    if (!locked() && !m_probe.isRunning())
        m_probe.setFuture(QtConcurrent::run([this] { return m_backend.probe(); }));
}

QString ProcessController::status() const
{
    if (m_testing)
        return "Testing";
    return QString::fromLatin1(QMetaEnum::fromType<State>().valueToKey(int(m_state)));
}

bool ProcessController::locked() const
{
    return m_testing || running() || m_state == State::Starting || m_state == State::Stopping || m_state == State::Restarting;
}

bool ProcessController::beginTests()
{
    if (!canToggle() || running())
        return false;
    m_connection.lockForTests();
    m_testing = true;
    emit changed();
    return true;
}

void ProcessController::endTests()
{
    m_connection.releaseRun();
    m_testing = false;
    setState(State::Detecting);
    checkStatus();
}

bool ProcessController::canToggle() const
{
    return running() || (!m_serviceBusy && !locked() && !blocked(m_state) && !m_connection.strategy().isEmpty()
                         && m_connection.stage().isEmpty());
}

void ProcessController::setServiceBusy(bool busy)
{
    m_serviceBusy = busy;
    emit changed();
}

void ProcessController::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit changed();
}

void ProcessController::toggle()
{
    if (!canToggle())
        return;
    if (running()) {
        setState(State::Stopping);
        m_stop = true;
    } else {
        setState(State::Starting);
        m_connection.verifyForRun();
    }
}

void ProcessController::restart()
{
    if (!running())
        return;
    setState(State::Restarting);
    m_stop = true;
}

void ProcessController::launch(bool valid)
{
    const Run::Target target{m_connection.folder(), m_connection.strategy(), m_connection.executable()};
    if (!valid || !target.valid()) {
        m_connection.releaseRun();
        setState(valid ? State::InvalidPath : State::Off);
        return;
    }

    m_stop = false;
    m_session.setFuture(QtConcurrent::run([this, target] {
        return m_backend.run(target, m_stop, [this] {
            QMetaObject::invokeMethod(this, [this] {
                if (m_state == State::Starting || m_state == State::Restarting)
                    setState(State::Running);
            }, Qt::QueuedConnection);
        });
    }));
}

void ProcessController::finished()
{
    const auto result = m_session.result();
    if (m_state == State::Restarting && result == State::Off) {
        m_connection.verifyForRun();
        return;
    }
    m_connection.releaseRun();
    setState(result);
    checkStatus();
}
