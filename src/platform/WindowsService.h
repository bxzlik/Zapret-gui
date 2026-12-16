#pragma once

#include "core/ServiceController.h"

class WindowsService final : public Service::Backend
{
public:
    Service::Snapshot inspect() const override;
    QString perform(Service::Request &request) override;

private:
    Service::FolderAccess folderAccess(const QString &folder) const override;
    QString apply(const Service::Request &request) override;
};
