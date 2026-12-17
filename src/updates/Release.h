#pragma once

#include "zapret/Inspection.h"
#include <QUrl>

struct Release
{
    static constexpr int maxSize = 32 * 1024 * 1024;
    static constexpr int maxGuiSize = 192 * 1024 * 1024;
    QUrl url;
    QString notes;
    QString version;
    QByteArray digest;
    qint64 size = 0;
    QString error;

    static Release parse(const QByteArray &json, const QString &kind = {});
    bool verified(const QByteArray &bytes) const;
    QString extract(const QByteArray &data, const QString &folder, const std::atomic_bool &cancelled,
                    bool portable = false) const;
    QByteArray verifiedDriver(const QByteArray &data) const;
    Inspection unpack(const QByteArray &data, const QString &base, const std::atomic_bool &cancelled) const;
};
