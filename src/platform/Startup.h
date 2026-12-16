#pragma once

#include <QSettings>
#include <QFileInfo>
#include <QDir>

class Startup final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
public:
    Startup(QSettings &run, const QString &launcher)
        : m_run(run), m_launcher(launcher), m_command('"' + QDir::toNativeSeparators(launcher) + '"')
    {
        refresh();
    }
    bool enabled() const { return m_enabled; }
    bool failed() const { return m_failed; }

    Q_INVOKABLE void refresh()
    {
        m_run.sync();
        m_enabled = m_run.value(key).toString() == m_command;
        m_failed = m_run.status() != QSettings::NoError || (m_run.contains(key) && !m_enabled)
            || (m_enabled && !QFileInfo(m_launcher).isFile());
        emit changed();
    }

    Q_INVOKABLE void setEnabled(bool value)
    {
        refresh();
        if (value == m_enabled)
            return;
        if (value && (m_failed || !QFileInfo(m_launcher).isFile() || m_command.size() > 260)) {
            m_failed = true;
            emit changed();
            return;
        }
        if (value)
            m_run.setValue(key, m_command);
        else
            m_run.remove(key);
        refresh();
    }

signals:
    void changed();

private:
    const QString key = "ZapretGUI";
    QSettings &m_run;
    QString m_launcher;
    QString m_command;
    bool m_enabled = false;
    bool m_failed = false;
};
