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

ProcessController::ProcessController(Connection &connection, Run::Backend &backend)
    : m_connection(connection), m_backend(backend)
{
    connect(&connection, &Connection::changed, this, &ProcessController::changed);
    connect(&connection, &Connection::driverChanged, this, &ProcessController::changed);
    connect(&m_probe, &QFutureWatcher<State>::finished, this, [this] {
        if (!locked())
            setState(m_probe.result());
    });
    connect(&m_poll, &QTimer::timeout, this, &ProcessController::checkStatus);
    m_poll.start(2000);
    checkStatus();
}

ProcessController::~ProcessController()
{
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

bool ProcessController::beginTests()
{
    if (!readyToStart())
        return false;
    m_connection.lockForOperation();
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

bool ProcessController::readyToStart() const
{
    return !m_serviceBusy && !locked() && !m_connection.launchBlocked() && m_state == State::Off
        && !m_connection.strategy().isEmpty() && m_connection.stage().isEmpty();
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
