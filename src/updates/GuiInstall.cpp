#include "GuiInstall.h"
#include "platform/ListFiles.h"
#include <QDirIterator>
#include <QSet>

namespace GuiInstall {
namespace {
QStringList contents(const QString &dir)
{
    QDirIterator entries(dir, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    QStringList names;
    while (entries.hasNext())
        names.append(QDir(dir).relativeFilePath(entries.next()));
    return names;
}

bool valid(const QString &folder)
{
    for (const auto *name : {"ZapretGUI.exe", "ZapretStartup.exe", "ZapretUpdate.exe", "Qt6Core.dll", "Qt6Network.dll"})
        if (QFileInfo(folder + "/" + name).size() <= 0)
            return false;
    return packageKind(folder) == "portable";
}
} // namespace

QString prepare(const Packages &packages, const QString &kind, const QString &job, const std::atomic_bool &cancel)
{
    for (auto *p : {&packages.previous, &packages.current}) {
        if (cancel)
            return "cancelled";
        const auto path = job + (p == &packages.previous ? "/old" : "/next");
        if (kind == "portable") {
            if (!QDir().mkdir(path))
                return "write";
            const auto error = p->release.extract(p->bytes, path, cancel, true);
            if (!error.isEmpty())
                return error;
            if (!valid(path + "/ZapretGUI"))
                return "package";
        } else {
            if ((kind != "msi" && kind != "exe") || !p->release.verified(p->bytes))
                return "package";
            QFile file(path + "." + kind);
            if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)
                || file.write(p->bytes) != p->bytes.size() || !file.flush())
                return "write";
        }
    }
    return {};
}

QString replacePortable(const QString &app, const QString &before, const QString &after)
{
    if (!valid(before) || !valid(after) || packageKind(app) != "portable")
        return "package";
    const auto old = contents(before), next = contents(after);
    const QSet<QString> a(old.begin(), old.end()), b(next.begin(), next.end());
    auto names = (a | b).values();
    names.sort();
    QStringList changed;
    auto change = [&](const QString &name, bool reverse) -> QString {
        ListFiles::Snapshot left, right;
        const auto read = [&](const QString &root, ListFiles::Snapshot &bytes) {
            return ListFiles::read(root + "/" + name, bytes, 128 * 1024 * 1024).isEmpty() && bytes;
        };
        if ((a.contains(name) && !read(before, left)) || (b.contains(name) && !read(after, right)))
            return "read";
        if (left == right) {
            ListFiles::Snapshot current;
            return read(app, current) && current == left ? "" : "conflict";
        }
        if (reverse)
            left.swap(right);
        const auto error = ListFiles::replacePackageFile(app + "/" + name, left, right);
        if (!reverse && error.isEmpty())
            changed.prepend(name);
        return error;
    };
    for (const auto &name : names) {
        if (const auto error = change(name, false); !error.isEmpty()) {
            bool restored = true;
            for (const auto &done : changed)
                if (!change(done, true).isEmpty())
                    restored = false;
            return restored ? error : "restoreFailed";
        }
    }
    return {};
}

QString apply(const QString &kind, const QString &app, const QString &job,
              const std::function<bool(const QString &, const QString &)> &runInstaller,
              const std::function<bool(const QString &)> &start, const Packages &packages)
{
    const auto old = job + "/old", next = job + "/next";
    auto install = [&](bool reverse) -> QString {
        if (kind == "portable")
            return replacePortable(app, (reverse ? next : old) + "/ZapretGUI", (reverse ? old : next) + "/ZapretGUI");
        const auto path = (reverse ? old : next) + "." + kind;
        QFile file(path);
        const auto &release = reverse ? packages.previous.release : packages.current.release;
        if (!file.open(QIODevice::ReadOnly) || !release.verified(file.read(release.size + 1)))
            return "hash";
        file.close();
        return runInstaller(kind, path) ? "" : "installer";
    };
    const auto error = install(false);
    if (error.isEmpty() && start(packages.current.release.version))
        return {};
    if (error == "restoreFailed")
        return error;
    if ((error.isEmpty() || error == "installer") && !install(true).isEmpty())
        return "restoreFailed";
    return start(packages.previous.release.version) ? "restored" : "restoreFailed";
}
} // namespace GuiInstall
