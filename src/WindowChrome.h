#pragma once

#include <QAbstractNativeEventFilter>
#include <QWindow>

class WindowChrome final : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT

public:
    void attach(QWindow *window);
    ~WindowChrome() override;

    Q_INVOKABLE void toggleMaximize();
    Q_INVOKABLE void minimize();

    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;

private:
    QWindow *m_window = nullptr;
    WId m_id = 0;
    bool m_useRegion = false;
};
