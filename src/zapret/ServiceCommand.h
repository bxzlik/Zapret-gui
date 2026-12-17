#pragma once

#include <QString>

namespace Run { struct Target; }

namespace Flowseal {
bool matchesDriver(const QString &folder, QString path);
QString strategyArguments(const QByteArray &bat);
QString servicePrefix(const QString &folder);
QString serviceCommand(const Run::Target &target, const QString &fingerprint, QString &command);
QString initializeLists(const QString &folder);
} // namespace Flowseal
