#pragma once

#include "updates/DriverTrust.h"

// Root is the system Program Files known folder, never the selected release.
class ProtectedDriverCache final : public DriverCache
{
public:
    explicit ProtectedDriverCache(const QString &root) : m_root(root) {}
    QByteArray read(const QString &version) const override;
    bool save(const QString &version, const QByteArray &digest) override;

private:
    QString path(const QString &version, bool create) const;
    const QString m_root;
};
