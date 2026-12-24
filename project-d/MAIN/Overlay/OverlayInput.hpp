#pragma once
#include <Windows.h>
#include "imgui/imgui.h"
#include "imgui/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace OverlayInput
{
    inline bool IsInputMessage(UINT msg)
    {
        return (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
               (msg >= WM_NCMOUSEMOVE && msg <= WM_NCXBUTTONDBLCLK) ||
               (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) ||
               msg == WM_MOUSELEAVE || msg == WM_NCMOUSELEAVE || msg == WM_SETCURSOR;
    }

    inline void ReleaseButtons(HWND window)
    {
        if (!window) return;
        static thread_local bool releasing = false;
        if (releasing) return;
        releasing = true;
        if (ImGui::GetCurrentContext())
        {
            ImGui_ImplWin32_WndProcHandler(window, WM_LBUTTONUP, 0, 0);
            ImGui_ImplWin32_WndProcHandler(window, WM_RBUTTONUP, 0, 0);
            ImGui_ImplWin32_WndProcHandler(window, WM_MBUTTONUP, 0, 0);
            ImGui_ImplWin32_WndProcHandler(window, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), 0);
            ImGui_ImplWin32_WndProcHandler(window, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), 0);
        }
        if (GetCapture() == window)
            ReleaseCapture();
        releasing = false;
    }

    inline void Cancel(HWND window)
    {
        ReleaseButtons(window);
        if (!ImGui::GetCurrentContext()) return;
        auto& io = ImGui::GetIO();
        io.ClearEventsQueue();
        io.ClearInputMouse();
        io.ClearInputKeys();
        io.WantSetMousePos = false;
        io.MouseDrawCursor = false;
    }

    inline void Configure(bool interactive)
    {
        auto& io = ImGui::GetIO();
        constexpr int flags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
        if (interactive) io.ConfigFlags &= ~flags;
        else io.ConfigFlags |= flags;
        io.ConfigNavMoveSetMousePos = false;
        io.WantSetMousePos = false;
        io.MouseDrawCursor = false;
    }

    inline LRESULT Handle(HWND window, UINT msg, WPARAM wParam, LPARAM lParam, bool interactive)
    {
        if (msg == WM_CAPTURECHANGED && reinterpret_cast<HWND>(lParam) != window)
            ReleaseButtons(window);
        if (msg == WM_KILLFOCUS || msg == WM_CANCELMODE ||
            (msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE))
            Cancel(window);
        if (IsInputMessage(msg) && !interactive)
            return 0;
        return ImGui_ImplWin32_WndProcHandler(window, msg, wParam, lParam);
    }
}
