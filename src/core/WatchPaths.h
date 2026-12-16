#pragma once

#include <QFileSystemWatcher>

// Keep directory watches alive across atomic file replacements. Tearing down
// a watch during pending Windows notifications can invalidate a wait handle.
inline void watchPaths(QFileSystemWatcher &watcher, QStringList wanted)
{
    const auto existing = watcher.files() + watcher.directories();
    for (const auto &path : existing)
        if (!wanted.removeAll(path))
            watcher.removePath(path);
    if (!wanted.isEmpty())
        watcher.addPaths(wanted);
}
