#pragma once

#include "zapret/StrategyTests.h"

class WindowsDiagnostics final : public Diagnostics::Backend
{
public:
    Diagnostics::System inspect() const override;
    QByteArray suite(const std::atomic_bool &cancel) const override;
    Diagnostics::Outcome check(const Diagnostics::Check &check, const std::atomic_bool &cancel) const override;
};
