#include "ProtectedDriverCache.h"
#include "ServiceFolder.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>

using Service::FolderAccess;
using Service::inspectPath;

QString ProtectedDriverCache::path(const QString &version, bool create) const
{
    if (!releaseVersion(version) || inspectPath(m_root) != FolderAccess::Protected)
        return {};
    auto dir = m_root;
    for (const auto *part : {"ZapretGUI", "verified"}) {
        const auto next = dir + "/" + part;
        if (create && !QFileInfo::exists(next))
            QDir(dir).mkdir(part);
        if (inspectPath(next) != FolderAccess::Protected || !QFileInfo(next).isDir())
            return {};
        dir = next;
    }
    return dir + "/windivert-" + version + ".sha256";
}

QByteArray ProtectedDriverCache::read(const QString &version) const
{
    const auto name = path(version, false);
    if (name.isEmpty() || inspectPath(name) != FolderAccess::Protected)
        return {};
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto hex = file.read(65);
    const auto hash = QByteArray::fromHex(hex);
    return hex.size() == 64 && file.atEnd() && hash.toHex() == hex ? hash : QByteArray();
}

bool ProtectedDriverCache::save(const QString &version, const QByteArray &digest)
{
    if (digest.size() != 32)
        return false;
    const auto name = path(version, true);
    if (name.isEmpty() || (QFileInfo::exists(name) && inspectPath(name) != FolderAccess::Protected))
        return false;
    QSaveFile file(name);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.write(digest.toHex()) == 64
        && file.commit() && read(version) == digest;
}
