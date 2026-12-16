#pragma once

#include "core/ServiceController.h"

class WindowsService final : public Service::Backend
{
public:
    Service::Snapshot inspect() const override;
    QString apply(const Service::Request &request) override;
};
