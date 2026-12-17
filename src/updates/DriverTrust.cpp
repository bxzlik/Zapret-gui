#include "DriverTrust.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>

DriverTrust::DriverTrust(DriverCache *cache) : m_cache(cache)
{
    connect(&m_download, &ReleaseDownload::finished, this, [this](const Release &release, const QByteArray &zip) {
        if (!release.error.isEmpty() || release.version != m_version)
            return setStatus(m_knownMismatch ? "driverMismatch" : "driverUnverified");
        auto *worker = new QFutureWatcher<QByteArray>(this);
        connect(worker, &QFutureWatcher<QByteArray>::finished, this, [this, worker, generation = m_generation] {
            worker->deleteLater();
            if (generation == m_generation)
                accept(worker->result());
        });
        worker->setFuture(QtConcurrent::run([release, zip] { return release.verifiedDriver(zip); }));
    });
}

void DriverTrust::setStatus(const QString &status)
{
    m_status = status;
    emit changed();
}

void DriverTrust::accept(const QByteArray &official)
{
    if (official.size() != 32)
        return setStatus(m_knownMismatch ? "driverMismatch" : "driverUnverified");
    m_knownMismatch = official != m_local;
    if (m_knownMismatch)
        return setStatus("driverMismatch");
    m_verified = official;
    setStatus(m_cache && !m_cache->save(m_version, official) ? "driverSession" : "");
}

void DriverTrust::select(const Inspection &release, bool retry)
{
    const bool valid = release.compatible() && releaseVersion(release.version) && release.driverDigest.size() == 32;
    if (valid && release.version == m_version && release.driverDigest == m_local
        && release.officialDigest.isEmpty() && (!retry || m_status == "driverChecking" || m_status.isEmpty()))
        return;
    if (!valid || release.version != m_version || release.driverDigest != m_local)
        m_knownMismatch = false;
    ++m_generation;
    m_download.cancel();
    m_verified.clear();
    m_version = valid ? release.version : QString();
    m_local = valid ? release.driverDigest : QByteArray();
    if (!valid)
        return setStatus({});
    if (!release.officialDigest.isEmpty())
        return accept(release.officialDigest);
    const auto cached = m_cache ? m_cache->read(m_version) : QByteArray();
    if (cached == m_local) {
        m_knownMismatch = false;
        m_verified = m_local;
        return setStatus({});
    }
    // Preserve offline support for the previously bundled trust anchor.
    if (cached.isEmpty() && m_version == "2.0.0"
        && m_local.toHex() == "16abd6a029e65557c6a309bea7b13bf81fff4e193567582e1cddbf6719f323e0") {
        m_verified = m_local;
        return setStatus({});
    }
    if (!m_cache)
        return setStatus({});
    // Recheck a changed release online, but never downgrade a known mismatch
    // to "unverified" just because the lookup failed.
    m_knownMismatch |= cached.size() == 32 || m_version == "2.0.0";
    setStatus("driverChecking");
    m_download.start(m_version);
}
