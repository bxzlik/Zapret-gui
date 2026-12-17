#include "FlowMigration.h"
#include "core/ProcessController.h"
#include "zapret/Flowseal.h"
#include "zapret/ListDocument.h"
#include "zapret/ServiceCommand.h"
#include <QDir>
#include <QSaveFile>

namespace {
// Keep local order and comments. Only drop unmodified upstream entries that
// disappeared. Append upstream additions, never reinsert local deletions.
QString merge(const QByteArray &base, const QByteArray &local, const QByteArray &next, bool ip, QByteArray &out)
{
    if (local == base || next == base || local == next) {
        out = local == base ? next : local;
        return {};
    }
    ListDocument a, b, c;
    if (!a.parse(base, ip).isEmpty() || !b.parse(local, ip).isEmpty() || !c.parse(next, ip).isEmpty())
        return "merge";
    const auto token = [](const ListDocument::Line &line) {
        return line.comment ? line.text : line.text.section('#', 0, 0).trimmed().toLower();
    };
    QSet<QString> original, before, edited, incoming;
    for (const auto &line : a.lines) {
        original.insert(line.text);
        before.insert(token(line));
    }
    for (const auto &line : b.lines)
        edited.insert(token(line));
    for (const auto &line : c.lines)
        incoming.insert(token(line));
    if (local.startsWith("\xef\xbb\xbf"))
        out = local.left(3);
    for (const auto &line : b.lines) {
        if (line.comment || !original.contains(line.text) || incoming.contains(token(line)))
            out += local.sliced(line.start, line.length);
    }
    for (const auto &line : c.lines) {
        const auto key = token(line);
        if (key.isEmpty() || before.contains(key) || edited.contains(key))
            continue;
        if (!out.isEmpty() && !out.endsWith('\n'))
            out += "\r\n";
        out += next.sliced(line.start, line.length);
        edited.insert(key);
    }
    ListDocument check;
    return out.isEmpty() || !check.parse(out, ip).isEmpty() ? "merge" : QString();
}
} // namespace

bool FlowMigration::unchanged() const
{
    for (auto it = inputs.cbegin(); it != inputs.cend(); ++it) {
        ListFiles::Snapshot now;
        if (!ListFiles::read(source + "/" + it.key(), now).isEmpty() || now != it.value())
            return false;
    }
    return true;
}

QString FlowMigration::prepare(const Inspection &installed, const Inspection &baseline, const Inspection &target,
                               const QString &strategy, const std::atomic_bool &cancelled)
{
    if (!installed.compatible() || !baseline.compatible() || !target.compatible() || !target.staging
        || baseline.version != installed.version || installed.driverDigest != baseline.driverDigest
        || (!strategy.isEmpty() && !target.compatibleStrategies.contains(strategy)))
        return "incompatible";
    source = installed.folder;
    const auto settings = Flowseal::Settings::read(source);
    if (!settings.error.isEmpty())
        return "incompatible";
    inputs = settings.files;
    for (const auto &name : ListDocument::names) {
        const auto file = "lists/" + name;
        if (!ListFiles::read(source + "/" + file, inputs[file]).isEmpty())
            return "read";
    }
    for (auto it = inputs.cbegin(); it != inputs.cend(); ++it) {
        if (cancelled)
            return "cancelled";
        const auto &name = it.key();
        if (name == "service.bat")
            continue;
        const auto dest = target.folder + "/" + name;
        ListFiles::Snapshot incoming, base;
        if (!ListFiles::read(dest, incoming).isEmpty()
            || !ListFiles::read(baseline.folder + "/" + name, base).isEmpty())
            return "read";
        const auto &local = it.value();
        const bool active = name.startsWith("bin/");
        if (active && local == base)
            continue;
        if (!local) {
            if (name.startsWith("utils/") && incoming && !QFile::remove(dest))
                return "write";
            continue;
        }
        QByteArray bytes = *local;
        const bool ip = name == "lists/ipset-all.txt";
        if (name == "lists/list-general.txt" || name == "lists/list-exclude.txt"
            || (ip && settings.values["ipset"].toInt() == 0)) {
            bytes.clear();
            if (!base || !incoming || !merge(*base, *local, *incoming, ip, bytes).isEmpty())
                return "merge";
        } else if (active) {
            // Map the selected fake by name to the new official binary.
            // Never copy an executable or arbitrary binary from a local folder.
            const auto key = name.contains("DISCORD") ? "discord" : "games";
            const auto choice = settings.candidates.keys().value(settings.values[key].toInt());
            ListFiles::Snapshot replacement;
            if (choice.isEmpty() || !ListFiles::read(target.folder + "/bin/" + choice, replacement).isEmpty()
                || !replacement || replacement->isEmpty())
                return "incompatible";
            bytes = *replacement;
        }
        if (incoming && *incoming == bytes)
            continue;
        QSaveFile file(dest);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            return "write";
    }
    if (!unchanged() || inspectFolder(source, cancelled).fingerprint != installed.fingerprint)
        return "changed";
    const auto migrated = Flowseal::Settings::read(target.folder);
    if (!migrated.error.isEmpty())
        return "incompatible";
    for (const auto *key : {"game", "tcp", "udp", "youtube", "ipset", "updates"})
        if (migrated.values[key] != settings.values[key])
            return "incompatible";
    QString command;
    const auto chosen = strategy.isEmpty() ? target.compatibleStrategies.first() : strategy;
    if (!Flowseal::serviceCommand({target.folder, chosen, target.executable}, target.fingerprint, command).isEmpty())
        return "incompatible";
    return {};
}
