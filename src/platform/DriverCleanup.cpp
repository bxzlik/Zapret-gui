#include "DriverCleanup.h"

#include "ServiceFolder.h"
#include "zapret/Inspection.h"
#include "zapret/ServiceCommand.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>

namespace Service {
bool canRemoveDriver(const Request &request, const QString &driverPath, bool running, const DriverProbe &probe)
{
    const auto &folder = request.target.folder;
    if (request.action != "remove" || request.fingerprint.isEmpty() || !Flowseal::matchesDriver(folder, driverPath))
        return false;
    const auto access = inspectTree(folder);
    if (access == FolderAccess::Invalid || inspectFolder(folder, false).fingerprint != request.fingerprint)
        return false;
    if (!running)
        return true;
    const auto library = QDir(folder).filePath("bin/WinDivert.dll");
    if (access == FolderAccess::Protected)
        return probe.installed(library);

    // Flowseal 2.0.0 x64, bin/WinDivert.dll from the SHA-256 verified release ZIP.
    // The fingerprint alone cannot establish trust on first discovery. Never
    // reopen the writable path for loading, even after verifying its contents.
    QFile source(library);
    constexpr qint64 size = 47616;
    if (!source.open(QIODevice::ReadOnly) || source.size() != size)
        return false;
    const auto bytes = source.read(size);
    if (bytes.size() != size || !source.atEnd()
        || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()
            != "16abd6a029e65557c6a309bea7b13bf81fff4e193567582e1cddbf6719f323e0")
        return false;
    return probe.copy(bytes);
}
} // namespace Service
