#pragma once

#include "core/ServiceController.h"

class WindowsService final : public Service::Backend
{
public:
    Service::Snapshot inspect() const override;
    QString perform(const Service::Request &request) override;

private:
    QString apply(const Service::Request &request) override;
};
