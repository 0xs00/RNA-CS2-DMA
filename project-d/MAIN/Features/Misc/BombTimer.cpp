#include <Pch.hpp>
#include <SDK.hpp>
#include "BombTimer.hpp"
#include "C4Icon.hpp"
#include "BombPanel.hpp"
#include <Menu/Theme.hpp>

namespace
{
    BombPanel::Data PanelData(const SdkFrame& frame)
    {
        const BombState& b = frame.bomb;
        BombPanel::Data d;
        d.time = b.timeToExplode; d.length = b.timerLength; d.site = b.site;
        d.exploded = b.exploded; d.defused = b.defused;
        d.defusing = b.beingDefused && b.defuseTimeLeft > 0.f; d.defuseLeft = b.defuseTimeLeft;
        return d;
    }

    void DrawWorldMarker(ImDrawList* dl, const BombState& b)
    {
        if (b.position.Zero())
            return;
        Vector2 screen;
        if (!sdk.WorldToScreen(b.position, screen, Globals::ViewMatrix))
            return;
        const ImVec2 c(screen.x, screen.y);

        constexpr float kDisc = 20.f;
        constexpr float kRingW = 4.f;
        constexpr float kRing = kDisc + kRingW * 0.5f;
        const ImVec2 cp(std::floor(c.x) + 0.5f, std::floor(c.y) + 0.5f);

        const float t = b.timeToExplode;
        const float frac = (b.timerLength > 0.f && t > 0.f) ? std::clamp(t / b.timerLength, 0.f, 1.f) : 0.f;
        const ImU32 timeCol = t > 10.f ? IM_COL32(96, 214, 120, 255)
                             : t > 5.f ? IM_COL32(236, 170, 64, 255)
                             : IM_COL32(236, 76, 76, 255);

        dl->AddCircle(cp, kRing, IM_COL32(0, 0, 0, 170), 64, kRingW);
        if (frac > 0.f)
        {
            dl->PathArcTo(cp, kRing, -IM_PI * 0.5f, -IM_PI * 0.5f + 2.f * IM_PI * frac, std::max(8, (int)(64 * frac)));
            dl->PathStroke(timeCol, ImDrawFlags_None, kRingW);
        }

        dl->AddCircleFilled(cp, kDisc, IM_COL32(16, 16, 18, 235), 48);
        dl->AddCircle(cp, kDisc, IM_COL32(0, 0, 0, 255), 48, 2.f);

        const ImTextureID icon = C4Icon::Get();
        const ImVec2 native = C4Icon::SizePx();
        if (icon != ImTextureID_Invalid && native.x > 0.f && native.y > 0.f)
        {
            const float fit = std::min(kDisc * 1.35f / native.x, kDisc * 1.1f / native.y);
            const ImVec2 half(std::floor(native.x * fit * 0.5f), std::floor(native.y * fit * 0.5f));
            const ImVec2 imin(cp.x - half.x, cp.y - half.y);
            const ImVec2 imax(cp.x + half.x, cp.y + half.y);
            dl->AddImage(icon, ImVec2(imin.x + 1.f, imin.y + 1.f), ImVec2(imax.x + 1.f, imax.y + 1.f), ImVec2(0, 0), ImVec2(1, 1), IM_COL32(0, 0, 0, 200));
            dl->AddImage(icon, imin, imax);
        }
        else
        {
            ImFont* f = Theme::TitleFont();
            const ImVec2 ts = f->CalcTextSizeA(14.f, FLT_MAX, 0.f, "C4");
            dl->AddText(f, 14.f, ImVec2(cp.x - ts.x * 0.5f, cp.y - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), "C4");
        }

        if (b.beingDefused && b.defuseTimeLeft > 0.f)
        {
            constexpr float kDefuseW = 3.f;
            const float kDefuseRing = kRing + kRingW * 0.5f + kDefuseW * 0.5f;
            const float dFrac = std::clamp(b.defuseTimeLeft / 10.f, 0.f, 1.f);
            const bool wins = b.defuseTimeLeft < t;
            dl->AddCircle(cp, kDefuseRing, IM_COL32(0, 0, 0, 150), 64, kDefuseW);
            dl->PathArcTo(cp, kDefuseRing, -IM_PI * 0.5f, -IM_PI * 0.5f + 2.f * IM_PI * (1.f - dFrac), std::max(8, (int)(64 * (1.f - dFrac))));
            dl->PathStroke(wins ? IM_COL32(90, 169, 255, 255) : IM_COL32(236, 76, 76, 255), ImDrawFlags_None, kDefuseW);
        }

        ImFont* bold = Theme::TitleFont();
        char text[16];
        std::snprintf(text, sizeof(text), "%d", (int)std::ceil(std::max(0.f, t)));
        const ImVec2 ts = bold->CalcTextSizeA(18.f, FLT_MAX, 0.f, text);
        const float top = cp.y - kRing - 6.f - ts.y;
        Theme::TextOutlined(dl, bold, 18.f, ImVec2(std::floor(cp.x - ts.x * 0.5f), std::floor(top)), timeCol, text);
    }
}

void BombTimer::Update(ImDrawList* drawList)
{
    const auto& cfg = config.Misc.Bomb;
    if (!cfg.Enabled)
        return;
    const auto frame = sdk.Latest();
    if (!frame || !frame->bomb.planted)
        return;
    const BombState& b = frame->bomb;
    const BombPanel::Data panel = PanelData(*frame);

    if (Overlay::shouldRenderMenu)
    {
        ImGuiIO& io = ImGui::GetIO();
        const ImVec2 min(config.Misc.Bomb.Pos[0], config.Misc.Bomb.Pos[1]);
        const ImVec2 size = BombPanel::Size(panel);
        const ImVec2 max(min.x + size.x, min.y + size.y);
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
            config.Misc.Bomb.Pos[0] = io.MousePos.x - dragDelta.x;
            config.Misc.Bomb.Pos[1] = io.MousePos.y - dragDelta.y;
        }
    }
    else
    {
        dragging = false;
    }

    BombPanel::Draw(drawList, panel, ImVec2(config.Misc.Bomb.Pos[0], config.Misc.Bomb.Pos[1]));
    if (cfg.WorldMarker && frame->hasLocal)
        DrawWorldMarker(drawList, b);
}
