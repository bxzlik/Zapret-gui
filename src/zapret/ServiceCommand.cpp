#include "ServiceCommand.h"

#include "Flowseal.h"
#include "Inspection.h"
#include "core/ProcessController.h"
#include <QDir>
#include <QRegularExpression>

namespace Flowseal {
bool matchesDriver(const QString &folder, QString path)
{
    if (path.startsWith('"') && path.endsWith('"'))
        path = path.mid(1, path.size() - 2);
    if (path.startsWith("\\??\\") || path.startsWith("\\\\?\\"))
        path.remove(0, 4);
    return !folder.isEmpty() && QDir::fromNativeSeparators(path).compare(
        QDir(folder).filePath("bin/WinDivert64.sys"), Qt::CaseInsensitive) == 0;
}

QString servicePrefix(const QString &folder)
{
    return '"' + QDir::toNativeSeparators(QDir(folder).filePath("bin/winws2.exe")) + "\" --chdir";
}

// Extract literal values from the supported manager. Never evaluate batch expressions.
static bool youtubeOptions(const QString &script, int mode, QString &options, QString &profile)
{
    if (!mode)
        return true;
    static const QStringList modes{"", "ws-fake", "ws-disorder", "ws-disorder2"};
    QString actions, extra;
    for (const auto &raw : script.split('\n')) {
        const auto line = raw.trimmed();
        if (line.startsWith("call :youtube_ws_mode " + modes.value(mode) + " ")) {
            actions = line.section('"', 1, 1);
            extra = line.section('"', 3, 3);
        } else if (line.startsWith("set \"YoutubeWSOptions=--") && line.endsWith('"')) {
            options = line.section('=', 1).chopped(1);
        } else if (line.startsWith("set \"YoutubeWSProfile=--") && line.endsWith('"')) {
            profile = line.section('=', 1).chopped(1);
        }
    }
    if (actions.isEmpty() || options.isEmpty() || !profile.contains("%YoutubeWSActions%"))
        return false;
    profile.replace("%YoutubeWSActions%", actions);
    if (!extra.isEmpty())
        options += " " + extra;
    return true;
}

QString strategyArguments(const QByteArray &bat)
{
    static const QRegularExpression start(
        R"re(^start\s+(?:"[^"]*"\s+)?(?:/min\s+)?"%BIN%winws2\.exe"\s+(.+)$)re",
        QRegularExpression::CaseInsensitiveOption);
    QStringList parts;
    bool complete = false;
    for (const auto &raw : QString::fromUtf8(bat).split('\n')) {
        auto line = raw.trimmed();
        if (line.isEmpty())
            continue;
        if (parts.isEmpty()) {
            const auto match = start.match(line);
            if (!match.hasMatch())
                continue;
            line = match.captured(1);
        } else if (complete) {
            if (start.match(line).hasMatch())
                return {};
            continue;
        }
        complete = !line.endsWith('^');
        parts << (complete ? line : line.chopped(1).trimmed());
    }
    if (!complete || parts.isEmpty())
        return {};
    auto args = parts.join(' ');
    auto literal = args;
    for (const auto *variable : {"%BIN%", "%LISTS%", "%LUA%", "%GameFilterTCP%", "%GameFilterUDP%",
                                 "%GameFilter%", "%YoutubeWSOptions%", "%YoutubeWSProfile%"})
        literal.remove(QLatin1String(variable));
    static const QRegularExpression invalid(R"([%&|<>^\x00-\x1f\x{fffd}])");
    if (!args.startsWith("--") || args.size() > 32000 || literal.contains(invalid) || args.count('"') % 2)
        return {};
    return args;
}

QString serviceCommand(const Run::Target &target, const QString &fingerprint, QString &command)
{
    command.clear();
    if (!target.valid() || target.executable != "bin/winws2.exe")
        return "format";
    const auto release = inspectFolder(target.folder, std::atomic_bool{false});
    if (!release.error.isEmpty() || release.fingerprint != fingerprint
        || !release.strategies.contains(target.strategy))
        return "changed";

    const auto settings = Settings::read(target.folder);
    ListFiles::Snapshot bat;
    if (!settings.error.isEmpty() || !ListFiles::read(settings.root + target.strategy, bat).isEmpty() || !bat)
        return "format";
    auto args = strategyArguments(*bat);
    if (args.isEmpty())
        return "format";
    QString options, profile;
    if (!youtubeOptions(QString::fromUtf8(*settings.files.value("service.bat")),
                        settings.values["youtube"].toInt(), options, profile))
        return "format";
    const auto game = settings.values["game"].toInt();
    const QString tcp = game == 1 || game == 2 ? settings.values["tcp"].toString() : "12";
    const QString udp = game == 1 || game == 3 ? settings.values["udp"].toString() : "12";
    args.replace("%BIN%", ".\\").replace("%LISTS%", "..\\lists\\").replace("%LUA%", "..\\lua\\")
        .replace("%GameFilterTCP%", tcp).replace("%GameFilterUDP%", udp)
        .replace("%GameFilter%", game == 3 ? udp : tcp)
        .replace("%YoutubeWSOptions%", options).replace("%YoutubeWSProfile%", profile);
    static const QRegularExpression invalid(R"([%&|<>^\x00-\x1f\x{fffd}])");
    if (!args.startsWith("--") || args.contains(invalid) || args.count('"') % 2
        || args.size() + target.folder.size() > 32000)
        return "format";
    command = servicePrefix(target.folder) + " " + args;
    return {};
}

QString initializeLists(const QString &folder)
{
    const QDir lists(QDir(folder).filePath("lists"));
    for (const auto *name : {"list-general-user.txt", "list-exclude-user.txt", "ipset-exclude-user.txt"}) {
        const auto path = lists.filePath(name);
        ListFiles::Snapshot data;
        if (!ListFiles::read(path, data).isEmpty())
            return "lists";
        if (!data && !ListFiles::exportNew(path, path.contains("/ipset-exclude-user.txt")
                ? "203.0.113.113/32\r\n" : "domain.example.abc\r\n").isEmpty())
            return "lists";
    }
    return {};
}
} // namespace Flowseal
