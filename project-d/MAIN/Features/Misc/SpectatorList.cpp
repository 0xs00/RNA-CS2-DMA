#include <Pch.hpp>
#include <SDK.hpp>
#include "SpectatorList.hpp"
#include <Menu/Theme.hpp>

namespace
{
    constexpr float kPanelW = 200.f;
    constexpr float kHeaderH = 26.f;
    constexpr float kRowH = 20.f;
}

void SpectatorList::Update(ImDrawList* dl)
{
    const auto& cfg = config.Misc.Spectators;
    if (!cfg.Enabled)
        return;
    const auto frame = sdk.Latest();
    if (!frame || frame->spectators.empty())
        return;

    float* pos = config.Misc.Spectators.Pos;
    const int n = static_cast<int>(frame->spectators.size());
    const float h = kHeaderH + kRowH * n + 6.f;
    const ImVec2 min(pos[0], pos[1]);
    const ImVec2 max(min.x + kPanelW, min.y + h);

    if (Overlay::shouldRenderMenu)
    {
        ImGuiIO& io = ImGui::GetIO();
        const bool hovered = io.MousePos.x >= min.x && io.MousePos.y >= min.y && io.MousePos.x <= max.x && io.MousePos.y <= max.y;
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            dragging = true;
            dragDelta = ImVec2(io.MousePos.x - min.x, io.MousePos.y - min.y);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            dragging = false;
        if (dragging)
        {
            pos[0] = io.MousePos.x - dragDelta.x;
            pos[1] = io.MousePos.y - dragDelta.y;
        }
    }
    else
    {
        dragging = false;
    }

    dl->AddRectFilled(ImVec2(min.x + 3.f, min.y + 4.f), ImVec2(max.x + 3.f, max.y + 4.f), IM_COL32(0, 0, 0, 90), 3.f);
    dl->AddRectFilled(min, max, IM_COL32(14, 14, 14, 235), 3.f);
    dl->AddRect(min, max, IM_COL32(27, 27, 29, 255), 3.f);

    ImFont* title = Theme::TitleFont();
    ImFont* text = Theme::TextFont();
    char head[48];
    std::snprintf(head, sizeof(head), "Spectators  %d", n);
    dl->AddText(title, 13.f, ImVec2(min.x + 10.f, min.y + 6.f), IM_COL32(230, 230, 232, 255), head);
    dl->AddLine(ImVec2(min.x + 10.f, min.y + 22.f), ImVec2(max.x - 10.f, min.y + 22.f), IM_COL32(32, 32, 34, 255), 1.f);

    for (int i = 0; i < n; ++i)
    {
        const SpectatorData& s = frame->spectators[i];
        const float rowY = min.y + kHeaderH + kRowH * i;
        dl->AddText(text, 12.f, ImVec2(min.x + 10.f, rowY), IM_COL32(220, 220, 224, 255), s.name.c_str());

        const char* tag = s.mode == 2 ? "1st" : "3rd";
        const ImVec2 ts = text->CalcTextSizeA(11.f, FLT_MAX, 0.f, tag);
        const ImU32 pill = s.mode == 2 ? IM_COL32(60, 150, 220, 255) : IM_COL32(120, 120, 128, 255);
        const ImVec2 pMin(max.x - 10.f - ts.x - 10.f, rowY + 1.f);
        const ImVec2 pMax(max.x - 10.f, rowY + 15.f);
        dl->AddRectFilled(pMin, pMax, IM_COL32(24, 24, 26, 255), 3.f);
        dl->AddRect(pMin, pMax, pill, 3.f, 0, 1.f);
        dl->AddText(text, 11.f, ImVec2(pMin.x + 5.f, pMin.y + 1.f), pill, tag);
    }
}
