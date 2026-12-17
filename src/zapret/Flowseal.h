#pragma once

#include "platform/ListFiles.h"
#include <QVariantMap>

namespace Flowseal {
bool validPorts(QString value);
struct Settings {
    QString root;
    QString error;
    QVariantMap values;
    QMap<QString, ListFiles::Snapshot> files;
    QMap<QString, QByteArray> candidates;

    static Settings read(const QString &folder);
    QString change(const QString &key, int index, const QString &tcp = {}, const QString &udp = {}) const;
    QString verify() const;
};

struct Preview {
    QString kind;
    QString path;
    ListFiles::Snapshot original;
    QByteArray replacement;
    QStringList lines;
    int count = 0;
    int skipped = 0;

    QString prepareIPSet(const Settings &settings, const QByteArray &download);
    QString prepareHosts(const QString &hostsPath, const QByteArray &download, bool restore);
    QString apply() const;
};

QString checkVersion(const QByteArray &download, const QString &installed, QString &version);
} // namespace Flowseal
