#pragma once

#include "Packages.h"
#include <functional>

namespace GuiInstall {
QString prepare(const Packages &packages, const QString &kind, const QString &job, const std::atomic_bool &cancel);
QString replacePortable(const QString &app, const QString &before, const QString &after);
QString apply(const QString &kind, const QString &app, const QString &job,
              const std::function<bool(const QString &, const QString &)> &runInstaller,
              const std::function<bool(const QString &)> &start, const Packages &packages);
}
