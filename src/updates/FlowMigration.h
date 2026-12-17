#pragma once

#include "zapret/Inspection.h"
#include "platform/ListFiles.h"
#include <QMap>

struct FlowMigration
{
    QString source;
    QMap<QString, ListFiles::Snapshot> inputs;
    QString prepare(const Inspection &installed, const Inspection &baseline, const Inspection &target,
                    const QString &strategy, const std::atomic_bool &cancelled);
    bool unchanged() const;
};
