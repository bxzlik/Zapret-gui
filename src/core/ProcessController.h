#pragma once

#include <QFutureWatcher>
#include <QTimer>
#include <atomic>
#include <functional>

class Connection;

namespace Run {
Q_NAMESPACE

enum class State {
    Detecting, Off, Starting, Running,
    External, Service, Unavailable, Denied, InvalidPath, LaunchFailed,
    EarlyExit, Timeout, UnexpectedExit, StopFailed
};
Q_ENUM_NS(State)

struct Target
{
    QString folder;
    QString strategy;
    QString executable;
    bool testing = false;

    bool valid() const;
};

class Backend
{
public:
    virtual ~Backend() = default;
    virtual State probe() const = 0;
    // Return only once all owned handles have been released.
    virtual State run(const Target &target, const std::atomic_bool &stop,
                      const std::function<void()> &ready) = 0;
};
} // namespace Run

class ProcessController final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool locked READ locked NOTIFY changed)
    Q_PROPERTY(bool readyToStart READ readyToStart NOTIFY changed)

public:
    ProcessController(Connection &connection, Run::Backend &backend);
    ~ProcessController() override;

    QString status() const;
    bool locked() const { return m_testing; }
    bool readyToStart() const;
    bool beginTests();
    void endTests();
    void setServiceBusy(bool busy);
    Q_INVOKABLE void checkStatus();

signals:
    void changed();

private:
    void setState(Run::State state);
    Connection &m_connection;
    Run::Backend &m_backend;
    Run::State m_state = Run::State::Detecting;
    QTimer m_poll;
    QFutureWatcher<Run::State> m_probe;
    bool m_serviceBusy = false;
    bool m_testing = false;
};
