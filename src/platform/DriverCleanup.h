#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

namespace Service {
struct Request;

// Only a protected path or verified bytes can reach the respective probe.
struct DriverProbe {
    std::function<bool(const QString &)> installed;
    std::function<bool(const QByteArray &)> copy;
};

bool canRemoveDriver(const Request &request, const QString &driverPath, bool running, const DriverProbe &probe);
} // namespace Service
