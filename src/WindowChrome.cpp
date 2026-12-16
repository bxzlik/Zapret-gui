#include "WindowChrome.h"

#include <QGuiApplication>
#include <qt_windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>

namespace {
// Numeric values keep builds with the Windows 10 SDK working.
constexpr DWORD cornerPreference = 33; // DWMWA_WINDOW_CORNER_PREFERENCE
constexpr DWORD borderColor = 34;      // DWMWA_BORDER_COLOR
constexpr DWORD roundCorners = 2;      // DWMWCP_ROUND
constexpr COLORREF noBorder = 0xfffffffe;

void updateRegion(HWND hwnd)
{
    if (IsIconic(hwnd))
        return;
    if (IsZoomed(hwnd)) {
        SetWindowRgn(hwnd, nullptr, TRUE);
        return;
    }
    RECT rect{};
    GetWindowRect(hwnd, &rect);
    const int diameter = MulDiv(16, GetDpiForWindow(hwnd), 96);
    HRGN region = CreateRoundRectRgn(0, 0, rect.right - rect.left + 1,
                                    rect.bottom - rect.top + 1, diameter, diameter);
    // Ownership passes to the system only on success.
    if (region && !SetWindowRgn(hwnd, region, TRUE))
        DeleteObject(region);
}

void fitWorkArea(RECT &rect)
{
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info))
        return;
    IntersectRect(&rect, &rect, &info.rcWork);
    // Leave one physical pixel for revealing a hidden taskbar on this monitor.
    APPBARDATA bar{sizeof(bar)};
    if (!(SHAppBarMessage(ABM_GETSTATE, &bar) & ABS_AUTOHIDE))
        return;
    for (UINT edge : {ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM}) {
        bar.rc = info.rcMonitor;
        bar.uEdge = edge;
        if (!SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar))
            continue;
        switch (edge) {
        case ABE_LEFT:   ++rect.left; break;
        case ABE_TOP:    ++rect.top; break;
        case ABE_RIGHT:  --rect.right; break;
        case ABE_BOTTOM: --rect.bottom; break;
        }
        break;
    }
}

int hitTest(HWND hwnd, LPARAM position)
{
    if (IsZoomed(hwnd))
        return HTCLIENT;
    POINT p{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
    ScreenToClient(hwnd, &p);
    RECT rect{};
    GetClientRect(hwnd, &rect);
    const int edge = MulDiv(5, GetDpiForWindow(hwnd), 96);
    const bool left = p.x < edge, right = p.x >= rect.right - edge;
    if (p.y < edge)
        return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
    if (p.y >= rect.bottom - edge)
        return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
    return left ? HTLEFT : right ? HTRIGHT : HTCLIENT;
}
} // namespace

void WindowChrome::attach(QWindow *window)
{
    m_window = window;
    if (QGuiApplication::platformName() != "windows")
        return;
    m_id = window->winId();
    const auto hwnd = reinterpret_cast<HWND>(m_id);
    qApp->installNativeEventFilter(this);

    // Keep Windows' normal resizing and maximize behavior, with QML in the whole client area.
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE) & ~LONG_PTR(WS_POPUP);
    SetWindowLongPtrW(hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
    m_useRegion = FAILED(DwmSetWindowAttribute(hwnd, cornerPreference, &roundCorners, sizeof(roundCorners)));
    DwmSetWindowAttribute(hwnd, borderColor, &noBorder, sizeof(noBorder));
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE
                 | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    if (m_useRegion)
        updateRegion(hwnd);
}

WindowChrome::~WindowChrome()
{
    qApp->removeNativeEventFilter(this);
}

void WindowChrome::toggleMaximize()
{
    // Frameless Qt windows can fill the work area without entering the native zoomed state.
    if (m_id) {
        const auto hwnd = reinterpret_cast<HWND>(m_id);
        ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    } else if (m_window->visibility() == QWindow::Maximized) {
        m_window->showNormal();
    } else {
        m_window->showMaximized();
    }
}

void WindowChrome::minimize()
{
    if (m_id)
        ShowWindow(reinterpret_cast<HWND>(m_id), SW_MINIMIZE);
    else
        m_window->showMinimized();
}

bool WindowChrome::nativeEventFilter(const QByteArray &type, void *message, qintptr *result)
{
    if (type != "windows_generic_MSG" || !m_id)
        return false;
    const auto *msg = static_cast<MSG *>(message);
    if (msg->hwnd != reinterpret_cast<HWND>(m_id))
        return false;
    switch (msg->message) {
    case WM_NCCALCSIZE:
        if (!msg->wParam || !result)
            break;
        if (IsZoomed(msg->hwnd))
            fitWorkArea(reinterpret_cast<NCCALCSIZE_PARAMS *>(msg->lParam)->rgrc[0]);
        *result = 0;
        return true;
    case WM_NCHITTEST:
        if (!result)
            break;
        *result = hitTest(msg->hwnd, msg->lParam);
        return true;
    case WM_SIZE:
        if (m_useRegion)
            updateRegion(msg->hwnd);
        break;
    case WM_NCDESTROY:
        m_id = 0;
        break;
    }
    return false;
}
