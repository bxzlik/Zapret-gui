#pragma once

#include <QWinEventNotifier>
#include <qt_windows.h>
#include <memory>

// An auto-reset event both identifies this interactive session and queues a
// restore request even when the first window has not finished loading yet.
class Instance final : public QObject
{
    Q_OBJECT
public:
    explicit Instance(const wchar_t *name)
    {
        const auto event = CreateEventW(nullptr, FALSE, FALSE, name);
        const auto error = GetLastError();
        m_event.reset(event);
        if (!event)
            return;
        if (error == ERROR_ALREADY_EXISTS) {
            m_notified = SetEvent(event);
            return;
        }
        m_notifier = new QWinEventNotifier(event, this);
        connect(m_notifier, &QWinEventNotifier::activated, this, &Instance::requested);
    }

    ~Instance() override { delete m_notifier; }
    bool primary() const { return m_notifier != nullptr; }
    bool notified() const { return m_notified; }

signals:
    void requested();

private:
    std::unique_ptr<void, decltype(&CloseHandle)> m_event{nullptr, CloseHandle};
    QWinEventNotifier *m_notifier = nullptr;
    bool m_notified = false;
};
