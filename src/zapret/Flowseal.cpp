#include "Flowseal.h"
#include "Inspection.h"
#include "ListDocument.h"

#include <QCryptographicHash>
#include <QDir>
#include <QRegularExpression>
#include <QVersionNumber>

namespace Flowseal {
namespace {
const QString game = "utils/game_filter.enabled";
const QString youtube = "utils/youtube_ws.enabled";
const QString updates = "utils/check_updates.enabled";
const QString ipset = "lists/ipset-all.txt";
const QString backup = ipset + ".backup";
const QString discord = "bin/ACTIVE_DISCORD_UDP.bin";
const QString games = "bin/ACTIVE_GAME_UDP.bin";
const QStringList gameModes{"disabled", "all", "tcp", "udp"};
const QStringList wsModes{"disabled", "ws-fake", "ws-disorder", "ws-disorder2"};
const QByteArray sentinel = "203.0.113.113/32";

} // namespace

bool validPorts(QString value)
{
    value.remove(' ');
    static const QRegularExpression range(R"(^([1-9][0-9]{0,4})(?:-([1-9][0-9]{0,4}))?\z)");
    if (value.size() > 1024)
        return false;
    for (const auto &item : value.split(',')) {
        const auto m = range.match(item);
        const int first = m.captured(1).toInt();
        const int last = m.hasCaptured(2) ? m.captured(2).toInt() : first;
        if (!m.hasMatch() || first > last || last > 65535)
            return false;
    }
    return true;
}

namespace {
bool parseGame(const QByteArray &bytes, QVariantMap &values)
{
    QString mode = "disabled", tcp = "1024-65535", udp = tcp;
    if (bytes.size() > 4096)
        return false;
    for (const auto &line : QString::fromLatin1(bytes).toLower().split('\n')) {
        auto key = line.chopped(int(line.endsWith('\r')));
        if (key.isEmpty())
            continue;
        auto value = key.section('=', 1);
        key = key.section('=', 0, 0);
        if (key == "mode")
            mode = value;
        else if (value.isEmpty() && (key == "all" || key == "tcp" || key == "udp"))
            mode = key;
        else if (key == "tcp" || key == "udp")
            (key == "tcp" ? tcp : udp) = value.remove(' ');
        else
            return false;
    }
    if (!gameModes.contains(mode) || !validPorts(tcp) || !validPorts(udp))
        return false;
    values["game"] = int(gameModes.indexOf(mode));
    values["tcp"] = tcp;
    values["udp"] = udp;
    return true;
}

int ipMode(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return 2;
    if (!bytes.contains(sentinel))
        return 0;
    for (auto line : bytes.split('\n')) {
        const auto comment = line.indexOf('#');
        if (comment >= 0)
            line.truncate(comment);
        if (line.trimmed() == sentinel)
            return 1;
    }
    return 0;
}

QByteArray digest(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}
} // namespace

Settings Settings::read(const QString &folder)
{
    Settings s;
    s.root = QDir::fromNativeSeparators(folder) + "/";
    for (const auto &name : {QString("service.bat"), game, youtube, updates, ipset, backup, discord, games}) {
        s.error = ListFiles::read(s.root + name, s.files[name]);
        if (!s.error.isEmpty())
            return s;
        if (name == "service.bat" && !compatibleManager(s.files[name].value_or(""))) {
            s.error = "unsupported";
            return s;
        }
    }
    if (!s.files[ipset]) {
        s.error = "read";
        return s;
    }
    const auto ws = s.files[youtube].value_or("mode=ws-disorder").toLower();
    const auto mode = QString::fromLatin1(ws).remove(QRegularExpression(R"(\r?\n\z)"));
    const int wsIndex = wsModes.indexOf(mode.mid(5));
    if (!parseGame(s.files[game].value_or(""), s.values)
        || !mode.startsWith("mode=") || wsIndex < 0) {
        s.error = "format";
        return s;
    }
    s.values["youtube"] = wsIndex;
    s.values["updates"] = int(s.files[updates].has_value());
    s.values["ipset"] = ipMode(*s.files[ipset]);

    const QDir bin(s.root + "bin");
    const auto names = bin.entryList({"*.bin"}, QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    qint64 budget = 32 * 1024 * 1024;
    for (const auto &name : names) {
        if (name.startsWith("ACTIVE_", Qt::CaseInsensitive))
            continue;
        ListFiles::Snapshot data;
        if (ListFiles::read(bin.filePath(name), data).isEmpty() && data && !data->isEmpty()) {
            budget -= data->size();
            if (budget < 0 || s.candidates.size() >= 256) {
                s.error = "limit";
                return s;
            }
            s.candidates.insert(name, digest(*data));
        }
    }
    s.values["candidates"] = s.candidates.keys();
    for (const auto &key : {discord, games}) {
        const auto name = s.files[key] ? s.candidates.key(digest(*s.files[key])) : QString();
        s.values[key == discord ? "discord" : "games"] = int(s.candidates.keys().indexOf(name));
    }
    return s;
}

QString Settings::verify() const
{
    if (!error.isEmpty() || root.isEmpty())
        return "unsupported";
    ListFiles::Snapshot script;
    if (!ListFiles::read(root + "service.bat", script).isEmpty() || !script || script != files.value("service.bat"))
        return "conflict";
    return {};
}

QString Settings::change(const QString &key, int index, const QString &tcp, const QString &udp) const
{
    if (auto problem = verify(); !problem.isEmpty())
        return problem;
    auto save = [&](const QString &name, const QByteArray &data) {
        return ListFiles::save(root + name, files.value(name), data);
    };
    if (key == "game") {
        const auto t = QString(tcp.isEmpty() ? values["tcp"].toString() : tcp).remove(' ');
        const auto u = QString(udp.isEmpty() ? values["udp"].toString() : udp).remove(' ');
        if (!validPorts(t) || !validPorts(u) || gameModes.value(index).isEmpty())
            return "ports";
        return save(game, QString("mode=%1\r\ntcp=%2\r\nudp=%3\r\n").arg(gameModes[index], t, u).toLatin1());
    }
    if (key == "youtube" && !wsModes.value(index).isEmpty())
        return save(youtube, "mode=" + wsModes[index].toLatin1() + "\r\n");
    if (key == "updates" && (index == 0 || index == 1))
        return index ? save(updates, "ENABLED\r\n") : ListFiles::removeFlag(root + updates, files[updates]);
    if (key == "ipset" && index >= 0 && index <= 2) {
        const auto current = files[ipset];
        if (!current)
            return "conflict";
        const int mode = ipMode(*current);
        // Check before restoring .backup too. It may predate local edits.
        if (mode == 1 && current->trimmed() != sentinel)
            return "mixed";
        if (mode == index)
            return "conflict";
        const auto previous = files[backup];
        if (index == 0) {
            if (!previous || ipMode(*previous) != 0)
                return "missingIPSet";
            ListFiles::Snapshot check;
            if (!ListFiles::read(root + backup, check).isEmpty() || previous != check)
                return "conflict";
            return save(ipset, *previous);
        }
        if (mode == 0) {
            ListFiles::Snapshot check;
            if (!ListFiles::read(root + ipset, check).isEmpty() || check != current)
                return "conflict";
            if (auto e = save(backup, *current); !e.isEmpty())
                return e;
        }
        return save(ipset, index == 1 ? sentinel + "\r\n" : QByteArray());
    }
    if (key == "discord" || key == "games") {
        const auto name = candidates.keys().value(index);
        ListFiles::Snapshot data;
        if (name.isEmpty() || !ListFiles::read(root + "bin/" + name, data).isEmpty()
            || !data || digest(*data) != candidates.value(name))
            return "conflict";
        return save(key == "discord" ? discord : games, *data);
    }
    return "format";
}

QString Preview::prepareIPSet(const Settings &settings, const QByteArray &download)
{
    ListDocument document;
    if (!document.parse(download, true).isEmpty() || document.keys.isEmpty() || ipMode(download) != 0)
        return "invalidDownload";
    for (const auto &line : document.lines) {
        if (!line.issue.isEmpty() && line.issue != "duplicate")
            return "invalidDownload";
    }
    kind = "ipset";
    path = settings.root + ipset;
    original = settings.files.value(ipset);
    replacement = download;
    count = document.keys.size();
    return original == replacement ? "unchanged" : QString();
}

QString Preview::apply() const
{
    if (!original || kind.isEmpty() || replacement == original)
        return "conflict";
    return ListFiles::save(path, original, replacement);
}

QString checkVersion(const QByteArray &download, const QString &installed, QString &version)
{
    const auto text = QString::fromUtf8(download).trimmed();
    if (!releaseVersion(text) || !releaseVersion(installed))
        return "invalidDownload";
    version = text;
    return QVersionNumber::fromString(text) > QVersionNumber::fromString(installed) ? "newVersion" : "current";
}
} // namespace Flowseal
