#include "Packages.h"
#include "platform/ServiceFolder.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <qt_windows.h>

QString packageKind(const QString &directory)
{
    if (QFileInfo::exists(directory + "/CMakeCache.txt"))
        return "dev";
    QFile marker(directory + "/package.txt");
    if (marker.open(QIODevice::ReadOnly)) {
        const auto kind = marker.read(32).trimmed();
        if (marker.atEnd() && (kind == "portable" || kind == "exe" || kind == "msi"))
            return QString::fromLatin1(kind);
    }
    return "dev";
}

QString updateDirectory(const QString &programFiles, const QString &kind, const QString &app, bool create)
{
    using namespace Service;
    if (inspectPath(programFiles) != FolderAccess::Protected)
        return {};
    auto dir = programFiles;
    const auto id = QCryptographicHash::hash(app.toLower().toUtf8(), QCryptographicHash::Sha256).toHex().left(24);
    const QString key = kind.isEmpty() ? "flowseal" : kind + "-" + QString::fromLatin1(id);
    for (const auto &part : QStringList{"ZapretGUI", "updates", key}) {
        dir += "/" + part;
        if (create && !QFileInfo::exists(dir) && !QDir().mkdir(dir))
            return {};
        if (inspectPath(dir) != FolderAccess::Protected || !QFileInfo(dir).isDir())
            return {};
    }
    return dir;
}

bool Packages::save(const QString &path) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QJsonObject header{{"folder", folder}, {"managed", managed}, {"stamp", QString::fromLatin1(stamp.toHex())},
                       {"retired", retired}, {"retiredStamp", QString::fromLatin1(retiredStamp.toHex())}};
    for (const auto *p : {&previous, &current}) {
        const auto &r = p->release;
        if (!releaseVersion(r.version) || !r.verified(p->bytes))
            return false;
        header[p == &previous ? "previous" : "current"] = QJsonObject{
            {"version", r.version}, {"size", r.size}, {"digest", QString::fromLatin1(r.digest.toHex())}};
    }
    const auto json = QJsonDocument(header).toJson(QJsonDocument::Compact) + '\n';
    return json.size() < 8192 && file.write(json) == json.size()
        && file.write(previous.bytes) == previous.bytes.size() && file.write(current.bytes) == current.bytes.size()
        && file.commit();
}

Packages Packages::read(const QString &path, bool metadataOnly)
{
    Packages result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto header = QJsonDocument::fromJson(file.readLine(8192)).object();
    result.folder = header["folder"].toString();
    result.managed = header["managed"].toString();
    result.stamp = QByteArray::fromHex(header["stamp"].toString().toLatin1());
    result.retired = header["retired"].toString();
    result.retiredStamp = QByteArray::fromHex(header["retiredStamp"].toString().toLatin1());
    for (auto *p : {&result.previous, &result.current}) {
        const auto obj = header[p == &result.previous ? "previous" : "current"].toObject();
        auto &r = p->release;
        r.version = obj["version"].toString();
        r.size = obj["size"].toInteger();
        r.digest = QByteArray::fromHex(obj["digest"].toString().toLatin1());
        if (!releaseVersion(r.version) || r.size <= 0 || r.size > Release::maxGuiSize || r.digest.size() != 32)
            return {};
        if (metadataOnly) {
            if (!file.seek(file.pos() + r.size))
                return {};
        } else {
            p->bytes = file.read(r.size);
            if (!r.verified(p->bytes))
                return {};
        }
    }
    return file.pos() == file.size() ? result : Packages{};
}

bool publishPair(const QString &pending, const QString &cache)
{
    return MoveFileExW(QDir::toNativeSeparators(pending).toStdWString().c_str(),
                       QDir::toNativeSeparators(cache).toStdWString().c_str(),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

namespace {
QByteArray treeDigest(const QString &folder)
{
    QDirIterator entries(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                         QDirIterator::Subdirectories);
    QStringList names;
    while (entries.hasNext()) {
        const auto info = entries.nextFileInfo();
        if (info.isSymLink() || info.isJunction() || names.size() >= 8192)
            return {};
        names.append(info.filePath());
    }
    names.sort();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 budget = 256 * 1024 * 1024;
    for (const auto &name : names) {
        const auto bytes = name.toUtf8();
        hash.addData(QByteArray::number(bytes.size()) + ':' + bytes);
        if (QFileInfo(name).isDir()) {
            hash.addData(QByteArrayLiteral("dir:"));
            continue;
        }
        QFile file(name);
        if (!file.open(QIODevice::ReadOnly) || (budget -= file.size()) < 0)
            return {};
        hash.addData(QByteArray::number(file.size()) + ':');
        if (!hash.addData(&file))
            return {};
    }
    return hash.result();
}
} // namespace

void Packages::track(const QString &source, const Inspection &target, const Packages &last)
{
    folder = target.folder;
    managed = target.staging->path();
    stamp = treeDigest(managed);
    retired = last.folder == source ? last.managed : QString();
    retiredStamp = last.stamp;
}

void Packages::prune(const QString &root) const
{
    static const QRegularExpression owned("^Flowseal-[A-Za-z0-9]{6}$");
    if (retiredStamp.size() != 32 || !owned.match(QFileInfo(retired).fileName()).hasMatch()
        || QFileInfo(retired).absolutePath() != root || QDir::cleanPath(retired) != retired || retired == managed
        || Service::inspectTree(retired) != Service::FolderAccess::Protected
        || treeDigest(retired) != retiredStamp)
        return;
    QDir(retired).removeRecursively();
}
