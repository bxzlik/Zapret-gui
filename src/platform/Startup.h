#pragma once

#include <QSettings>
#include <QFileInfo>
#include <QDir>

class Startup final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    Q_PROPERTY(QString previousPath READ previousPath NOTIFY changed)
public:
    Startup(QSettings &run, const QString &launcher)
        : m_run(run), m_launcher(launcher), m_command('"' + QDir::toNativeSeparators(launcher) + '"')
    {
        refresh();
    }
    bool enabled() const { return m_enabled; }
    bool failed() const { return m_failed; }
    QString previousPath() const { return m_previousPath; }

    Q_INVOKABLE void refresh()
    {
        m_run.sync();
        const auto command = m_run.value(key).toString();
        m_enabled = command == m_command;
        m_previousPath.clear();
        if (!m_enabled && m_run.status() == QSettings::NoError && command.startsWith('"')
            && command.endsWith('"') && command.count('"') == 2
            && command == QSettings().value(savedCommand).toString()) {
            const auto old = command.mid(1, command.size() - 2);
            if (old.endsWith("\\ZapretStartup.exe", Qt::CaseInsensitive) && !QFileInfo::exists(old)
                && QFileInfo(m_launcher).isFile() && m_command.size() <= 260)
                m_previousPath = old;
        }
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
        write(value);
    }

    Q_INVOKABLE void repair(QString confirmedPath)
    {
        refresh();
        if (!confirmedPath.isEmpty() && confirmedPath == m_previousPath)
            write(true);
    }

signals:
    void changed();

private:
    void write(bool value)
    {
        if (value)
            m_run.setValue(key, m_command);
        else
            m_run.remove(key);
        refresh();
        if (!m_failed && value == m_enabled) {
            QSettings settings;
            if (value)
                settings.setValue(savedCommand, m_command);
            else
                settings.remove(savedCommand);
        }
    }

    const QString key = "ZapretGUI";
    const QString savedCommand = "Interface/guiStartupCommand";
    QString m_previousPath;
    QSettings &m_run;
    QString m_launcher;
    QString m_command;
    bool m_enabled = false;
    bool m_failed = false;
};
