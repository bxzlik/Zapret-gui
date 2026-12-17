#include "ListFiles.h"

#include <QDir>
#include <QUuid>
#include <qt_windows.h>
#include <vector>

namespace ListFiles {
namespace {
struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    Handle() = default;
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
    ~Handle() { close(); }
    void close()
    {
        if (value != INVALID_HANDLE_VALUE)
            CloseHandle(value);
        value = INVALID_HANDLE_VALUE;
    }
};

LPCWSTR wide(const QString &s)
{
    return reinterpret_cast<LPCWSTR>(s.utf16());
}

// The GUI runs elevated. Pin each directory without delete sharing and never
// traverse a reparse point, including in ancestors of the chosen release.
struct Path {
    QString name;
    std::vector<HANDLE> parents;

    ~Path()
    {
        for (auto handle : parents)
            CloseHandle(handle);
    }

    bool open(const QString &path, bool createDirs = false)
    {
        const auto clean = QDir::fromNativeSeparators(path);
        if (clean.size() < 4 || clean.mid(1, 2) != ":/" || !clean.front().isLetter()
            || clean.mid(3).contains(':') || GetDriveTypeW(wide(QDir::toNativeSeparators(clean.left(3)))) == DRIVE_REMOTE)
            return false;
        name = "\\\\?\\" + clean.left(2);
        const auto parts = clean.mid(3).split('/');
        for (int i = 0; i < parts.size(); ++i) {
            const auto &part = parts[i];
            if (part.isEmpty() || part.endsWith('.') || part.endsWith(' ') || part.contains(QChar::Null))
                return false;
            name += "\\" + part;
            if (i == parts.size() - 1)
                break;
            if (createDirs && !CreateDirectoryW(wide(name), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
                return false;
            auto h = CreateFileW(wide(name), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            if (h == INVALID_HANDLE_VALUE)
                return false;
            parents.push_back(h);
            BY_HANDLE_FILE_INFORMATION info{};
            if (!GetFileInformationByHandle(h, &info) || !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                || info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
                return false;
        }
        return true;
    }
};

QString load(const QString &name, Snapshot &result, Handle &file, bool replacing = false, int maxBytes = limit)
{
    result.reset();
    // A watcher or another reader may still hold the previous file briefly.
    // Wait only on sharing violations, before reading and comparing the snapshot.
    for (int attempt = 0; ; ++attempt) {
        file.value = CreateFileW(wide(name), GENERIC_READ | (replacing ? DELETE : 0), FILE_SHARE_READ,
                                 nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file.value != INVALID_HANDLE_VALUE)
            break;
        const auto error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION || attempt == 4)
            return error == ERROR_FILE_NOT_FOUND ? "" : (replacing ? "write" : "read");
        Sleep(20 << attempt);
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (!GetFileInformationByHandle(file.value, &info) || info.nNumberOfLinks != 1
        || info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return "unsafe";
    if (replacing && info.dwFileAttributes & FILE_ATTRIBUTE_READONLY)
        return "write";
    if (info.nFileSizeHigh || info.nFileSizeLow > DWORD(maxBytes))
        return "limit";
    QByteArray bytes(info.nFileSizeLow, Qt::Uninitialized);
    DWORD count = 0;
    if (!ReadFile(file.value, bytes.data(), info.nFileSizeLow, &count, nullptr) || count != info.nFileSizeLow)
        return "read";
    result = bytes;
    return {};
}

// Stage in the same directory. Rename the open handle so no one can swap
// the temporary file. There is deliberately no in-place write fallback.
struct Staged {
    Handle file;
    bool committed = false;

    ~Staged()
    {
        if (!committed && file.value != INVALID_HANDLE_VALUE) {
            FILE_DISPOSITION_INFO discard{TRUE};
            SetFileInformationByHandle(file.value, FileDispositionInfo, &discard, sizeof(discard));
        }
    }

    bool write(const QString &name, const QByteArray &bytes)
    {
        const auto temp = name + "." + QUuid::createUuid().toString(QUuid::Id128) + ".tmp";
        file.value = CreateFileW(wide(temp), GENERIC_WRITE | DELETE, 0, nullptr,
                                 CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD count = 0;
        return file.value != INVALID_HANDLE_VALUE
            && WriteFile(file.value, bytes.constData(), DWORD(bytes.size()), &count, nullptr)
            && count == bytes.size() && FlushFileBuffers(file.value);
    }

    bool commit(const QString &name, const Snapshot &expected)
    {
        const DWORD length = DWORD(name.size() * sizeof(wchar_t));
        QByteArray storage(sizeof(FILE_RENAME_INFO) + length, '\0');
        auto *rename = reinterpret_cast<FILE_RENAME_INFO *>(storage.data());
        rename->ReplaceIfExists = expected.has_value();
        rename->FileNameLength = length;
        memcpy(rename->FileName, wide(name), length);
        for (int attempt = 0; ; ++attempt) {
            committed = SetFileInformationByHandle(file.value, FileRenameInfo, rename, DWORD(storage.size()));
            if (committed)
                return true;
            const auto error = GetLastError();
            if (!expected || attempt == 4 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED))
                return false;
            // A short-lived reader can race the final rename. Never retry
            // over a file that has changed while we were waiting.
            Sleep(20 << attempt);
            Handle check;
            Snapshot current;
            if (!load(name, current, check, true).isEmpty() || current != expected)
                return false;
        }
    }
};
} // namespace

QString read(const QString &path, Snapshot &data, int maxBytes)
{
    Path target;
    Handle file;
    return target.open(path) ? load(target.name, data, file, false, maxBytes) : "unsafe";
}

// Only used for a file in a verified portable package. The old ZIP is
// the backup. An unexpected local file must never be replaced or removed.
QString replacePackageFile(const QString &path, const Snapshot &expected, const Snapshot &replacement)
{
    Path target;
    if (!target.open(path, replacement.has_value()))
        return "unsafe";
    Handle file;
    Snapshot current;
    if (auto error = load(target.name, current, file, true, 128 * 1024 * 1024); !error.isEmpty())
        return error;
    if (current != expected)
        return "conflict";
    if (!replacement) {
        FILE_DISPOSITION_INFO discard{TRUE};
        return current && SetFileInformationByHandle(file.value, FileDispositionInfo, &discard, sizeof(discard))
            ? "" : "write";
    }
    Staged next;
    if (!next.write(target.name, *replacement))
        return "write";
    file.close();
    return next.commit(target.name, current) ? "" : "write";
}

QString save(const QString &path, const Snapshot &expected, const QByteArray &bytes)
{
    if (bytes.size() > limit)
        return "limit";
    Path target;
    if (!target.open(path))
        return "unsafe";
    Staged next;
    if (!next.write(target.name, bytes))
        return "write";
    Snapshot current;
    Handle original;
    if (auto error = load(target.name, current, original, true); !error.isEmpty())
        return error;
    if (current != expected)
        return "conflict";
    if (current) {
        const QString backup = target.name + ".zapretgui.bak";
        Handle previous;
        Snapshot old;
        Staged copy;
        if (!load(backup, old, previous, true).isEmpty() || !copy.write(backup, *current))
            return "backup";
        previous.close();
        if (!copy.commit(backup, old))
            return "backup";
    }
    // Keep writers and renames out until the backup is complete. Windows
    // requires the destination handle to be closed for FileRenameInfo.
    original.close();
    if (!next.commit(target.name, current))
        return "write";
    return {};
}

QString removeFlag(const QString &path, const Snapshot &expected)
{
    Path target;
    if (!expected || !path.endsWith("/utils/check_updates.enabled") || !target.open(path))
        return "unsafe";
    Handle flag;
    Snapshot current;
    if (auto error = load(target.name, current, flag, true); !error.isEmpty())
        return error;
    if (current != expected)
        return "conflict";
    FILE_DISPOSITION_INFO discard{TRUE};
    return SetFileInformationByHandle(flag.value, FileDispositionInfo, &discard, sizeof(discard)) ? "" : "write";
}

QString exportNew(const QString &path, const QByteArray &bytes)
{
    Path target;
    if (!path.endsWith(".txt", Qt::CaseInsensitive) || !target.open(path))
        return "unsafe";
    Staged copy;
    if (!copy.write(target.name, bytes) || !copy.commit(target.name, std::nullopt))
        return "exportFailed";
    return {};
}
} // namespace ListFiles
