#pragma once
#include <Windows.h>
#include <array>
#include "imgui/imgui.h"

ImGuiKey ImGui_ImplWin32_KeyEventToImGuiKey(WPARAM, LPARAM);

namespace RemoteKeyboard
{
    using Keys = std::array<bool, 256>;
    inline Keys previous{};
    inline std::array<double, 256> repeatAt{};
    inline bool active = false, caps = false;
    inline wchar_t accent = 0;

    inline LPARAM ScanCode(int vk, HKL layout)
    {
        const UINT scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC_EX, layout);
        return ((scan & 0xff) << 16) | ((scan & 0xff00) ? (1 << 24) : 0);
    }

    inline void Modifiers(const Keys& keys)
    {
        auto& io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, keys[VK_CONTROL] || keys[VK_LCONTROL] || keys[VK_RCONTROL]);
        io.AddKeyEvent(ImGuiMod_Shift, keys[VK_SHIFT] || keys[VK_LSHIFT] || keys[VK_RSHIFT]);
        io.AddKeyEvent(ImGuiMod_Alt, keys[VK_MENU] || keys[VK_LMENU] || keys[VK_RMENU]);
        io.AddKeyEvent(ImGuiMod_Super, keys[VK_LWIN] || keys[VK_RWIN]);
    }

    inline void Reset(const Keys& local = {})
    {
        if (active && ImGui::GetCurrentContext()) {
            const HKL layout = GetKeyboardLayout(0);
            for (int vk = 8; vk < 256; ++vk) if (previous[vk]) {
                const auto key = ImGui_ImplWin32_KeyEventToImGuiKey(vk, ScanCode(vk, layout));
                if (key != ImGuiKey_None) ImGui::GetIO().AddKeyEvent(key, local[vk]);
            }
            Modifiers(local);
        }
        active = false; previous.fill(false); repeatAt.fill(0); accent = 0;
    }

    inline void Character(wchar_t ch)
    {
        auto& io = ImGui::GetIO();
        if (accent) {
            wchar_t combining = 0;
            switch (accent) {
            case L'\x00b4': case L'\'': combining = 0x0301; break;
            case L'`': combining = 0x0300; break;
            case L'^': combining = 0x0302; break;
            case L'~': combining = 0x0303; break;
            case L'\x00a8': combining = 0x0308; break;
            }
            if (ch == L' ') { io.AddInputCharacterUTF16(accent); accent = 0; return; }
            if (combining) {
                const wchar_t pair[]{ch, combining}; wchar_t composed[4]{};
                const int count = FoldStringW(MAP_PRECOMPOSED, pair, 2, composed, 4);
                if (count > 0) {
                    for (int i = 0; i < count; ++i) io.AddInputCharacterUTF16(composed[i]);
                    accent = 0; return;
                }
            }
            io.AddInputCharacterUTF16(accent); accent = 0;
        }
        io.AddInputCharacterUTF16(ch);
    }

    inline void Process(const Keys& remote, const Keys& local, double now, HKL layout)
    {
        if (!active) {
            previous = remote; repeatAt.fill(now + .4);
            caps = (GetKeyState(VK_CAPITAL) & 1) != 0; active = true;
        }
        if (remote[VK_CAPITAL] && !previous[VK_CAPITAL] && !local[VK_CAPITAL]) caps = !caps;
        Keys combined{}; BYTE state[256]{};
        for (int vk = 0; vk < 256; ++vk) {
            combined[vk] = remote[vk] || local[vk];
            state[vk] = combined[vk] ? 0x80 : 0;
        }
        state[VK_SHIFT] |= state[VK_LSHIFT] | state[VK_RSHIFT];
        state[VK_CONTROL] |= state[VK_LCONTROL] | state[VK_RCONTROL];
        state[VK_MENU] |= state[VK_LMENU] | state[VK_RMENU];
        state[VK_CAPITAL] |= caps ? 1 : 0;
        Modifiers(combined);
        auto& io = ImGui::GetIO();
        for (int vk = 8; vk < 256; ++vk) {
            if (remote[vk] || previous[vk]) {
                const auto key = ImGui_ImplWin32_KeyEventToImGuiKey(vk, ScanCode(vk, layout));
                if (key != ImGuiKey_None) io.AddKeyEvent(key, combined[vk]);
            }
            const bool pressed = remote[vk] && !previous[vk];
            if (pressed) repeatAt[vk] = now + .4;
            if (!remote[vk] || local[vk] || (!pressed && now < repeatAt[vk])) continue;
            if (!pressed) repeatAt[vk] = now + .04;
            if (combined[VK_LWIN] || combined[VK_RWIN] ||
                (state[VK_MENU] && !combined[VK_RMENU])) continue;
            wchar_t text[8]{};
            const int count = ToUnicodeEx(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout),
                state, text, 8, 4, layout);
            if (count < 0) { accent = text[0]; continue; }
            for (int i = 0; i < count && i < 8; ++i)
                if (text[i] >= 0x20 && text[i] != 0x7f) Character(text[i]);
        }
        previous = remote;
    }

    template<class ReadRemote>
    void Update(bool enabled, ReadRemote readRemote)
    {
        if (!enabled && !active) return;
        Keys local{};
        for (int vk = 8; vk < 256; ++vk) local[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (!enabled) { Reset(local); return; }
        Keys remote{};
        for (int vk = 8; vk < 256; ++vk) remote[vk] = readRemote(vk);
        Process(remote, local, GetTickCount64() / 1000., GetKeyboardLayout(0));
    }
}
