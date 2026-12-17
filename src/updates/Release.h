#pragma once

#include "zapret/Inspection.h"
#include <QUrl>

struct Release
{
    static constexpr int maxSize = 32 * 1024 * 1024;
    QUrl url;
    QString version;
    QByteArray digest;
    qint64 size = 0;
    QString error;

    static Release parse(const QByteArray &json);
    QByteArray verifiedDriver(const QByteArray &data) const;
    Inspection unpack(const QByteArray &data, const QString &base, const std::atomic_bool &cancelled) const;
};
