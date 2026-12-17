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
    if (request.driverMismatch)
        return false;
    const auto library = QDir(folder).filePath("bin/WinDivert.dll");
    if (access == FolderAccess::Protected)
        return probe.installed(library);

    // Only the official digest selected for this connection authorizes a
    // copy. Never load from a writable path or contact GitHub at shutdown.
    if (request.trustedDriver.size() != 32)
        return false;
    QFile source(library);
    if (!source.open(QIODevice::ReadOnly))
        return false;
    const auto size = source.size();
    if (size <= 0 || size > 8 * 1024 * 1024)
        return false;
    const auto bytes = source.read(size);
    if (bytes.size() != size || !source.atEnd()
        || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256) != request.trustedDriver)
        return false;
    return probe.copy(bytes);
}
} // namespace Service
