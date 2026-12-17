#pragma once

#include "ReleaseDownload.h"

struct DriverCache {
    virtual ~DriverCache() = default;
    virtual QByteArray read(const QString &version) const = 0;
    virtual bool save(const QString &version, const QByteArray &digest) = 0;
};

class DriverTrust final : public QObject
{
    Q_OBJECT
public:
    explicit DriverTrust(DriverCache *cache);
    void select(const Inspection &release, bool retry);
    QString status() const { return m_status; }
    QByteArray digest() const { return m_verified; }

signals:
    void changed();

private:
    void accept(const QByteArray &official);
    void setStatus(const QString &status);
    DriverCache *m_cache;
    ReleaseDownload m_download;
    quint64 m_generation = 0;
    QString m_version, m_status;
    QByteArray m_local, m_verified;
    bool m_knownMismatch = false;
};
