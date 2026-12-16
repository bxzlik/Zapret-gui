#include <windows.h>
#include <shellapi.h>
#include <string>

// This small, non-elevated logon entry leaves the normal UAC decision to Windows.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!length || length >= ARRAYSIZE(path))
        return 1;
    const std::wstring file(path, length);
    const auto dir = file.substr(0, file.find_last_of(L'\\'));
    const auto gui = dir + L"\\ZapretGUI.exe";
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.lpVerb = L"runas";
    info.lpFile = gui.c_str();
    info.lpDirectory = dir.c_str();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info) ? 0 : 1;
}
