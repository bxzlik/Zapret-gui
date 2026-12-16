#include "ListEditor.h"

#include <QDir>
#include <QtConcurrentRun>

ListEditor::ListEditor()
{
    connect(&m_job, &QFutureWatcher<Result>::finished, this, &ListEditor::finish);
    connect(&m_files, &QFileSystemWatcher::fileChanged, this, &ListEditor::checkDisk);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this, &ListEditor::checkDisk);
    connect(&m_probe, &QFutureWatcher<bool>::finished, this, [this] {
        m_checking = false;
        if (m_checkAgain || m_busy) {
            checkDisk();
        } else if (m_probe.result() != m_conflict) {
            m_conflict = m_probe.result();
            watch();
            emit changed();
        }
    });
}

int ListEditor::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QHash<int, QByteArray> ListEditor::roleNames() const
{
    return {{Qt::DisplayRole, "entry"}, {Qt::UserRole, "issue"}, {Qt::UserRole + 1, "comment"}};
}

QVariant ListEditor::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const auto &line = m_doc.lines.at(m_rows.at(index.row()));
    switch (role) {
    case Qt::DisplayRole: return line.text;
    case Qt::UserRole: return line.issue;
    case Qt::UserRole + 1: return line.comment;
    default: return {};
    }
}

void ListEditor::rebuild()
{
    m_rows.clear();
    for (int i = 0; i < m_doc.lines.size(); ++i) {
        if (m_filter.isEmpty() || m_doc.lines.at(i).text.contains(m_filter, Qt::CaseInsensitive))
            m_rows.append(i);
    }
}

void ListEditor::search(const QString &query)
{
    if (m_filter == query.trimmed())
        return;
    beginResetModel();
    m_filter = query.trimmed();
    rebuild();
    endResetModel();
}

void ListEditor::open(const QString &folder, int index)
{
    if (m_busy || index < 0 || index >= ListDocument::names.size() || folder.isEmpty())
        return;
    m_index = index;
    m_path = QDir(folder).filePath("lists/" + fileName());
    m_ready = m_conflict = false;
    m_filter.clear();
    run(Action::Open);
}

void ListEditor::close()
{
    if (m_busy)
        return;
    m_ready = false;
    watch();
    beginResetModel();
    m_source.reset();
    m_doc = {};
    m_rows.clear();
    endResetModel();
    emit changed();
}

void ListEditor::add(const QString &text) { run(Action::Add, text); }
void ListEditor::importFile(const QUrl &url) { run(Action::Import, url.toLocalFile()); }
void ListEditor::exportFile(const QUrl &url) { run(Action::Export, url.toLocalFile()); }
void ListEditor::restore() { run(Action::Restore); }

void ListEditor::removeRowAt(int row)
{
    if (row >= 0 && row < m_rows.size())
        run(Action::Remove, {}, m_rows.at(row));
}

void ListEditor::save()
{
    if (canSave())
        run(Action::Save);
}

void ListEditor::run(Action action, const QString &input, int row)
{
    if (m_busy || (action != Action::Open && !m_ready))
        return;
    m_busy = true;
    m_message.clear();
    m_errorLine = 0;
    emit changed();
    const bool ip = m_index % 3 == 2;
    m_job.setFuture(QtConcurrent::run([action, input, row, ip, path = m_path,
                                        doc = m_doc, source = m_source]() mutable {
        Result result{action, source, doc, {}};
        auto &error = result.error;
        auto &draft = result.doc;
        switch (action) {
        case Action::Open:
            draft = {};
            error = ListFiles::read(path, result.source);
            if (error.isEmpty() && result.source)
                error = draft.parse(*result.source, ip);
            break;
        case Action::Add:
            error = draft.append(input.toUtf8(), ip);
            break;
        case Action::Remove:
            draft.remove(row, ip);
            break;
        case Action::Import:
        case Action::Restore: {
            const bool restore = action == Action::Restore;
            ListFiles::Snapshot data;
            error = ListFiles::read(restore ? path + ".zapretgui.bak" : input, data);
            if (error.isEmpty() && !data)
                error = restore ? "noBackup" : "read";
            if (error.isEmpty())
                error = restore ? draft.parse(*data, ip) : draft.append(*data, ip);
            break;
        }
        case Action::Export:
            error = ListFiles::exportNew(input, doc.bytes);
            break;
        case Action::Save:
            error = ListFiles::save(path, source, doc.bytes);
            break;
        }
        return result;
    }));
}

void ListEditor::finish()
{
    const auto result = m_job.result();
    const auto action = result.action;
    m_message = result.error;
    if (action == Action::Open || (m_message.isEmpty() && action != Action::Save && action != Action::Export)) {
        beginResetModel();
        if (action == Action::Open) {
            m_source = result.source;
            m_ready = m_message.isEmpty();
        }
        m_doc = m_ready ? result.doc : ListDocument{};
        rebuild();
        endResetModel();
    }
    if (m_message == "conflict")
        m_conflict = true;
    if ((action == Action::Add || action == Action::Import) && !m_message.isEmpty())
        m_errorLine = result.doc.errorLine;
    if (m_message.isEmpty()) {
        switch (action) {
        case Action::Save: m_source = m_doc.bytes; m_message = "saved"; break;
        case Action::Restore: m_message = "restored"; break;
        case Action::Export: m_message = "exported"; break;
        case Action::Import: m_message = "imported"; break;
        default: break;
        }
    }
    m_busy = false;
    if (action == Action::Open || action == Action::Save)
        watch();
    if (action == Action::Open || action == Action::Save || m_checkAgain)
        checkDisk();
    emit changed();
    if (result.error.isEmpty()) {
        if (action == Action::Add || action == Action::Import)
            emit added();
        if (action == Action::Remove)
            emit removed();
        if (action == Action::Save)
            emit saved();
    }
}

void ListEditor::watch()
{
    const auto old = m_files.files() + m_files.directories();
    if (!old.isEmpty())
        m_files.removePaths(old);
    if (m_ready) {
        m_files.addPath(QFileInfo(m_path).absolutePath());
        m_files.addPath(m_path);
    }
}

void ListEditor::checkDisk()
{
    m_checkAgain = m_busy || m_checking;
    if (m_checkAgain || !m_ready)
        return;
    m_checking = true;
    m_probe.setFuture(QtConcurrent::run([path = m_path, source = m_source] {
        ListFiles::Snapshot current;
        return !ListFiles::read(path, current).isEmpty() || current != source;
    }));
}
