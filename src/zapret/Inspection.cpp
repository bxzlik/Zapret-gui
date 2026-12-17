#include "Inspection.h"
#include "ServiceCommand.h"

#include <QCollator>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>

Inspection Inspection::failure(const QString &code, const QString &detail)
{
    Inspection result;
    result.error = code;
    result.detail = detail;
    return result;
}

bool releaseVersion(const QString &version)
{
    static const QRegularExpression pattern(R"(^[0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5}\z)");
    return pattern.match(version).hasMatch();
}

bool compatibleManager(const QByteArray &script)
{
    if (!releaseVersion(flowsealVersion(script)))
        return false;
    // The manager must still describe the file layout used by Settings.
    const auto manager = script.toLower().replace('/', '\\');
    for (const auto *token : {"winws2.exe", "utils\\game_filter.enabled", "utils\\youtube_ws.enabled",
                              "utils\\check_updates.enabled", "lists\\ipset-all.txt",
                              "active_discord_udp.bin", "active_game_udp.bin"})
        if (!manager.contains(token))
            return false;
    return true;
}

QString flowsealVersion(const QByteArray &script)
{
    static const QRegularExpression version(
        R"re(^[ \t]*@?set[ \t]+"?LOCAL_VERSION[ \t]*=[ \t]*"?v?([0-9][0-9a-z._+-]{0,30})"?[ \t]*\r?$)re",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption);
    return version.match(QString::fromUtf8(script)).captured(1);
}

static bool regular(const QFileInfo &info, bool allowEmpty = false)
{
    return info.isFile() && !info.isSymLink() && info.isReadable() && (allowEmpty || info.size() > 0);
}

Inspection inspectFolder(const QString &path, const std::atomic_bool &cancelled)
{
    const QDir root(path);
    if (path.isEmpty() || !root.isAbsolute() || !root.exists() || !root.isReadable())
        return Inspection::failure("folder");

    Inspection result;
    result.folder = root.absolutePath();
    QStringList missing;
    for (const auto *name : {"bin", "lists", "utils"}) {
        const QFileInfo dir(root, name);
        if (!dir.isDir() || dir.isSymLink() || dir.isJunction())
            missing << name;
    }

    QStringList required{"service.bat", "bin/WinDivert.dll", "bin/WinDivert64.sys",
                         "bin/cygwin1.dll", "lists/list-general.txt", "lists/list-exclude.txt",
                         "lists/ipset-all.txt"};
    if (regular(QFileInfo(root, "bin/winws2.exe"))) {
        result.executable = "bin/winws2.exe";
        required << result.executable << "lua/zapret-lib.lua" << "lua/zapret-antidpi.lua";
        const QFileInfo lua(root, "lua");
        if (lua.isSymLink() || lua.isJunction())
            missing << "lua";
    } else if (regular(QFileInfo(root, "bin/winws.exe"))) {
        result.executable = "bin/winws.exe";
        required << result.executable;
    } else {
        missing << "bin/winws2.exe / winws.exe";
    }
    for (const QString &file : required) {
        // Flowseal represents IPSet "any" with a zero-byte file.
        if (!missing.contains(file.section('/', 0, 0)) && !regular(QFileInfo(root, file), file == "lists/ipset-all.txt"))
            missing << file;
    }

    QDirIterator entries(path, {"general*.bat"}, QDir::Files | QDir::NoSymLinks);
    while (entries.hasNext()) {
        if (cancelled)
            return Inspection::failure("cancelled");
        const auto info = entries.nextFileInfo();
        if (regular(info))
            result.strategies << info.fileName();
        if (result.strategies.size() > 512)
            return Inspection::failure("limit");
    }
    if (result.strategies.isEmpty())
        missing << "general*.bat";
    if (!missing.isEmpty())
        return Inspection::failure("missing", missing.join(", "));

    QCollator collator{QLocale(QLocale::English)};
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(result.strategies.begin(), result.strategies.end(), [&](const QString &a, const QString &b) {
        const bool first = a.compare("general.bat", Qt::CaseInsensitive) == 0;
        const bool second = b.compare("general.bat", Qt::CaseInsensitive) == 0;
        return first != second ? first : collator(a, b);
    });

    // A changed script or executable invalidates the remembered choice. Lists are editable.
    bool manager = false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 budget = 64 * 1024 * 1024;
    for (const QString &file : required + result.strategies) {
        if (cancelled)
            return Inspection::failure("cancelled");
        if (file.startsWith("lists/"))
            continue;
        QFile input(root.filePath(file));
        if (!input.open(QIODevice::ReadOnly))
            return Inspection::failure("read", file);
        const auto size = input.size();
        if (size > budget || (file.endsWith(".bat", Qt::CaseInsensitive) && size > 1024 * 1024))
            return Inspection::failure("limit");
        budget -= size;
        hash.addData(file.toUtf8());
        hash.addData(QByteArray::number(size) + ':');
        const auto data = input.read(size);
        if (data.size() != size || !input.atEnd())
            return Inspection::failure("read", file);
        if (file == "service.bat") {
            result.version = flowsealVersion(data);
            manager = compatibleManager(data) && result.executable == "bin/winws2.exe";
        } else if (file == "bin/WinDivert.dll") {
            result.driverDigest = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
        } else if (manager && file.endsWith(".bat", Qt::CaseInsensitive)
                   && !Flowseal::strategyArguments(data).isEmpty()) {
            result.compatibleStrategies << file;
        }
        hash.addData(data);
    }
    result.fingerprint = QString::fromLatin1(hash.result().toHex());
    return result;
}
