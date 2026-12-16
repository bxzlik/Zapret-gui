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
    QString error;
    QString detail;
    std::shared_ptr<QTemporaryDir> staging;

    static Inspection failure(const QString &code, const QString &detail = {});
};

Inspection inspectFolder(const QString &path, const std::atomic_bool &cancelled);
