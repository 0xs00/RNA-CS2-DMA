#pragma once
#include <Menu/Theme.hpp>

namespace StatusIndicators
{
    struct DragState { bool dragging = false; ImVec2 delta{}; };

    inline ImU32 ToColor(const float (&c)[4])
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]));
    }

    inline void DrawOne(ImDrawList* dl, Structs::StatusIndicator& cfg, const char* label, bool on, bool menuOpen, DragState& drag)
    {
        if (!cfg.Enabled) { drag.dragging = false; return; }
        char text[40];
        std::snprintf(text, sizeof(text), "%s: %s", label, on ? "ON" : "OFF");
        ImFont* font = Theme::TitleFont();
        constexpr float kSize = 15.f;
        const ImVec2 ts = font->CalcTextSizeA(kSize, FLT_MAX, 0.f, text);
        const ImGuiIO& io = ImGui::GetIO();

        ImVec2 pos(cfg.Pos[0], cfg.Pos[1]);
        if (menuOpen)
        {
            const ImVec2 min(pos.x - 6.f, pos.y - 3.f), max(pos.x + ts.x + 6.f, pos.y + ts.y + 3.f);
            const bool hovered = io.MousePos.x >= min.x && io.MousePos.y >= min.y && io.MousePos.x <= max.x && io.MousePos.y <= max.y;
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                drag.dragging = true;
                drag.delta = ImVec2(io.MousePos.x - pos.x, io.MousePos.y - pos.y);
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                drag.dragging = false;
            if (drag.dragging)
            {
                pos.x = std::clamp(io.MousePos.x - drag.delta.x, 0.f, std::max(0.f, io.DisplaySize.x - ts.x));
                pos.y = std::clamp(io.MousePos.y - drag.delta.y, 0.f, std::max(0.f, io.DisplaySize.y - ts.y));
                cfg.Pos[0] = pos.x;
                cfg.Pos[1] = pos.y;
            }
            if (hovered || drag.dragging) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            const ImVec2 fmin(pos.x - 6.f, pos.y - 3.f), fmax(pos.x + ts.x + 6.f, pos.y + ts.y + 3.f);
            dl->AddRectFilled(fmin, fmax, IM_COL32(0, 0, 0, 120), 3.f);
            dl->AddRect(fmin, fmax, (hovered || drag.dragging) ? IM_COL32(255, 255, 255, 140) : IM_COL32(255, 255, 255, 45), 3.f);
        }
        else
            drag.dragging = false;

        dl->AddText(font, kSize, ImVec2(pos.x + 1.f, pos.y + 1.f), IM_COL32(0, 0, 0, 200), text);
        dl->AddText(font, kSize, pos, ToColor(on ? cfg.OnColor : cfg.OffColor), text);
    }

    inline void Draw(ImDrawList* dl, bool menuOpen)
    {
        static DragState aimDrag, triggerDrag;
        DrawOne(dl, config.Aim.AimIndicator, "AIM", Globals::AimActive.load(), menuOpen, aimDrag);
        DrawOne(dl, config.Aim.TriggerIndicator, "TRIGGER", Globals::TriggerActive.load(), menuOpen, triggerDrag);
    }
}
