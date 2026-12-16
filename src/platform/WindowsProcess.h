#pragma once

#include "core/ProcessController.h"

class WindowsProcess final : public Run::Backend
{
public:
    Run::State probe() const override;
    Run::State run(const Run::Target &target, const std::atomic_bool &stop,
                   const std::function<void()> &ready) override;
};
