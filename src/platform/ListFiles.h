#pragma once

#include <QString>
#include <optional>

namespace ListFiles {
constexpr int limit = 8 * 1024 * 1024;
using Snapshot = std::optional<QByteArray>; // missing and empty are distinct

QString read(const QString &path, Snapshot &data, int maxBytes = limit);
QString replacePackageFile(const QString &path, const Snapshot &expected, const Snapshot &replacement);
QString save(const QString &path, const Snapshot &expected, const QByteArray &bytes);
QString removeFlag(const QString &path, const Snapshot &expected);
QString exportNew(const QString &path, const QByteArray &bytes);
} // namespace ListFiles
