#pragma once
#include <cstdint>
#include "imgui/imgui.h"

namespace Theme
{
    inline ImFont* Bold = nullptr;
    inline ImFont* Medium = nullptr;
    inline ImFont* Icons = nullptr;
    inline ImFont* Tabs = nullptr;

    inline uint8_t AccentR = 142, AccentG = 134, AccentB = 246;
    inline ImU32 Accent = IM_COL32(142, 134, 246, 255);
    inline ImU32 AccentA(int a) { return IM_COL32(AccentR, AccentG, AccentB, a); }
    inline void SetAccent(const float rgb[4])
    {
        auto clamp8 = [](float f) { int v = static_cast<int>(f * 255.0f + 0.5f); return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); };
        AccentR = clamp8(rgb[0]); AccentG = clamp8(rgb[1]); AccentB = clamp8(rgb[2]);
        Accent = IM_COL32(AccentR, AccentG, AccentB, 255);
    }

    constexpr ImU32 TextBright = IM_COL32(235, 235, 235, 255);
    constexpr ImU32 TextNormal = IM_COL32(205, 205, 210, 255);
    constexpr ImU32 TextDim = IM_COL32(88, 88, 94, 255);

    inline ImFont* TextFont() { return Medium ? Medium : ImGui::GetFont(); }
    inline ImFont* TitleFont() { return Bold ? Bold : ImGui::GetFont(); }
    inline ImFont* IconFont() { return Icons ? Icons : ImGui::GetFont(); }
    inline ImFont* TabsFont() { return Tabs ? Tabs : (Icons ? Icons : ImGui::GetFont()); }

    inline ImU32 WithAlpha(ImU32 color, float alpha)
    {
        const int a = static_cast<int>(((color >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
        return (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a < 0 ? 0 : (a > 255 ? 255 : a)) << IM_COL32_A_SHIFT);
    }

    inline ImU32 ToU32(const float c[4], float alpha_scale = 1.0f)
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3] * alpha_scale));
    }

    inline void TextOutlined(ImDrawList* dl, ImFont* font, float size, const ImVec2& pos, ImU32 color, const char* text)
    {
        const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(((color >> IM_COL32_A_SHIFT) & 0xFF) * 0.85f));
        dl->AddText(font, size, ImVec2(pos.x + 1.0f, pos.y), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x - 1.0f, pos.y), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x, pos.y + 1.0f), shadow, text);
        dl->AddText(font, size, ImVec2(pos.x, pos.y - 1.0f), shadow, text);
        dl->AddText(font, size, pos, color, text);
    }
}
