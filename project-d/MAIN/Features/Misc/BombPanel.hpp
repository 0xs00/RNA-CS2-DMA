#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "imgui/imgui.h"
#include <Menu/Theme.hpp>
#include "C4Icon.hpp"

namespace BombPanel
{
    struct Data
    {
        float time = 0.f;
        float length = 40.f;
        int site = -1;
        bool exploded = false, defused = false;
        bool defusing = false;
        float defuseLeft = 0.f;
    };

    namespace detail
    {
        inline ImU32 TimeColor(float t) { return t > 10.f ? IM_COL32(96, 214, 120, 255) : t > 5.f ? IM_COL32(236, 170, 64, 255) : IM_COL32(236, 76, 76, 255); }
        inline ImU32 Good() { return IM_COL32(96, 214, 120, 255); }
        inline ImU32 Bad() { return IM_COL32(236, 76, 76, 255); }
        inline float Frac(const Data& d) { return d.length > 0.f && d.time > 0.f ? std::clamp(d.time / d.length, 0.f, 1.f) : 0.f; }
        inline const char* Site(const Data& d) { return d.site == 0 ? "A" : d.site == 1 ? "B" : "?"; }
        inline void TimeText(const Data& d, char* out, size_t n)
        {
            if (d.exploded) std::snprintf(out, n, "BOOM");
            else if (d.defused) std::snprintf(out, n, "DEFUSED");
            else std::snprintf(out, n, "%.1fs", std::max(0.f, d.time));
        }
        inline void Icon(ImDrawList* dl, ImVec2 c, float w, float h)
        {
            const ImTextureID tex = C4Icon::Get();
            const ImVec2 n = C4Icon::SizePx();
            if (tex == ImTextureID_Invalid || n.x <= 0.f || n.y <= 0.f)
            {
                ImFont* f = Theme::TitleFont();
                const ImVec2 ts = f->CalcTextSizeA(h * .6f, FLT_MAX, 0.f, "C4");
                dl->AddText(f, h * .6f, ImVec2(c.x - ts.x * .5f, c.y - ts.y * .5f), IM_COL32_WHITE, "C4");
                return;
            }
            const float fit = std::min(w / n.x, h / n.y);
            const ImVec2 half(std::floor(n.x * fit * .5f), std::floor(n.y * fit * .5f));
            dl->AddImage(tex, ImVec2(c.x - half.x + 1, c.y - half.y + 1), ImVec2(c.x + half.x + 1, c.y + half.y + 1), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(0, 0, 0, 200));
            dl->AddImage(tex, ImVec2(c.x - half.x, c.y - half.y), ImVec2(c.x + half.x, c.y + half.y));
        }
        inline void Bar(ImDrawList* dl, ImVec2 a, ImVec2 b, float frac, ImU32 col)
        {
            dl->AddRectFilled(a, b, IM_COL32(10, 10, 12, 255), 2.f);
            if (frac > 0.f) dl->AddRectFilled(a, ImVec2(a.x + (b.x - a.x) * frac, b.y), col, 2.f);
        }
    }

    inline ImVec2 Size(const Data& d) { return ImVec2(180.f, d.defusing ? 74.f : 60.f); }

    inline void Draw(ImDrawList* dl, const Data& d, ImVec2 pos)
    {
        using namespace detail;
        const ImVec2 size = Size(d);
        const ImVec2 a(std::floor(pos.x), std::floor(pos.y)), b(a.x + size.x, a.y + size.y);
        ImFont* bold = Theme::TitleFont();
        ImFont* text = Theme::TextFont();
        char timeText[24]; TimeText(d, timeText, sizeof(timeText));
        const ImU32 tcol = d.defused ? Good() : TimeColor(d.time);

        dl->AddRectFilled(ImVec2(a.x + 2, a.y + 3), ImVec2(b.x + 2, b.y + 3), IM_COL32(0, 0, 0, 90), 4.f);
        dl->AddRectFilled(a, b, IM_COL32(20, 20, 22, 255), 4.f);
        dl->AddRect(a, b, IM_COL32(48, 48, 52, 255), 4.f);

        const ImVec2 ia(a.x + 8, a.y + 8), ib(a.x + 52, a.y + 52);
        dl->AddRectFilled(ia, ib, IM_COL32(32, 32, 36, 255), 3.f);
        Icon(dl, ImVec2((ia.x + ib.x) * .5f, (ia.y + ib.y) * .5f), 36, 26);
        dl->AddText(bold, 20.f, ImVec2(a.x + 62, a.y + 8), tcol, timeText);
        char site[16]; std::snprintf(site, sizeof(site), "Site %s", Site(d));
        dl->AddText(text, 12.f, ImVec2(a.x + 62, a.y + 32), IM_COL32(170, 170, 176, 255), site);
        Bar(dl, ImVec2(a.x + 62, a.y + 50), ImVec2(b.x - 10, a.y + 53), Frac(d), tcol);
        if (d.defusing)
        {
            const bool wins = d.defuseLeft < d.time;
            char line[40]; std::snprintf(line, sizeof(line), "Defuse %.1fs", d.defuseLeft);
            dl->AddText(text, 12.f, ImVec2(a.x + 10, a.y + 57), wins ? IM_COL32(90, 169, 255, 255) : Bad(), line);
        }
    }
}
