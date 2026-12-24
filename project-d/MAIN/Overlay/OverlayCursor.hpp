#pragma once
#include <Windows.h>

namespace OverlayCursor
{
    inline bool hidden = false;
    inline bool desktopRequested = false;
    inline HCURSOR savedCursor = nullptr;
    inline HWND previousForeground = nullptr;

    inline bool IsDesktop(HWND window)
    {
        if (!window) return false;
        if (window == GetDesktopWindow() || window == GetShellWindow()) return true;
        wchar_t name[64]{};
        GetClassNameW(window, name, 64);
        return lstrcmpW(name, L"WorkerW") == 0 || lstrcmpW(name, L"Progman") == 0;
    }

    inline bool WantsHidden(HWND window, bool enabled, bool menuOpen, bool opaque,
                            HWND foreground, HWND hovered, bool reveal)
    {
        return enabled && opaque && !menuOpen && !reveal && window &&
            IsWindowVisible(window) && !IsIconic(window) && hovered == window &&
            (foreground == window || IsDesktop(foreground)) &&
            (!GetCapture() || GetCapture() == window);
    }

    inline void Restore()
    {
        if (!hidden) return;
        if (!GetCursor()) SetCursor(savedCursor ? savedCursor : LoadCursorW(nullptr, IDC_ARROW));
        savedCursor = nullptr;
        hidden = false;
    }

    inline void Apply(bool hide)
    {
        if (!hide) { Restore(); return; }
        const HCURSOR cursor = SetCursor(nullptr);
        if (!hidden) savedCursor = cursor;
        hidden = true;
    }

    inline bool Update(HWND window, bool enabled, bool menuOpen, bool opaque, bool shortcut = false)
    {
        const HWND foreground = GetForegroundWindow();
        if (menuOpen || (foreground == window && previousForeground != window)) desktopRequested = false;
        if (shortcut) desktopRequested = true;
        previousForeground = foreground;
        POINT point{};
        const HWND hovered = GetCursorPos(&point) ? WindowFromPoint(point) : nullptr;
        Apply(WantsHidden(window, enabled, menuOpen, opaque, foreground, hovered, desktopRequested));
        return hidden;
    }

    inline void Reset()
    {
        Restore();
        desktopRequested = false;
        previousForeground = nullptr;
    }
}
