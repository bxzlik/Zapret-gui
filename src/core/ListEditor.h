#pragma once

#include "platform/ListFiles.h"
#include "zapret/ListDocument.h"
#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QUrl>

class ListEditor final : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int indexOfFile READ indexOfFile NOTIFY changed)
    Q_PROPERTY(QString fileName READ fileName NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool missing READ missing NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(bool conflict READ conflict NOTIFY changed)
    Q_PROPERTY(bool canSave READ canSave NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(int errorLine READ errorLine NOTIFY changed)
    Q_PROPERTY(int issues READ issues NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)

public:
    ListEditor();
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int indexOfFile() const { return m_index; }
    QString fileName() const { return ListDocument::names.at(m_index); }
    bool busy() const { return m_busy; }
    bool ready() const { return m_ready; }
    bool missing() const { return !m_source.has_value(); }
    bool dirty() const { return m_ready && m_doc.bytes != m_source.value_or(QByteArray()); }
    bool conflict() const { return m_conflict; }
    bool canSave() const { return dirty() && !m_conflict && m_doc.canSave(m_index); }
    QString message() const { return m_message; }
    int errorLine() const { return m_errorLine; }
    int issues() const { return m_doc.issues; }
    int total() const { return m_doc.lines.size(); }

    Q_INVOKABLE void open(const QString &folder, int index);
    Q_INVOKABLE void close();
    Q_INVOKABLE void search(const QString &query);
    Q_INVOKABLE void add(const QString &text);
    Q_INVOKABLE void removeRowAt(int row);
    Q_INVOKABLE void importFile(const QUrl &url);
    Q_INVOKABLE void exportFile(const QUrl &url);
    Q_INVOKABLE void restore();
    Q_INVOKABLE void save();

signals:
    void changed();
    void added();
    void removed();
    void saved();

private:
    enum class Action { Open, Add, Remove, Import, Export, Restore, Save };
    struct Result {
        Action action;
        ListFiles::Snapshot source;
        ListDocument doc;
        QString error;
    };

    void run(Action action, const QString &input = {}, int row = -1);
    void finish();
    void rebuild();
    void watch();
    void checkDisk();

    QFileSystemWatcher m_files;
    QFutureWatcher<Result> m_job;
    QFutureWatcher<bool> m_probe;
    ListFiles::Snapshot m_source;
    ListDocument m_doc;
    QList<int> m_rows;
    QString m_path;
    QString m_filter;
    QString m_message;
    int m_index = 0;
    int m_errorLine = 0;
    bool m_busy = false;
    bool m_ready = false;
    bool m_conflict = false;
    bool m_checkAgain = false;
    bool m_checking = false;
};
