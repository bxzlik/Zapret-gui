#pragma once

#include "Release.h"

struct Package
{
    Release release;
    QByteArray bytes;
};

// The live archive is also the three-way merge base for an offline rollback.
struct Packages
{
    Package previous, current;
    QString folder;
    // Only directories created by this updater may be retired. Keep a
    // fingerprint of all files, including editable data and extra files.
    QString managed;
    QByteArray stamp;
    QString retired;
    QByteArray retiredStamp;
    void track(const QString &source, const Inspection &target, const Packages &last);
    void prune(const QString &root) const;
    bool save(const QString &path) const;
    static Packages read(const QString &path, bool metadataOnly = false);
};

QString packageKind(const QString &directory);
QString updateDirectory(const QString &programFiles, const QString &kind, const QString &app, bool create);
bool publishPair(const QString &pending, const QString &cache);
