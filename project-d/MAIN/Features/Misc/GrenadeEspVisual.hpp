#pragma once
#include <algorithm>
#include "imgui/imgui.h"
#include <Menu/Theme.hpp>
#include <Menu/MenuIcons.hpp>

namespace GrenadeEspVisual
{
    enum Side { Unknown = 0, Self = 1, Team = 2, Enemy = 3 };

    inline const char* Name(int def)
    {
        switch (def)
        {
        case 43: return "FLASHBANG";
        case 44: return "HIGH EXPLOSIVE GRENADE";
        case 45: return "SMOKE GRENADE";
        case 46: return "MOLOTOV";
        case 47: return "DECOY GRENADE";
        case 48: return "INCENDIARY GRENADE";
        default: return "GRENADE";
        }
    }

    inline ImU32 SideColor(int side, int a = 255)
    {
        switch (side)
        {
        case Enemy: return IM_COL32(255, 96, 96, a);
        case Team:  return IM_COL32(110, 170, 255, a);
        default:    return IM_COL32(240, 240, 242, a);
        }
    }

    inline void Trail(ImDrawList* dl, const ImVec2* pts, int n, int side, bool fuser)
    {
        if (n < 2) return;
        for (int i = 1; i < n; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(n - 1);
            const int a = fuser ? 255 : static_cast<int>(40 + 200 * t);
            dl->AddLine(pts[i - 1], pts[i], IM_COL32(0, 0, 0, fuser ? 255 : a / 2), 3.0f);
            dl->AddLine(pts[i - 1], pts[i], side == Enemy ? IM_COL32(255, 120, 90, a) : IM_COL32(255, 214, 120, a), 1.6f);
        }
    }

    inline void Item(ImDrawList* dl, ImVec2 at, int def, int side)
    {
        at = ImVec2(std::floor(at.x), std::floor(at.y));
        dl->AddCircleFilled(at, 3.0f, IM_COL32(0, 0, 0, 220), 12);
        dl->AddCircleFilled(at, 2.0f, SideColor(side), 12);

        constexpr float kIconH = 15.0f;
        const float iconW = MenuIcons::WeaponWidthByDef(def, kIconH);
        const ImVec2 iconPos(std::floor(at.x - iconW * 0.5f), std::floor(at.y - 6.0f - kIconH));
        if (iconW > 0.0f)
        {
            for (const ImVec2 o : { ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1) })
                MenuIcons::DrawWeaponByDef(dl, def, ImVec2(iconPos.x + o.x, iconPos.y + o.y), kIconH, IM_COL32(0, 0, 0, 230));
            MenuIcons::DrawWeaponByDef(dl, def, iconPos, kIconH, IM_COL32(255, 255, 255, 255));
        }

        ImFont* font = Theme::TitleFont();
        const char* name = Name(def);
        constexpr float kText = 10.5f;
        const ImVec2 ts = font->CalcTextSizeA(kText, FLT_MAX, 0.0f, name);
        const float textY = (iconW > 0.0f ? iconPos.y : at.y - 6.0f) - 2.0f - ts.y;
        Theme::TextOutlined(dl, font, kText, ImVec2(std::floor(at.x - ts.x * 0.5f), std::floor(textY)), SideColor(side), name);
    }
}
