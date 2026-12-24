#pragma once
#include <Windows.h>
#include <dwmapi.h>

#pragma comment(lib, "dwmapi.lib")

namespace WindowMode
{
    inline constexpr bool OpaqueBackground(bool fuser, bool blackBackground)
    {
        return fuser || blackBackground;
    }

    inline DWORD ExtendedStyle(bool opaque, bool menuOpen)
    {
        DWORD style = WS_EX_APPWINDOW;
        if (!opaque)
            style |= WS_EX_TOPMOST | WS_EX_LAYERED;
        if (!menuOpen)
            style |= WS_EX_NOACTIVATE | (opaque ? 0 : WS_EX_TRANSPARENT);
        return style;
    }

    inline bool IsApplication(HWND window)
    {
        if (!window || !IsWindowVisible(window) || IsIconic(window) ||
            window == GetDesktopWindow() || window == GetShellWindow())
            return false;
        wchar_t name[64]{};
        GetClassNameW(window, name, 64);
        return lstrcmpW(name, L"WorkerW") != 0 && lstrcmpW(name, L"Progman") != 0 &&
               lstrcmpW(name, L"Shell_TrayWnd") != 0 && lstrcmpW(name, L"Shell_SecondaryTrayWnd") != 0;
    }

    inline bool Apply(HWND window, bool opaque, bool menuOpen, HWND foreground = GetForegroundWindow())
    {
        const LONG_PTR oldStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
        const bool wasTopmost = (oldStyle & WS_EX_TOPMOST) != 0;
        const LONG_PTR desired = ExtendedStyle(opaque, menuOpen);
        SetLastError(0);
        if (!SetWindowLongPtrW(window, GWL_EXSTYLE, desired) && GetLastError() != 0)
            return false;

        if (!opaque && !SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA))
            return false;
        const MARGINS margins = opaque ? MARGINS{0, 0, 0, 0} : MARGINS{-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(window, &margins);

        UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED;
        if (wasTopmost == !opaque)
            flags |= SWP_NOZORDER;
        if (!SetWindowPos(window, opaque ? HWND_NOTOPMOST : HWND_TOPMOST, 0, 0, 0, 0, flags))
            return false;

        if (opaque && wasTopmost && foreground != window && IsApplication(foreground) &&
            !(GetWindowLongPtrW(foreground, GWL_EXSTYLE) & WS_EX_TOPMOST))
            return SetWindowPos(window, foreground, 0, 0, 0, 0,
                                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE) != FALSE;
        return true;
    }
}
