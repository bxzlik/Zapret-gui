#include "ServiceFolder.h"

#include <QDir>
#include <QScopeGuard>
#include <qt_windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <memory>

namespace Service {
namespace {
// Writable files require confirmation. An incomplete inspection or redirection
// must still fail, even after another entry was found to be writable.
bool inspectEntry(const QString &path, bool &writable)
{
    auto name = QDir::toNativeSeparators(path).toStdWString();
    const auto attributes = GetFileAttributesW(name.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return false;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PSID owner = nullptr;
    PACL acl = nullptr;
    if (GetNamedSecurityInfoW(name.data(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
                              &owner, nullptr, &acl, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    const auto cleanup = qScopeGuard([&] { LocalFree(descriptor); });
    static const std::unique_ptr<void, decltype(&LocalFree)> installer([] {
        PSID sid = nullptr;
        ConvertStringSidToSidW(L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464", &sid);
        return sid;
    }(), LocalFree);
    const auto trusted = [](PSID sid) {
        return sid && (IsWellKnownSid(sid, WinLocalSystemSid) || IsWellKnownSid(sid, WinBuiltinAdministratorsSid)
                       || (installer && EqualSid(sid, installer.get())));
    };
    if (!owner || !acl)
        return false;
    if (!trusted(owner))
        writable = true;
    for (DWORD i = 0; i < acl->AceCount; ++i) {
        void *ptr = nullptr;
        if (!GetAce(acl, i, &ptr))
            return false;
        const auto ace = static_cast<ACCESS_ALLOWED_ACE *>(ptr);
        if (ace->Header.AceFlags & INHERIT_ONLY_ACE || ace->Header.AceType == ACCESS_DENIED_ACE_TYPE)
            continue;
        constexpr DWORD writes = GENERIC_WRITE | GENERIC_ALL | DELETE | WRITE_DAC | WRITE_OWNER
            | FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_DELETE_CHILD | FILE_WRITE_ATTRIBUTES | FILE_WRITE_EA;
        if (ace->Header.AceType != ACCESS_ALLOWED_ACE_TYPE)
            return false;
        if ((ace->Mask & writes) && !trusted(&ace->SidStart))
            writable = true;
    }
    return true;
}

} // namespace

FolderAccess inspectPath(const QString &folder)
{
    bool writable = false;
    const auto path = QDir::fromNativeSeparators(folder);
    if (path.size() <= 3 || path.mid(1, 2) != ":/" || path.mid(3).contains(':') || QDir::cleanPath(path) != path)
        return FolderAccess::Invalid;
    if (GetDriveTypeW(QDir::toNativeSeparators(path.left(3)).toStdWString().c_str()) != DRIVE_FIXED)
        return FolderAccess::Invalid;
    for (auto parent = path; parent.size() > 3; parent = parent.left(parent.lastIndexOf('/'))) {
        if (!inspectEntry(parent, writable))
            return FolderAccess::Invalid;
    }
    return writable ? FolderAccess::Writable : FolderAccess::Protected;
}

FolderAccess inspectTree(const QString &folder)
{
    const auto access = inspectPath(folder);
    if (access == FolderAccess::Invalid)
        return access;
    bool writable = access == FolderAccess::Writable;
    QStringList dirs{QDir::fromNativeSeparators(folder)};
    int budget = 8192;
    while (!dirs.isEmpty()) {
        const auto dir = dirs.takeLast();
        WIN32_FIND_DATAW entry;
        const auto glob = QDir::toNativeSeparators(dir + "/*").toStdWString();
        const auto search = FindFirstFileW(glob.c_str(), &entry);
        if (search == INVALID_HANDLE_VALUE)
            return FolderAccess::Invalid;
        const auto close = qScopeGuard([&] { FindClose(search); });
        do {
            const auto name = QString::fromWCharArray(entry.cFileName);
            if (name == "." || name == "..")
                continue;
            const auto file = dir + "/" + name;
            if (--budget < 0 || !inspectEntry(file, writable))
                return FolderAccess::Invalid;
            if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                dirs.append(file);
        } while (FindNextFileW(search, &entry));
        if (GetLastError() != ERROR_NO_MORE_FILES)
            return FolderAccess::Invalid;
    }
    return writable ? FolderAccess::Writable : FolderAccess::Protected;
}
} // namespace Service
