#pragma once

#include <QTemporaryDir>
#include <QStringList>
#include <atomic>
#include <memory>

struct Inspection
{
    QString folder;
    QString version;
    QString executable;
    QStringList strategies;
    QString fingerprint;
    QByteArray driverDigest;
    QByteArray officialDigest;
    QStringList compatibleStrategies;
    bool compatible() const { return error.isEmpty() && !compatibleStrategies.isEmpty(); }
    QString error;
    QString detail;
    std::shared_ptr<QTemporaryDir> staging;

    static Inspection failure(const QString &code, const QString &detail = {});
};

bool releaseVersion(const QString &version);
bool compatibleManager(const QByteArray &script);
QString flowsealVersion(const QByteArray &script);
Inspection inspectFolder(const QString &path, const std::atomic_bool &cancelled);
