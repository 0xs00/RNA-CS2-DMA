#include <Pch.hpp>
#include <Aimbot/AimHumanizer.hpp>
#include <SDK.hpp>
#include <ConfigProfiles.hpp>
#include <ESP/EspDraw.hpp>

#include "Menu.hpp"
#include "MenuIcons.hpp"
#include <LegitWeapons.hpp>
#include <ESP/WeaponNames.hpp>
#include "ModelPreview.hpp"
#include "Theme.hpp"
#include <Misc/C4Icon.hpp>
#include <Misc/GrenadeLineups.hpp>
#include <Misc/UtilityTrajectory.hpp>
#include <Misc/WebRadar/WebRadar.h>
#include <Misc/Radar.hpp>
#include <Aimbot/Aimbot.hpp>
#include <Aimbot/Rcs.hpp>
#include <Kmbox/Serial.hpp>
#include "imgui/imgui_internal.h"
#include "sigma/sigma.h"

#include "../Fonts/Montserrat-Bold.h"
#include "../Fonts/Montserrat-Medium.h"
#define rawData iconFontData
#include "../Fonts/IKONYKURWANOWE.H"
#undef rawData
#include "../Fonts/tab_icons.h"

#define ICON_GEAR     "\xEF\x8F\x9C"
#define ICON_CHEVRON  "\xEF\x93\xBA"
#define ICON_PLAYER   "\xEF\x81\x80"
#define ICON_SLIDERS  "\xEF\x90\x87"
#define ICON_EYE      "\xEF\x80\x90"
#define ICON_FILE     "\xEF\x80\xAE"

namespace
{
    constexpr float kMenuW = Menu::kWidth;
    constexpr float kMenuHBase = 490.0f;
    constexpr float kMenuHTall = Menu::kTallHeight;
    float g_menuH = kMenuHBase;
    constexpr int kMaxLineupRows = 7;
    constexpr int kTabCount = 6;
    constexpr int kTabEsp = 0;
    constexpr int kTabAim = 1;
    constexpr int kTabGrenade = 2;
    constexpr int kTabMisc = 3;
    constexpr int kTabSaveCfg = 4;
    constexpr int kTabMenuConfig = 5;
    constexpr int kFirstBottomTab = kTabSaveCfg;
    constexpr float kSidebarTopY = 72.0f;
    constexpr float kSidebarStepY = 38.0f;
    inline float SidebarBottomY() { return g_menuH - 48.0f; }

    inline bool IsBottomTab(int i) { return i >= kFirstBottomTab; }
    inline float SidebarTabY(int i)
    {
        return IsBottomTab(i) ? SidebarBottomY() - kSidebarStepY * static_cast<float>(kTabCount - 1 - i)
                              : kSidebarTopY + kSidebarStepY * static_cast<float>(i);
    }
    constexpr int kPopupCount = 7;

    constexpr int kOwnerBox = 0;
    constexpr int kOwnerSkeleton = 1;
    constexpr int kOwnerSkeletonHidden = 2;
    constexpr int kOwnerName = 3;
    constexpr int kOwnerAccent = 10;
    constexpr int kOwnerTrajectory = 11;
    constexpr int kOwnerAimOn = 12, kOwnerAimOff = 13, kOwnerTriggerOn = 14, kOwnerTriggerOff = 15;

    struct PickerState
    {
        bool open = false;
        bool opened_this_frame = false;
        float* target = nullptr;
        int owner = -1;
        ImVec2 pos{};
        float fade = 0.0f;
        float h = 0.0f;
        float s = 0.0f;
        float v = 0.0f;
        int drag = 0;
    };

    struct UiState
    {
        int active_tab = 0;
        int displayed_tab = 0;
        float topbar_visibility = 1.0f;
        float sidebar_icon_fade[kTabCount] = {};
        float sidebar_bar_fade[kTabCount] = {};
        float sidebar_hover_fade[kTabCount] = {};
        bool anim_initialized = false;

        int esp_group = 0;
        float esp_group_anim = 0.0f;
        float esp_group_hover[2] = {};
        float assist_toggle_fade[7] = {};
        float assist_hover_fade[7] = {};

        bool health_side_open = false;
        float health_side_fade = 0.0f;
        bool name_side_open = false;
        float name_side_fade = 0.0f;
        bool weapon_side_open = false;
        float weapon_icon_fade = 0.0f;
        float weapon_side_fade = 0.0f;
        float name_swatch_hover = 0.0f;
        float filter_toggle_fade[5] = {};
        float filter_hover_fade[5] = {};
        float max_distance_value = 200.0f;
        bool max_distance_dragging = false;
        bool popup_open[kPopupCount] = {};
        float popup_fade[kPopupCount] = {};
        float gear_hover_fade[kPopupCount] = {};
        float swatch_hover_fade[3] = {};
        bool box_type_open = false;
        float box_type_fade = 0.0f;
        bool skeleton_type_open = false;
        float skeleton_type_fade = 0.0f;
        float box_toggle_fade[2] = {};
        float skeleton_vischeck_fade = 0.f;
        float box_rounding_value = 0.0f;
        bool box_rounding_dragging = false;
        float box_thickness_value = 1.5f;
        bool box_thickness_dragging = false;
        float skeleton_thickness_value = 1.0f;
        bool skeleton_thickness_dragging = false;
        float head_size_value = 6.f;
        bool head_size_dragging = false;
        float health_gap_value = 2.f;
        bool health_gap_dragging = false;

        float settings_toggle_fade[4] = {};
        float settings_hover_fade[4] = {};

        float misc_bomb_fade[2] = {};
        float misc_bomb_hover[2] = {};
        float misc_timers_fade[3] = {};
        float misc_timers_hover[3] = {};
        float molotov_radius_fade = 0.f;
        float misc_spec_fade[1] = {};
        float misc_spec_hover[1] = {};
        float misc_lineups_fade[1] = {};
        float misc_lineups_hover[1] = {};

        float lineup_toggle_fade[kMaxLineupRows] = {};
        float lineup_trash_hover[kMaxLineupRows] = {};
        float lineup_name_hover[kMaxLineupRows] = {};
        int   lineup_scroll = 0;
        int   lineup_filter = 0;
        float lineup_filter_hover[5] = {};
        std::string lineup_scroll_map;
        uint32_t lineup_edit_id = 0;
        char lineup_edit_buf[96] = "";
        char lineup_note_buf[256] = "";
        GrenadeLineups::View lineup_draft;
        std::string lineup_edit_error;
        bool lineup_edit_focused = false;
        float lineup_edit_btn_fade[2] = {};
        float lineup_range_value = 2000.f;
        bool lineup_range_dragging = false;
        float lineup_enabled_fade = 0.f;
        float lineup_enabled_hover = 0.f;
        int utility_subtab = 0;
        float utility_tab_active[2] = {1.f,0.f};
        float utility_tab_hover[2] = {};
        int aim_subtab = 0;
        float aim_tab_active[3] = {1.f,0.f,0.f};
        float aim_tab_hover[3] = {};
        int misc_subtab = 0;
        float misc_tab_active[2] = {1.f,0.f};
        float misc_tab_hover[2] = {};
        float trajectory_enabled_fade = 0.f, trajectory_enabled_hover = 0.f, trajectory_color_hover = 0.f;

        float radar_size_display = 240.f;
        bool radar_size_dragging = false;
        float radar_zoom_display = 7.f;
        bool radar_zoom_dragging = false;
        float webradar_toggle_fade[3] = {};
        float webradar_hover_fade[3] = {};
        float webradar_copy_hover = 0.f;
        bool  webradar_style_open = false;
        float webradar_style_hover[2] = {};
        uint64_t webradar_copied_ms = 0;
        float radar_toggle_fade[4] = {};
        float radar_hover_fade[4] = {};
        float accent_hover_fade = 0.0f;
        float button_hover_fade[8] = {};
        float device_backend_fade[2] = {};
        int   device_backend_hover = -1;
        float device_status_time = 0.f;
        char  device_status[96] = "";
        bool  device_status_ok = false;
        char  device_ip_buf[64] = "";
        int   device_port_val = 0;
        char  device_uuid_buf[32] = "";
        int   device_com_val = 1;
        bool  device_bufs_init = false;
        std::vector<std::string> cfg_profiles;
        std::string cfg_selected = "config";
        std::string cfg_last_loaded;
        char cfg_new_name[41] = "";
        int cfg_scroll = 0;
        bool cfg_refresh = true;
        bool cfg_error = false;
        char status[96] = "";
        float status_time = 0.0f;
        ConfigProfiles::State cfg_state;
        bool cfg_state_loaded = false;
        ConfigProfiles::AutoSaver cfg_autosaver;
        int cfg_modal = 0;
        bool cfg_modal_focus = false;
        int cfg_modal_serial = 0;
        std::string cfg_delete_target;
        float cfg_button_fade[5] = {};
        float cfg_toggle_fade[2] = {};
        float cfg_toggle_hover[2] = {};
        int cfg_last_click_row = -1;
        double cfg_last_click_time = 0.0;

        float preview_yaw = -22.0f;
        float preview_pitch = 9.0f;
        float preview_velocity = 0.0f;
        bool preview_dragging = false;
        bool preview_resetting = false;
        float preview_idle = 1.0f;
        float idle_t = 0.0f;
        EspDraw::EspLayout esp_layout{};
        int esp_drag_el = -1;
        static constexpr int kEspSideDefault[3] = { 3, 0, 1 };

        PickerState picker;
        bool picker_hovered = false;
    };

    UiState g;

    ImVec2 g_pos(0.0f, 0.0f);
    bool g_pos_init = false;
    bool g_dragging = false;
    ImVec2 g_drag_delta(0.0f, 0.0f);

    inline ImVec2 P(float x, float y) { return ImVec2(g_pos.x + x, g_pos.y + y); }
    inline bool MouseIn(const ImVec2& min, const ImVec2& max) { return sigma::mouse_in_rect(min, max); }
    inline float Step(float dt, float speed) { const float s = dt * speed; return s > 1.0f ? 1.0f : s; }
    inline float Smooth(float value) { return sigma::smooth(value); }

    void SetStatus(const char* text)
    {
        std::snprintf(g.status, sizeof(g.status), "%s", text);
        g.status_time = 2.5f;
    }

    Structs::EspGroup& EditedEspGroup() { return g.esp_group == 1 ? config.Visuals.CT : config.Visuals.T; }

    constexpr float kPickerW = 192.0f;
    constexpr float kPickerH = 214.0f;

    void ClosePicker()
    {
        g.picker.open = false;
        g.picker.drag = 0;
    }

    void TogglePicker(float* target, int owner, const ImVec2& anchor)
    {
        if (g.picker.open && g.picker.owner == owner)
        {
            ClosePicker();
            return;
        }
        PickerState& p = g.picker;
        const bool was_open = p.open;
        p.open = true;
        p.opened_this_frame = true;
        p.target = target;
        p.owner = owner;
        p.drag = 0;
        if (!was_open)
            p.fade = 0.0f;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        p.pos = anchor;
        if (p.pos.x + kPickerW > display.x - 4.0f) p.pos.x = display.x - 4.0f - kPickerW;
        if (p.pos.y + kPickerH > display.y - 4.0f) p.pos.y = display.y - 4.0f - kPickerH;
        if (p.pos.x < 4.0f) p.pos.x = 4.0f;
        if (p.pos.y < 4.0f) p.pos.y = 4.0f;
        float h = 0.0f, s = 0.0f, v = 0.0f;
        ImGui::ColorConvertRGBtoHSV(target[0], target[1], target[2], h, s, v);
        if (s > 0.0f)
            p.h = h;
        p.s = s;
        p.v = v;
    }

    void ClosePickerOwnedByPopup(int popup)
    {
        if (!g.picker.open)
            return;
        if ((popup == 0 && g.picker.owner == kOwnerBox) ||
            (popup == 1 && (g.picker.owner == kOwnerSkeleton || g.picker.owner == kOwnerSkeletonHidden)) ||
            (popup == 3 && g.picker.owner == kOwnerName))
            ClosePicker();
    }

    void UpdatePickerHover()
    {
        g.picker_hovered = g.picker.open && MouseIn(g.picker.pos, ImVec2(g.picker.pos.x + kPickerW, g.picker.pos.y + kPickerH));
    }

    void DrawCheckerboard(ImDrawList* dl, const ImVec2& min, const ImVec2& max, int alpha)
    {
        const float cell = 5.0f;
        dl->AddRectFilled(min, max, IM_COL32(52, 52, 56, alpha));
        for (float y = min.y; y < max.y; y += cell)
            for (float x = min.x + (static_cast<int>((y - min.y) / cell) % 2) * cell; x < max.x; x += cell * 2.0f)
                dl->AddRectFilled(ImVec2(x, y), ImVec2(ImMin(x + cell, max.x), ImMin(y + cell, max.y)), IM_COL32(84, 84, 90, alpha));
    }

    void UpdateAndDrawPicker(float dt)
    {
        PickerState& p = g.picker;
        p.fade += ((p.open ? 1.0f : 0.0f) - p.fade) * Step(dt, 13.0f);
        if (!p.open && p.fade < 0.01f)
        {
            p.fade = 0.0f;
            return;
        }
        if (!p.target)
            return;

        const ImVec2 min = p.pos;
        const ImVec2 max(min.x + kPickerW, min.y + kPickerH);
        const ImVec2 sv_min(min.x + 12.0f, min.y + 12.0f);
        const ImVec2 sv_max(sv_min.x + 140.0f, sv_min.y + 140.0f);
        const ImVec2 hue_min(sv_max.x + 12.0f, sv_min.y);
        const ImVec2 hue_max(hue_min.x + 16.0f, sv_max.y);
        const ImVec2 alpha_min(sv_min.x, sv_max.y + 12.0f);
        const ImVec2 alpha_max(hue_max.x, alpha_min.y + 12.0f);
        ImGuiIO& io = ImGui::GetIO();

        if (p.open)
        {
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (MouseIn(sv_min, sv_max)) p.drag = 1;
                else if (MouseIn(hue_min, hue_max)) p.drag = 2;
                else if (MouseIn(alpha_min, alpha_max)) p.drag = 3;
                else if (!MouseIn(min, max) && !p.opened_this_frame)
                    ClosePicker();
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                p.drag = 0;
            if (p.drag == 1)
            {
                p.s = ImClamp((io.MousePos.x - sv_min.x) / (sv_max.x - sv_min.x), 0.0f, 1.0f);
                p.v = 1.0f - ImClamp((io.MousePos.y - sv_min.y) / (sv_max.y - sv_min.y), 0.0f, 1.0f);
            }
            else if (p.drag == 2)
                p.h = ImClamp((io.MousePos.y - hue_min.y) / (hue_max.y - hue_min.y), 0.0f, 0.9999f);
            else if (p.drag == 3)
                p.target[3] = ImClamp((io.MousePos.x - alpha_min.x) / (alpha_max.x - alpha_min.x), 0.0f, 1.0f);
            if (p.drag == 1 || p.drag == 2)
                ImGui::ColorConvertHSVtoRGB(p.h, p.s, p.v, p.target[0], p.target[1], p.target[2]);
            if (MouseIn(sv_min, sv_max) || MouseIn(hue_min, hue_max) || MouseIn(alpha_min, alpha_max) || p.drag)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        p.opened_this_frame = false;

        const float alpha_f = Smooth(p.fade);
        const int a = static_cast<int>(255.0f * alpha_f);
        const float slide = (1.0f - alpha_f) * -6.0f;
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        auto S = [&](const ImVec2& v) { return ImVec2(v.x, v.y + slide); };

        dl->AddRectFilled(ImVec2(min.x + 4.0f, min.y + 5.0f + slide), ImVec2(max.x + 4.0f, max.y + 5.0f + slide), IM_COL32(0, 0, 0, static_cast<int>(90.0f * alpha_f)), 3.0f);
        dl->AddRectFilled(S(min), S(max), IM_COL32(14, 14, 14, a), 3.0f);
        dl->AddRect(S(min), S(max), IM_COL32(27, 27, 29, static_cast<int>(235.0f * alpha_f)), 3.0f);

        float hr = 0.0f, hg = 0.0f, hb = 0.0f;
        ImGui::ColorConvertHSVtoRGB(p.h, 1.0f, 1.0f, hr, hg, hb);
        const ImU32 hue_col = ImGui::ColorConvertFloat4ToU32(ImVec4(hr, hg, hb, alpha_f));
        const ImU32 white = IM_COL32(255, 255, 255, a);
        const ImU32 black = IM_COL32(0, 0, 0, a);
        const ImU32 clear = IM_COL32(0, 0, 0, 0);
        dl->AddRectFilledMultiColor(S(sv_min), S(sv_max), white, hue_col, hue_col, white);
        dl->AddRectFilledMultiColor(S(sv_min), S(sv_max), clear, clear, black, black);
        dl->AddRect(S(ImVec2(sv_min.x - 1.0f, sv_min.y - 1.0f)), S(ImVec2(sv_max.x + 1.0f, sv_max.y + 1.0f)), IM_COL32(27, 27, 29, a), 2.0f);
        const ImVec2 sv_mark(sv_min.x + p.s * (sv_max.x - sv_min.x), sv_min.y + (1.0f - p.v) * (sv_max.y - sv_min.y));
        dl->AddCircle(S(sv_mark), 5.0f, black, 16, 2.5f);
        dl->AddCircle(S(sv_mark), 5.0f, white, 16, 1.2f);

        const ImU32 hues[7] = {
            IM_COL32(255, 0, 0, a), IM_COL32(255, 255, 0, a), IM_COL32(0, 255, 0, a), IM_COL32(0, 255, 255, a),
            IM_COL32(0, 0, 255, a), IM_COL32(255, 0, 255, a), IM_COL32(255, 0, 0, a) };
        const float seg = (hue_max.y - hue_min.y) / 6.0f;
        for (int i = 0; i < 6; ++i)
            dl->AddRectFilledMultiColor(S(ImVec2(hue_min.x, hue_min.y + seg * i)), S(ImVec2(hue_max.x, hue_min.y + seg * (i + 1))), hues[i], hues[i], hues[i + 1], hues[i + 1]);
        dl->AddRect(S(ImVec2(hue_min.x - 1.0f, hue_min.y - 1.0f)), S(ImVec2(hue_max.x + 1.0f, hue_max.y + 1.0f)), IM_COL32(27, 27, 29, a), 2.0f);
        const float hue_y = hue_min.y + p.h * (hue_max.y - hue_min.y);
        dl->AddRect(S(ImVec2(hue_min.x - 2.0f, hue_y - 2.0f)), S(ImVec2(hue_max.x + 2.0f, hue_y + 2.0f)), black, 1.0f, 0, 2.5f);
        dl->AddRect(S(ImVec2(hue_min.x - 2.0f, hue_y - 2.0f)), S(ImVec2(hue_max.x + 2.0f, hue_y + 2.0f)), white, 1.0f, 0, 1.2f);

        const ImU32 solid = ImGui::ColorConvertFloat4ToU32(ImVec4(p.target[0], p.target[1], p.target[2], alpha_f));
        const ImU32 transparent = ImGui::ColorConvertFloat4ToU32(ImVec4(p.target[0], p.target[1], p.target[2], 0.0f));
        DrawCheckerboard(dl, S(alpha_min), S(alpha_max), a);
        dl->AddRectFilledMultiColor(S(alpha_min), S(alpha_max), transparent, solid, solid, transparent);
        dl->AddRect(S(ImVec2(alpha_min.x - 1.0f, alpha_min.y - 1.0f)), S(ImVec2(alpha_max.x + 1.0f, alpha_max.y + 1.0f)), IM_COL32(27, 27, 29, a), 2.0f);
        const float alpha_x = alpha_min.x + p.target[3] * (alpha_max.x - alpha_min.x);
        dl->AddRect(S(ImVec2(alpha_x - 2.0f, alpha_min.y - 2.0f)), S(ImVec2(alpha_x + 2.0f, alpha_max.y + 2.0f)), black, 1.0f, 0, 2.5f);
        dl->AddRect(S(ImVec2(alpha_x - 2.0f, alpha_min.y - 2.0f)), S(ImVec2(alpha_x + 2.0f, alpha_max.y + 2.0f)), white, 1.0f, 0, 1.2f);

        const ImVec2 swatch_min(alpha_min.x, alpha_max.y + 12.0f);
        const ImVec2 swatch_max(swatch_min.x + 30.0f, swatch_min.y + 14.0f);
        DrawCheckerboard(dl, S(swatch_min), S(swatch_max), a);
        dl->AddRectFilled(S(swatch_min), S(swatch_max), ImGui::ColorConvertFloat4ToU32(ImVec4(p.target[0], p.target[1], p.target[2], p.target[3] * alpha_f)), 2.0f);
        dl->AddRect(S(swatch_min), S(swatch_max), IM_COL32(27, 27, 29, a), 2.0f);

        char hex[16];
        std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", static_cast<int>(p.target[0] * 255.0f + 0.5f), static_cast<int>(p.target[1] * 255.0f + 0.5f), static_cast<int>(p.target[2] * 255.0f + 0.5f));
        char alpha_text[16];
        std::snprintf(alpha_text, sizeof(alpha_text), "%d%%", static_cast<int>(p.target[3] * 100.0f + 0.5f));
        ImFont* font = Theme::TitleFont();
        dl->AddText(font, 12.0f, S(ImVec2(swatch_max.x + 10.0f, swatch_min.y)), IM_COL32(205, 205, 210, a), hex);
        const ImVec2 at = font->CalcTextSizeA(12.0f, 1000.0f, 0.0f, alpha_text);
        dl->AddText(font, 12.0f, S(ImVec2(alpha_max.x - at.x, swatch_min.y)), IM_COL32(88, 88, 94, a), alpha_text);
    }

    bool AnyPopupActive()
    {
        for (int i = 0; i < kPopupCount; ++i)
            if (g.popup_open[i] || g.popup_fade[i] > 0.005f)
                return true;
        return g.picker.open;
    }

    void ClosePopups(int keep)
    {
        for (int i = 0; i < kPopupCount; ++i)
        {
            if (i == keep)
                continue;
            if (g.popup_open[i])
                ClosePickerOwnedByPopup(i);
            g.popup_open[i] = false;
        }
    }

    bool PopupShell(const ImVec2& min, const ImVec2& size, float alpha_f)
    {
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const ImVec2 max(min.x + size.x, min.y + size.y);
        dl->AddRectFilled(ImVec2(min.x + 4.0f, min.y + 5.0f), ImVec2(max.x + 4.0f, max.y + 5.0f), IM_COL32(0, 0, 0, static_cast<int>(90.0f * alpha_f)), 3.0f);
        dl->AddRectFilled(min, max, IM_COL32(14, 14, 14, static_cast<int>(255.0f * alpha_f)), 3.0f);
        dl->AddRect(min, max, IM_COL32(27, 27, 29, static_cast<int>(235.0f * alpha_f)), 3.0f);
        return MouseIn(min, max);
    }

    void PopupToggle(const ImVec2& popup_min, float popup_width, const char* label, float y, bool& value, float& fade, float alpha_f, bool interactive, float dt)
    {
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const int pa = static_cast<int>(255.0f * alpha_f);
        const ImVec2 hit_min(popup_min.x + 16.0f, popup_min.y + y - 6.0f);
        const ImVec2 hit_max(hit_min.x + popup_width - 32.0f, hit_min.y + 26.0f);
        bool hovered = false;
        if (interactive)
        {
            hovered = MouseIn(hit_min, hit_max);
            if (hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                value = !value;
        }
        fade += ((value ? 1.0f : 0.0f) - fade) * Step(dt, 12.0f);
        const float on = Smooth(fade);
        const ImVec2 toggle_min(popup_min.x + popup_width - 41.0f, popup_min.y + y - 2.0f);
        const ImVec2 toggle_size(25.0f, 15.0f);
        const int track_r = static_cast<int>(32.0f + (Theme::AccentR + 6 - 32.0f) * on);
        const int track_g = static_cast<int>(32.0f + (Theme::AccentG + 6 - 32.0f) * on);
        const int track_b = static_cast<int>(34.0f + (Theme::AccentB - 34.0f) * on);
        const int knob = static_cast<int>(86.0f + (10.0f - 86.0f) * on);
        const float knob_x = toggle_min.x + 7.5f + (toggle_size.x - 15.0f) * on;
        dl->AddText(Theme::TitleFont(), 12.0f, ImVec2(popup_min.x + 16.0f, popup_min.y + y), IM_COL32(205, 205, 210, pa), label);
        dl->AddRectFilled(toggle_min, ImVec2(toggle_min.x + toggle_size.x, toggle_min.y + toggle_size.y), IM_COL32(ImMin(track_r, 255), ImMin(track_g, 255), track_b, pa), toggle_size.y * 0.5f);
        dl->AddCircleFilled(ImVec2(knob_x, toggle_min.y + toggle_size.y * 0.5f), hovered ? 5.0f : 4.6f, IM_COL32(knob, knob, knob, pa), 24);
    }

    void PopupSelect(const ImVec2& popup_min, float popup_width, const char* label, const char* const* options, int option_count, int& selected,
                     bool& open, float& fade, float label_y, float box_y, float alpha_f, bool interactive, float dt)
    {
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        ImFont* title_font = Theme::TitleFont();
        ImFont* medium_font = Theme::TextFont();
        const int pa = static_cast<int>(255.0f * alpha_f);
        const ImVec2 box_min(popup_min.x + 16.0f, popup_min.y + box_y);
        const ImVec2 box_max(popup_min.x + popup_width - 16.0f, popup_min.y + box_y + 29.0f);
        const float item_h = 23.0f;
        selected = std::clamp(selected, 0, option_count - 1);
        dl->AddText(title_font, 12.0f, ImVec2(popup_min.x + 16.0f, popup_min.y + label_y), IM_COL32(205, 205, 210, pa), label);

        const bool box_hovered = interactive && MouseIn(box_min, box_max);
        if (box_hovered)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (box_hovered && io.MouseClicked[0])
            open = !open;
        if (open && io.MouseClicked[0] && !box_hovered)
        {
            const ImVec2 list_min(box_min.x, box_max.y + 4.0f);
            const ImVec2 list_max(box_max.x, list_min.y + 10.0f + item_h * option_count);
            if (!MouseIn(list_min, list_max))
                open = false;
        }
        if (!interactive)
            open = false;
        fade += ((open ? 1.0f : 0.0f) - fade) * Step(dt, 9.0f);
        if (fade < 0.01f) fade = 0.0f;
        if (fade > 0.99f) fade = 1.0f;

        dl->AddRectFilled(box_min, box_max, IM_COL32(22, 22, 22, pa), 2.0f);
        dl->AddText(medium_font, 12.0f, ImVec2(box_min.x + 10.0f, box_min.y + 8.0f), IM_COL32(205, 205, 210, pa), options[selected]);
        dl->AddText(Theme::IconFont(), 11.0f, ImVec2(box_max.x - 18.0f, box_min.y + 9.0f), Theme::AccentA(pa), ICON_CHEVRON);

        const float eased = Smooth(fade);
        if (eased <= 0.005f)
            return;
        const float slide = (1.0f - eased) * -7.0f;
        const ImVec2 draw_min(box_min.x, box_max.y + 4.0f + slide);
        const ImVec2 draw_max(box_max.x, draw_min.y + 10.0f + item_h * option_count);
        const ImVec2 visible_max(draw_max.x, draw_min.y + (10.0f + item_h * option_count) * eased);
        const int da = static_cast<int>(255.0f * alpha_f * eased);
        dl->AddRectFilled(draw_min, visible_max, IM_COL32(24, 24, 24, da), 3.0f);
        dl->AddRect(draw_min, visible_max, IM_COL32(36, 36, 36, da), 3.0f, 0, 1.0f);
        dl->PushClipRect(draw_min, visible_max, true);
        for (int i = 0; i < option_count; ++i)
        {
            const ImVec2 item_min(draw_min.x + 6.0f, draw_min.y + 5.0f + item_h * i);
            const ImVec2 item_max(draw_max.x - 6.0f, item_min.y + item_h);
            if (item_max.y > visible_max.y)
                continue;
            const bool item_hovered = interactive && open && MouseIn(item_min, item_max);
            const bool item_selected = i == selected;
            if (item_selected || item_hovered)
                dl->AddRectFilled(item_min, item_max, item_selected ? IM_COL32(31, 31, 31, da) : IM_COL32(28, 28, 28, da), 2.0f);
            const int tc = (item_selected || item_hovered) ? 235 : 84;
            dl->AddText(medium_font, 12.0f, ImVec2(item_min.x + 10.0f, item_min.y + 5.0f), IM_COL32(tc, tc, tc + 4 > 255 ? 255 : tc + 4, da), options[i]);
            if (item_hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (item_hovered && io.MouseClicked[0])
            {
                selected = i;
                open = false;
            }
        }
        dl->PopClipRect();
    }

    void PopupSlider(const ImVec2& popup_min, float popup_width, const char* label, float label_y, float track_y, float& display, float& value,
                     bool& dragging, float max_value, const char* format, float alpha_f, bool interactive, float dt, float min_value = 0.f)
    {
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        ImFont* title_font = Theme::TitleFont();
        const int pa = static_cast<int>(255.0f * alpha_f);
        const ImVec2 track_min(popup_min.x + 16.0f, popup_min.y + track_y);
        const ImVec2 track_max(popup_min.x + popup_width - 16.0f, popup_min.y + track_y + 5.0f);
        bool hovered = false;
        if (interactive)
        {
            hovered = MouseIn(ImVec2(track_min.x, track_min.y - 10.0f), ImVec2(track_max.x, track_min.y + 14.0f));
            if (hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                dragging = true;
        }
        if (!io.MouseDown[ImGuiMouseButton_Left] || !interactive)
            dragging = false;
        if (dragging)
        {
            const float width = track_max.x - track_min.x;
            value = min_value + ImClamp(width > 0.0f ? (io.MousePos.x - track_min.x) / width : 0.0f, 0.0f, 1.0f) * (max_value - min_value);
        }
        display += (value - display) * Step(dt, 18.0f);
        if (std::fabs(display - value) < 0.01f)
            display = value;

        char value_text[32];
        ImFormatString(value_text, IM_ARRAYSIZE(value_text), format, display);
        const ImVec2 value_size = title_font->CalcTextSizeA(12.0f, 1000.0f, 0.0f, value_text);
        dl->AddText(title_font, 12.0f, ImVec2(popup_min.x + 16.0f, popup_min.y + label_y), IM_COL32(205, 205, 210, pa), label);
        dl->AddText(title_font, 12.0f, ImVec2(popup_min.x + popup_width - 16.0f - value_size.x, popup_min.y + label_y), IM_COL32(88, 88, 94, pa), value_text);
        dl->AddRectFilled(track_min, track_max, IM_COL32(24, 24, 24, pa), 2.5f);
        const float t = max_value > min_value ? ImClamp((display - min_value) / (max_value - min_value), 0.0f, 1.0f) : 0.0f;
        const float fill_x = track_min.x + (track_max.x - track_min.x) * t;
        if (fill_x > track_min.x + 0.5f)
            dl->AddRectFilled(track_min, ImVec2(fill_x, track_max.y), Theme::AccentA(pa), 2.5f);
        dl->AddCircleFilled(ImVec2(fill_x, track_min.y + 2.5f), hovered || dragging ? 7.5f : 7.0f, IM_COL32(44, 44, 44, pa), 24);
    }

    void ColorRing(ImDrawList* dl, const ImVec2& center, float* color, int owner, float& hover_fade, float alpha_f, bool interactive, float dt, const ImVec2& picker_anchor)
    {
        bool hovered = false;
        if (interactive)
        {
            hovered = MouseIn(ImVec2(center.x - 11.0f, center.y - 11.0f), ImVec2(center.x + 11.0f, center.y + 11.0f));
            if (hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                TogglePicker(color, owner, picker_anchor);
        }
        hover_fade += (((hovered || (g.picker.open && g.picker.owner == owner)) ? 1.0f : 0.0f) - hover_fade) * Step(dt, 12.0f);
        const float hover = Smooth(hover_fade);
        const int pa = static_cast<int>(255.0f * alpha_f);
        const ImU32 fill = ImGui::ColorConvertFloat4ToU32(ImVec4(color[0], color[1], color[2], alpha_f));
        const int ring_r = static_cast<int>(color[0] * 255.0f + (255.0f - color[0] * 255.0f) * hover);
        const int ring_g = static_cast<int>(color[1] * 255.0f + (255.0f - color[1] * 255.0f) * hover);
        const int ring_b = static_cast<int>(color[2] * 255.0f + (255.0f - color[2] * 255.0f) * hover);
        dl->AddCircleFilled(center, 4.4f, fill, 24);
        dl->AddCircle(center, 7.8f, IM_COL32(ring_r, ring_g, ring_b, pa), 24, 1.5f);
    }

    void PopupColorRow(const ImVec2& popup_min, const ImVec2& popup_max, const char* label, float y, float* color, int owner,
                       float& hover_fade, float alpha_f, bool interactive, float dt)
    {
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        dl->AddText(Theme::TitleFont(), 12.0f, ImVec2(popup_min.x + 16.0f, popup_min.y + y), IM_COL32(205, 205, 210, static_cast<int>(255.0f * alpha_f)), label);
        const ImVec2 center(popup_max.x - 23.0f, popup_min.y + y + 5.0f);
        ColorRing(dl, center, color, owner, hover_fade, alpha_f, interactive, dt, ImVec2(popup_max.x + 10.0f, center.y - 18.0f));
    }

    struct RowSpec
    {
        const char* label;
        bool* value;
        int popup;
    };

    bool DrawSegment(const ImVec2& min, const ImVec2& size, const char* const* labels, int count, int& selected, float& anim,
                     float* hover, float alpha, bool interactive, float dt)
    {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImFont* font = Theme::TitleFont();
        const int a = static_cast<int>(255.0f * alpha);
        const ImVec2 max(min.x + size.x, min.y + size.y);
        const float seg_w = size.x / count;
        bool changed = false;

        dl->AddRectFilled(min, max, IM_COL32(20, 20, 22, a), size.y * 0.5f);
        dl->AddRect(min, max, IM_COL32(30, 30, 34, a), size.y * 0.5f, 0, 1.0f);

        anim += (static_cast<float>(selected) - anim) * Step(dt, 14.0f);
        const ImVec2 hi_min(min.x + 2.0f + anim * seg_w, min.y + 2.0f);
        const ImVec2 hi_max(hi_min.x + seg_w - 4.0f, max.y - 2.0f);
        dl->AddRectFilled(hi_min, hi_max, Theme::AccentA(static_cast<int>(48.0f * alpha)), (size.y - 4.0f) * 0.5f);
        dl->AddRect(hi_min, hi_max, Theme::AccentA(static_cast<int>(150.0f * alpha)), (size.y - 4.0f) * 0.5f, 0, 1.0f);

        for (int i = 0; i < count; ++i)
        {
            const ImVec2 s_min(min.x + seg_w * i, min.y);
            const ImVec2 s_max(s_min.x + seg_w, max.y);
            const bool hovered = interactive && MouseIn(s_min, s_max);
            if (hovered)
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && selected != i)
            {
                selected = i;
                changed = true;
            }
            hover[i] += ((hovered ? 1.0f : 0.0f) - hover[i]) * Step(dt, 14.0f);
            const float active = 1.0f - std::fmin(std::fabs(anim - i), 1.0f);
            const int c = static_cast<int>(110.0f + 125.0f * std::fmax(active, hover[i] * 0.6f));
            const ImVec2 ts = font->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, labels[i]);
            dl->AddText(font, 12.0f, ImVec2(std::floor(s_min.x + (seg_w - ts.x) * 0.5f), std::floor(min.y + (size.y - ts.y) * 0.5f)),
                        IM_COL32(c, c, c + 5 > 255 ? 255 : c + 5, a), labels[i]);
        }
        return changed;
    }

    void DrawVisualPopup(int index, const ImVec2& gear_center, bool gear_hovered, bool gear_clicked, float content_alpha, bool content_interactive, float dt)
    {
        g.popup_fade[index] += ((g.popup_open[index] ? 1.0f : 0.0f) - g.popup_fade[index]) * Step(dt, 13.0f);
        if (g.popup_fade[index] < 0.01f)
            g.popup_fade[index] = 0.0f;
        if (g.popup_fade[index] <= 0.0f)
            return;

        auto& v = config.Visuals;
        const float eased = Smooth(g.popup_fade[index]);
        const float alpha_f = content_alpha * eased;
        const float slide = (1.0f - eased) * -8.0f;
        const float box_extra = index == 0 ? g.box_type_fade * 90.0f : 0.0f;
        const float skel_extra = index == 1 ? g.skeleton_type_fade * 90.0f : 0.0f;
        const float health_extra = index == 2 ? g.health_side_fade * 110.0f : 0.0f;
        const float name_extra = index == 3 ? g.name_side_fade * 110.0f : 0.0f;
        const float weapon_extra = index == 4 ? g.weapon_side_fade * 110.0f : 0.0f;
        Structs::EspGroup& group = EditedEspGroup();
        ImVec2 size;
        if (index == 0)      size = ImVec2(248.0f, 306.0f + box_extra);
        else if (index == 1) size = ImVec2(212.0f, (EditedEspGroup().SkeletonVisCheck ? 216.0f : 186.0f) + skel_extra);
        else if (index == 2) size = ImVec2(212.0f, 136.0f + health_extra);
        else if (index == 3) size = ImVec2(212.0f, 122.0f + name_extra);
        else if (index == 5) size = ImVec2(212.0f, 64.0f);
        else if (index == 6) size = ImVec2(212.0f, 78.0f);
        else                 size = ImVec2(212.0f, 122.0f + weapon_extra);
        const ImVec2 min(gear_center.x + 10.0f, gear_center.y + 10.0f + slide);
        const ImVec2 max(min.x + size.x, min.y + size.y);
        const bool popup_hovered = PopupShell(min, size, alpha_f);
        const bool interactive = content_interactive && g.popup_open[index];

        if (index == 0)
        {
            PopupColorRow(min, max, "Box Color", 22.0f, group.BoxColor, kOwnerBox, g.swatch_hover_fade[0], alpha_f, interactive, dt);
            PopupToggle(min, size.x, "Outline", 52.0f, v.BoxOutline, g.box_toggle_fade[0], alpha_f, interactive, dt);
            PopupToggle(min, size.x, "Filled", 82.0f, v.BoxFilled, g.box_toggle_fade[1], alpha_f, interactive, dt);
            static const char* box_types[] = { "Normal Box", "Corner Box", "3D Box" };
            PopupSelect(min, size.x, "Box Type", box_types, 3, v.BoxType, g.box_type_open, g.box_type_fade, 122.0f, 148.0f, alpha_f, interactive, dt);
            const float rounding_y = 196.0f + box_extra;
            PopupSlider(min, size.x, "Rounding Box", rounding_y, rounding_y + 24.0f, g.box_rounding_value, v.BoxRounding,
                        g.box_rounding_dragging, 10.0f, "%.1f", alpha_f, interactive, dt);
            const float thickness_y = rounding_y + 46.0f;
            PopupSlider(min, size.x, "Box Thickness", thickness_y, thickness_y + 24.0f, g.box_thickness_value, v.BoxThickness,
                        g.box_thickness_dragging, 4.0f, "%.1f", alpha_f, interactive, dt);
            if (v.BoxThickness < 0.5f)
                v.BoxThickness = 0.5f;
        }
        else if (index == 1)
        {
            PopupToggle(min, size.x, "Vis Check", 20.0f, group.SkeletonVisCheck,
                        g.skeleton_vischeck_fade, alpha_f, interactive, dt);

            if (group.SkeletonVisCheck)
            {
                PopupColorRow(min, max, "Visible", 50.0f, group.SkeletonColor,
                              kOwnerSkeleton, g.swatch_hover_fade[1], alpha_f, interactive, dt);
                PopupColorRow(min, max, "Hidden", 80.0f, group.SkeletonHiddenColor,
                              kOwnerSkeletonHidden, g.swatch_hover_fade[2], alpha_f, interactive, dt);
            }
            else
            {
                PopupColorRow(min, max, "Color", 50.0f, group.SkeletonColor,
                              kOwnerSkeleton, g.swatch_hover_fade[1], alpha_f, interactive, dt);
            }

            const float type_y    = group.SkeletonVisCheck ? 110.0f : 80.0f;
            const float select_y  = type_y + 22.0f;
            const float thick_y   = (group.SkeletonVisCheck ? 174.0f : 144.0f) + skel_extra;

            static const char* skeleton_types[] = { "Normal", "Flat", "Joints" };
            PopupSelect(min, size.x, "Skeleton Type", skeleton_types, 3, v.SkeletonType,
                        g.skeleton_type_open, g.skeleton_type_fade,
                        type_y, select_y, alpha_f, interactive, dt);
            PopupSlider(min, size.x, "Skeleton Thickness", thick_y, thick_y + 22.0f,
                        g.skeleton_thickness_value, v.SkeletonThickness,
                        g.skeleton_thickness_dragging, 4.0f, "%.1f", alpha_f, interactive, dt);
        }
        else if (index == 2)
        {
            static const char* sides[] = { "Top", "Bottom", "Left", "Right" };
            PopupSelect(min, size.x, "Side", sides, 4, group.HealthSide, g.health_side_open, g.health_side_fade,
                        20.0f, 42.0f, alpha_f, interactive, dt);
            const float gap_y = 82.0f + health_extra;
            PopupSlider(min, size.x, "Distance", gap_y, gap_y + 22.0f, g.health_gap_value, group.HealthGap,
                        g.health_gap_dragging, 20.f, "%.0f px", alpha_f, interactive, dt);
            group.HealthGap = std::isfinite(group.HealthGap) ? std::clamp(group.HealthGap, 0.f, 20.f) : 2.f;
        }
        else if (index == 3)
        {
            PopupColorRow(min, max, "Color", 20.0f, group.NameColor, kOwnerName, g.name_swatch_hover, alpha_f, interactive, dt);
            static const char* sides[] = { "Top", "Bottom", "Left", "Right" };
            PopupSelect(min, size.x, "Side", sides, 4, group.NameSide, g.name_side_open, g.name_side_fade,
                        50.0f, 72.0f, alpha_f, interactive, dt);
        }
        else if (index == 5)
        {
            PopupToggle(min, size.x, "Molotov Radius", 24.0f, config.Misc.UtilityTimers.MolotovRadius,
                        g.molotov_radius_fade, alpha_f, interactive, dt);
        }
        else if (index == 6)
        {
            PopupSlider(min, size.x, "Radius", 20.f, 44.f, g.head_size_value, group.HeadSize,
                        g.head_size_dragging, 20.f, "%.1f", alpha_f, interactive, dt, 1.f);
            group.HeadSize = std::isfinite(group.HeadSize) ? std::clamp(group.HeadSize, 1.f, 20.f) : 6.f;
        }
        else
        {
            PopupToggle(min, size.x, "Show as icon", 24.0f, group.WeaponIcon, g.weapon_icon_fade, alpha_f, interactive, dt);
            static const char* sides[] = { "Top", "Bottom", "Left", "Right" };
            PopupSelect(min, size.x, "Side", sides, 4, group.WeaponSide, g.weapon_side_open, g.weapon_side_fade,
                        50.0f, 72.0f, alpha_f, interactive, dt);
        }

        if (g.popup_open[index] && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !popup_hovered && !gear_hovered && !gear_clicked && !g.picker_hovered)
        {
            g.popup_open[index] = false;
            ClosePickerOwnedByPopup(index);
        }
        if (!g.popup_open[index])
        {
            if (index == 0) g.box_type_open = false;
            if (index == 1) g.skeleton_type_open = false;
            if (index == 2) g.health_side_open = false;
            if (index == 3) g.name_side_open = false;
            if (index == 4) g.weapon_side_open = false;
        }
    }

    void DrawRows(const ImVec2& child_min, const char* id_prefix, const RowSpec* rows, int count, float* toggle_fade, float* hover_fade,
                  float content_alpha, bool content_interactive, float dt)
    {
        for (int i = 0; i < count; ++i)
        {
            const RowSpec& row = rows[i];
            const float row_y = child_min.y + 48.0f + i * 27.0f;
            const int popup = row.popup;
            const bool popup_row = popup >= 0;
            const bool this_popup_active = popup_row && (g.popup_open[popup] || g.popup_fade[popup] > 0.005f);
            const bool row_interactive = content_interactive && (!AnyPopupActive() || this_popup_active);

            char id[64];
            ImFormatString(id, IM_ARRAYSIZE(id), "##%s_%d", id_prefix, i);
            sigma::checkbox(id, row.label, ImVec2(child_min.x + 16.0f, row_y - 9.0f), ImVec2(263.0f, 29.0f), ImVec2(child_min.x + 13.0f, row_y),
                            ImVec2(child_min.x + 248.0f, row_y - 2.0f), *row.value, toggle_fade[i], hover_fade[i], 13.0f, false, content_alpha,
                            row_interactive && !popup_row, popup_row);
            if (!popup_row)
                continue;

            const ImVec2 marker_center(child_min.x + 233.5f, row_y + 4.0f);
            const float marker_half = 12.0f;
            bool marker_hovered = false;
            bool marker_clicked = false;
            if (content_interactive)
            {
                marker_hovered = MouseIn(ImVec2(marker_center.x - marker_half, marker_center.y - marker_half), ImVec2(marker_center.x + marker_half, marker_center.y + marker_half));
                marker_clicked = marker_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
                if (marker_hovered)
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }

            const bool checkbox_hovered = row_interactive && !marker_hovered &&
                (MouseIn(ImVec2(child_min.x + 16.0f, row_y - 9.0f), ImVec2(child_min.x + 214.0f, row_y + 20.0f)) ||
                 MouseIn(ImVec2(child_min.x + 246.0f, row_y - 8.0f), ImVec2(child_min.x + 282.0f, row_y + 19.0f)));
            if (checkbox_hovered)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    *row.value = !*row.value;
            }
            hover_fade[i] += ((checkbox_hovered ? 1.0f : 0.0f) - hover_fade[i]) * Step(dt, 14.0f);

            if (!content_interactive)
                g.popup_open[popup] = false;
            if (marker_clicked)
            {
                const bool next_open = !g.popup_open[popup];
                ClosePopups(popup);
                if (!next_open)
                    ClosePickerOwnedByPopup(popup);
                g.popup_open[popup] = next_open;
            }
            g.gear_hover_fade[popup] += (((marker_hovered || g.popup_open[popup]) ? 1.0f : 0.0f) - g.gear_hover_fade[popup]) * Step(dt, 14.0f);
            const float gear_hover = Smooth(g.gear_hover_fade[popup]);
            const int gear_rgb = static_cast<int>(118.0f + (255.0f - 118.0f) * gear_hover);
            const int gear_alpha = static_cast<int>((150.0f + 55.0f * gear_hover) * content_alpha);
            ImGui::GetBackgroundDrawList()->AddText(Theme::IconFont(), 13.5f, ImVec2(child_min.x + 227.0f, row_y - 3.0f),
                                                    IM_COL32(gear_rgb, gear_rgb, gear_rgb + 6 > 255 ? 255 : gear_rgb + 6, gear_alpha), ICON_GEAR);
            DrawVisualPopup(popup, marker_center, marker_hovered, marker_clicked, content_alpha, content_interactive, dt);
        }
    }

    inline float WrapDegrees(float angle)
    {
        angle = std::fmod(angle + 180.0f, 360.0f);
        return (angle < 0.0f ? angle + 360.0f : angle) - 180.0f;
    }

    void DrawPreview(const ImVec2& min, const ImVec2& size, float alpha, bool interactive, float dt)
    {
        sigma::child(min, size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), alpha);
        if (alpha <= 0.005f)
            return;

        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 area_min(min.x + 2.0f, min.y + 6.0f);
        const ImVec2 area_size(size.x - 4.0f, size.y - 12.0f);
        const ImVec2 area_max(area_min.x + area_size.x, area_min.y + area_size.y);
        const bool hovered = interactive && MouseIn(area_min, area_max);

        bool on_esp_element = false;
        if (g.esp_drag_el >= 0) { on_esp_element = true; }
        else if (g.esp_layout.valid)
        {
            for (int el = 0; el < EspDraw::EspLayout::kElCount; ++el)
            {
                if (!g.esp_layout.shown[el]) continue;
                if (MouseIn(ImVec2(g.esp_layout.min[el].x - 3.f, g.esp_layout.min[el].y - 3.f),
                            ImVec2(g.esp_layout.max[el].x + 3.f, g.esp_layout.max[el].y + 3.f)))
                { on_esp_element = true; break; }
            }
        }
        if (hovered && !on_esp_element && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            g.preview_resetting = true;
            g.preview_velocity = 0.0f;
        }
        else if (hovered && !on_esp_element && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            g.preview_dragging = true;
            g.preview_resetting = false;
        }
        if (!interactive || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
            g.preview_dragging = false;

        const float frame_dt = io.DeltaTime > 0.0f ? io.DeltaTime : 1.0f / 60.0f;
        if (g.preview_dragging)
        {
            const float delta = io.MouseDelta.x * 0.6f;
            g.preview_yaw -= delta;
            g.preview_velocity += (-delta / frame_dt - g.preview_velocity) * 0.5f;
        }
        else if (g.preview_resetting)
        {
            const float diff = WrapDegrees(-22.0f - g.preview_yaw);
            g.preview_yaw += diff * Step(dt, 10.0f);
            if (std::fabs(diff) < 0.1f)
            {
                g.preview_yaw = -22.0f;
                g.preview_resetting = false;
            }
        }
        else if (std::fabs(g.preview_velocity) > 1.0f)
        {
            g.preview_yaw += g.preview_velocity * frame_dt;
            g.preview_velocity *= std::exp(-frame_dt * 4.5f);
        }
        else
        {
            g.preview_velocity = 0.0f;
        }
        g.preview_yaw = WrapDegrees(g.preview_yaw);
        if (hovered || g.preview_dragging)
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

        g.idle_t += frame_dt;
        const bool idle = !g.preview_dragging && !g.preview_resetting && std::fabs(g.preview_velocity) < 2.0f;
        g.preview_idle += ((idle ? 1.0f : 0.0f) - g.preview_idle) * Step(frame_dt, 3.0f);
        const float sway_yaw = 10.0f * std::sin(g.idle_t * 0.22f) * g.preview_idle;
        const bool t_side = g.esp_group == 0;
        ModelPreview::SetModel(t_side ? ModelPreview::kModelT : ModelPreview::kModelCT);
        ModelPreview::SetIdle(g.idle_t, std::max(g.preview_idle, 0.35f));
        ModelPreview::SetCamera(g.preview_yaw + sway_yaw, g.preview_pitch, area_size);
        const ImTextureID model = ModelPreview::Render();

        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        dl->PushClipRect(area_min, area_max, true);
        if (model != ImTextureID_Invalid)
        {
            const int a = static_cast<int>(255.0f * alpha);
            dl->AddCallback(ModelPreview::PremultipliedBlend, nullptr);
            dl->AddImage(model, area_min, area_max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(a, a, a, a));
            dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
        }
        else
        {
            const char* err = ModelPreview::Error();
            const char* msg = err ? err : "preview model unavailable";
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%s", msg);
            ImFont* font = Theme::TextFont();
            const ImVec2 ts = font->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, buf);
            dl->AddText(font, 11.0f, ImVec2(area_min.x + (area_size.x - ts.x) * 0.5f, area_min.y + (area_size.y - ts.y) * 0.5f),
                        Theme::TextDim, buf);
        }

        Structs::EspGroup& group = EditedEspGroup();
        const bool show_esp = config.Visuals.Enabled && group.Enabled;
        if (show_esp)
        {
            const int team = t_side ? 2 : 3;
            const float esp_alpha = alpha;

            EspDraw::BoneScreen screen[kBoneSlots]{};
            auto projectBone = [&](int id)
            {
                const ModelPreview::Vec w = ModelPreview::Bone(id);
                if (w.IsZero())
                    return;
                ImVec2 pt;
                if (ModelPreview::Project(w, area_min, pt))
                    screen[id] = { true, pt };
            };
            static constexpr int kPreviewBones[] = {
                (int)BoneID::Pelvis, (int)BoneID::Spine1, (int)BoneID::Spine2, (int)BoneID::Neck, (int)BoneID::Head,
                (int)BoneID::LeftShoulder, (int)BoneID::LeftElbow, (int)BoneID::LeftHand,
                (int)BoneID::RightShoulder, (int)BoneID::RightElbow, (int)BoneID::RightHand,
                (int)BoneID::LeftHip, (int)BoneID::LeftKnee, (int)BoneID::LeftFootHeel,
                (int)BoneID::RightHip, (int)BoneID::RightKnee, (int)BoneID::RightFootHeel,
            };
            for (int id : kPreviewBones)
                projectBone(id);
            projectBone(EspDraw::ToeLeft(team));
            projectBone(EspDraw::ToeRight(team));

            const ModelPreview::Vec pelvisW = ModelPreview::Bone((int)BoneID::Pelvis);
            const ModelPreview::Vec headW = ModelPreview::Bone((int)BoneID::Head);
            ImVec2 feet, headTop;
            ModelPreview::Vec feetW(pelvisW.x, pelvisW.y, 0.0f);
            ModelPreview::Vec headTopW(headW.x, headW.y, headW.z + 8.2f);
            const bool haveFeet = ModelPreview::Project(feetW, area_min, feet);
            const bool haveHead = ModelPreview::Project(headTopW, area_min, headTop);
            if (haveFeet && haveHead)
            {
                EspDraw::PlayerDraw d;
                d.group = &group;
                d.team = team;
                const float health_phase = std::sin(g.idle_t * 1.1f) * 0.5f + 0.5f;
                d.health = static_cast<int>(15.0f + health_phase * 85.0f + 0.5f);
                d.headTop = headTop;
                d.feet = feet;
                const auto& headScreen = screen[(int)BoneID::Head];
                if (headScreen.valid)
                    d.headPixelsPerUnit = std::hypot(headTop.x - headScreen.pos.x, headTop.y - headScreen.pos.y) / 8.2f;
                d.bones = screen;
                d.box3d = nullptr;
                d.boxColor = Theme::ToU32(group.BoxColor, esp_alpha);
                d.skeletonColor = Theme::ToU32(group.SkeletonColor, esp_alpha);
                d.alpha = esp_alpha;
                d.name = "Preview";
                d.weaponDef = 7;
                d.layoutOut = &g.esp_layout;
                EspDraw::Player(dl, d);

                if (interactive && g.esp_layout.valid)
                {
                    const ImGuiIO& io = ImGui::GetIO();
                    int el_hover = -1;
                    if (g.esp_drag_el < 0 && hovered)
                    {
                        for (int el = 0; el < EspDraw::EspLayout::kElCount; ++el)
                        {
                            if (!g.esp_layout.shown[el]) continue;
                            if (MouseIn(ImVec2(g.esp_layout.min[el].x - 3.f, g.esp_layout.min[el].y - 3.f),
                                        ImVec2(g.esp_layout.max[el].x + 3.f, g.esp_layout.max[el].y + 3.f)))
                            { el_hover = el; break; }
                        }
                    }
                    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                        g.esp_drag_el = -1;
                    if (el_hover >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    {
                        int* targets[3] = { &group.HealthSide, &group.NameSide, &group.WeaponSide };
                        *targets[el_hover] = g.kEspSideDefault[el_hover];
                    }
                    if (el_hover >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                        g.esp_drag_el = el_hover;
                    if (g.esp_drag_el >= 0)
                    {
                        const ImVec2 bmin = g.esp_layout.box_min, bmax = g.esp_layout.box_max;
                        const float hw = std::max(1.f, (bmax.x - bmin.x) * 0.5f);
                        const float hh = std::max(1.f, (bmax.y - bmin.y) * 0.5f);
                        const float dx = (io.MousePos.x - (bmin.x + bmax.x) * 0.5f) / hw;
                        const float dy = (io.MousePos.y - (bmin.y + bmax.y) * 0.5f) / hh;
                        const int newSide = std::fabs(dx) > std::fabs(dy)
                            ? (dx < 0.f ? 2 : 3)
                            : (dy < 0.f ? 0 : 1);
                        int* targets[3] = { &group.HealthSide, &group.NameSide, &group.WeaponSide };
                        *targets[g.esp_drag_el] = newSide;
                        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

                        constexpr float kNear = 2.f, kFar = 16.f;
                        const ImVec2 zones[4][2] = {
                            { ImVec2(bmin.x, bmin.y - kFar), ImVec2(bmax.x, bmin.y - kNear) },
                            { ImVec2(bmin.x, bmax.y + kNear), ImVec2(bmax.x, bmax.y + kFar) },
                            { ImVec2(bmin.x - kFar, bmin.y), ImVec2(bmin.x - kNear, bmax.y) },
                            { ImVec2(bmax.x + kNear, bmin.y), ImVec2(bmax.x + kFar, bmax.y) },
                        };
                        for (int side = 0; side < 4; ++side)
                        {
                            const bool on = side == newSide;
                            dl->AddRectFilled(zones[side][0], zones[side][1],
                                              Theme::WithAlpha(on ? Theme::Accent : IM_COL32(255, 255, 255, 255),
                                                               (on ? 0.30f : 0.08f) * alpha), 2.f);
                            if (on)
                                dl->AddRect(zones[side][0], zones[side][1], Theme::WithAlpha(Theme::Accent, 0.9f * alpha), 2.f, 0, 1.f);
                        }
                    }
                    else if (el_hover >= 0)
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                    const int outlined = g.esp_drag_el >= 0 ? g.esp_drag_el : el_hover;
                    if (outlined >= 0 && g.esp_layout.shown[outlined])
                    {
                        dl->AddRect(ImVec2(g.esp_layout.min[outlined].x - 2.f, g.esp_layout.min[outlined].y - 1.f),
                                    ImVec2(g.esp_layout.max[outlined].x + 2.f, g.esp_layout.max[outlined].y + 1.f),
                                    Theme::WithAlpha(Theme::Accent, 0.9f * alpha), 2.f, 0, 1.f);
                    }
                }
            }
        }
        dl->PopClipRect();
    }

    void DrawVisuals(float content_alpha, bool content_interactive, float dt)
    {
        auto& v = config.Visuals;
        UpdatePickerHover();
        const ImVec2 assist_min = P(81.0f, 70.0f);
        const ImVec2 assist_size(285.0f, 257.0f);
        const ImVec2 filter_min = P(384.0f, 70.0f);
        const ImVec2 filter_size(285.0f, 242.0f);

        sigma::child(assist_min, assist_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(assist_min, assist_size, ICON_PLAYER, "Player ESP", content_alpha);
        static const char* const group_labels[] = { "TT", "CT" };
        if (DrawSegment(ImVec2(assist_min.x + assist_size.x - 14.0f - 128.0f, assist_min.y + 11.0f), ImVec2(128.0f, 22.0f), group_labels, 2,
                        g.esp_group, g.esp_group_anim, g.esp_group_hover, content_alpha, content_interactive && !AnyPopupActive(), dt))
        {
            ClosePopups(-1);
            ClosePicker();
        }
        Structs::EspGroup& group = EditedEspGroup();
        const RowSpec assist_rows[] = {
            { g.esp_group == 0 ? "Show TT" : "Show CT", &group.Enabled, -1 },
            { "Box", &group.Box, 0 },
            { "Skeleton", &group.Skeleton, 1 },
            { "Health Bar", &group.Health, 2 },
            { "Name", &group.Name, 3 },
            { "Weapon", &group.Weapon, 4 },
            { "Head ESP", &group.Head, 6 },
        };
        DrawRows(assist_min, "player_visual", assist_rows, IM_ARRAYSIZE(assist_rows), g.assist_toggle_fade, g.assist_hover_fade, content_alpha, content_interactive, dt);

        sigma::child(filter_min, filter_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(filter_min, filter_size, ICON_SLIDERS, "General", content_alpha);
        const RowSpec filter_rows[] = {
            { "Enable ESP", &v.Enabled, -1 },
            { "Team Check", &v.TeamCheck, -1 },
            { "Visible Enemies Only", &v.VisibleOnly, -1 },
            { "Show Dormant", &v.ShowDormant, -1 },
            { "Game Vis Confirm", &v.VisConfirmSpotted, -1 },
        };
        DrawRows(filter_min, "player_setting", filter_rows, 5, g.filter_toggle_fade, g.filter_hover_fade, content_alpha, content_interactive, dt);
        sigma::slider("Max Distance", filter_min, filter_min.y + 199.0f, filter_min.y + 219.0f, g.max_distance_value, v.MaxDistance,
                      g.max_distance_dragging, 500.0f, "%.0fm", content_alpha, content_interactive && !AnyPopupActive());

        DrawPreview(P(690.0f, 70.0f), ImVec2(210.0f, 400.0f), content_alpha, content_interactive && !AnyPopupActive() && !g.picker_hovered, dt);
    }

    void RefreshProfiles()
    {
        std::string error;
        g.cfg_profiles = ConfigProfiles::List(error);
        g.cfg_refresh = false;
        if (std::find(g.cfg_profiles.begin(), g.cfg_profiles.end(), g.cfg_selected) == g.cfg_profiles.end()) {
            const std::string& active = ConfigProfiles::ActiveProfile();
            const bool activeListed = std::find(g.cfg_profiles.begin(), g.cfg_profiles.end(), active) != g.cfg_profiles.end();
            g.cfg_selected = activeListed ? active : (g.cfg_profiles.empty() ? std::string{} : g.cfg_profiles.front());
        }
        g.cfg_scroll = std::clamp(g.cfg_scroll, 0, std::max(0, static_cast<int>(g.cfg_profiles.size()) - 8));
        if (!error.empty()) { SetStatus(error.c_str()); g.cfg_error = true; }
    }

    void SyncConfigDisplay()
    {
        g.max_distance_value = config.Visuals.MaxDistance;
        g.box_rounding_value = config.Visuals.BoxRounding;
        g.box_thickness_value = config.Visuals.BoxThickness;
        g.skeleton_thickness_value = config.Visuals.SkeletonThickness;
        g.lineup_range_value = config.Misc.Lineups.Range;
    }

    void EnsureConfigState()
    {
        if (g.cfg_state_loaded) return;
        g.cfg_state = ConfigProfiles::LoadState();
        g.cfg_selected = ConfigProfiles::ActiveProfile();
        g.cfg_autosaver.Reset(config);
        g.cfg_state_loaded = true;
    }

    void SetActiveProfile(const std::string& name)
    {
        ConfigProfiles::ActiveProfile() = name;
        g.cfg_state.last = name;
        ConfigProfiles::SaveState(g.cfg_state);
        g.cfg_autosaver.Reset(config);
    }

    void ProfileStatus(const std::string& text, bool error)
    {
        SetStatus(text.c_str());
        g.cfg_error = error;
        g.status_time = 5.f;
    }

    void LoadProfile(const std::string& name)
    {
        std::string error;
        if (ConfigProfiles::Load(name, config, error)) {
            g.cfg_last_loaded = name;
            SyncConfigDisplay();
            SetActiveProfile(name);
            ProfileStatus("Loaded " + name, false);
        } else ProfileStatus(error, true);
    }

    void SaveProfile(const std::string& name)
    {
        std::string error;
        if (ConfigProfiles::Save(name, config, false, error)) {
            SetActiveProfile(name);
            ProfileStatus("Saved " + name, false);
        } else ProfileStatus(error, true);
    }

    void AutoSaveTick(bool flush)
    {
        EnsureConfigState();
        if (!g.cfg_state.autoSave || ConfigProfiles::ActiveProfile().empty()) return;
        std::string error;
        const uint64_t now = GetTickCount64();
        if (g.cfg_autosaver.Tick(config, ConfigProfiles::ActiveProfile(), now, error, flush))
            ProfileStatus("Auto saved " + ConfigProfiles::ActiveProfile(), false);
        else if (!error.empty())
            ProfileStatus("Auto save failed: " + error, true);
    }

    void DrawConfigProfiles(float alpha, bool interactive)
    {
        EnsureConfigState();
        if (g.cfg_refresh) RefreshProfiles();
        constexpr int kRows = 8;
        const ImVec2 min = P(81.f, 70.f), size(820.f, 395.f);
        const float W = size.x;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.f * alpha);
        const std::string& active = ConfigProfiles::ActiveProfile();
        const bool modal = g.cfg_modal != 0;
        const bool live = interactive && !modal;
        auto text = [&](float x, float y, const char* value, ImU32 color, float fontSize = 12.f) {
            bg->AddText(Theme::TextFont(), fontSize, ImVec2(min.x + x, min.y + y), color, value);
        };
        sigma::child(min, size, 3.f, IM_COL32(14,14,14,255), IM_COL32(22,22,22,255), IM_COL32(5,5,5,255), alpha);
        sigma::child_header(min, size, "", "Configs", alpha);
        if (sigma::button("Refresh", ImVec2(min.x + W - 90, min.y + 10), ImVec2(74,24),
                g.button_hover_fade[3], 11.f, alpha, live)) RefreshProfiles();

        const ImVec2 listMin(min.x + 16, min.y + 55), listMax(min.x + W - 16, min.y + 61 + kRows * 28.f);
        bg->AddRectFilled(listMin, listMax, IM_COL32(9,9,10,a), 3.f);
        const int maxScroll = std::max(0, static_cast<int>(g.cfg_profiles.size()) - kRows);
        if (live && MouseIn(listMin, listMax) && ImGui::GetIO().MouseWheel != 0) {
            g.cfg_scroll -= static_cast<int>(ImGui::GetIO().MouseWheel);
            g.cfg_scroll = std::clamp(g.cfg_scroll, 0, maxScroll);
        }
        g.cfg_scroll = std::clamp(g.cfg_scroll, 0, maxScroll);
        for (int row = 0; row < kRows && g.cfg_scroll + row < static_cast<int>(g.cfg_profiles.size()); ++row) {
            const std::string name = g.cfg_profiles[g.cfg_scroll + row];
            const ImVec2 rowMin(listMin.x + 4, listMin.y + 3 + row * 28.f);
            const ImVec2 rowMax(listMax.x - 4, rowMin.y + 27);
            const ImVec2 delMin(rowMax.x - 58, rowMin.y + 4), delMax(rowMax.x - 6, rowMax.y - 4);
            const bool delHovered = live && MouseIn(delMin, delMax);
            const bool hovered = live && MouseIn(rowMin, rowMax) && !delHovered;
            if (hovered || delHovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (hovered && ImGui::IsMouseClicked(0)) {
                const double now = ImGui::GetTime();
                if (g.cfg_last_click_row == g.cfg_scroll + row && now - g.cfg_last_click_time < 0.35)
                    LoadProfile(name);
                g.cfg_last_click_row = g.cfg_scroll + row;
                g.cfg_last_click_time = now;
                g.cfg_selected = name;
            }
            const bool selected = name == g.cfg_selected;
            if (selected || hovered) bg->AddRectFilled(rowMin, rowMax,
                selected ? Theme::AccentA(static_cast<int>(26 * alpha)) : IM_COL32(22,22,24,a), 2.f);
            if (selected) bg->AddRectFilled(ImVec2(rowMin.x, rowMin.y + 5), ImVec2(rowMin.x + 2, rowMax.y - 5), Theme::AccentA(a));
            bg->AddText(Theme::TextFont(), 12.f, ImVec2(rowMin.x + 13, rowMin.y + 7),
                selected ? IM_COL32(232,232,238,a) : IM_COL32(150,150,158,a), name.c_str());
            float tagX = rowMax.x - 72.f;
            auto tag = [&](const char* label, ImU32 color) {
                const ImVec2 ts = Theme::TextFont()->CalcTextSizeA(10.f, FLT_MAX, 0.f, label);
                tagX -= ts.x;
                bg->AddText(Theme::TextFont(), 10.f, ImVec2(tagX, rowMin.y + 8), color, label);
                tagX -= 12.f;
            };
            if (name == active) tag("ACTIVE", Theme::AccentA(a));
            if (g.cfg_state.autoLoad && name == g.cfg_state.last) tag("AUTO LOAD", IM_COL32(90,205,120,a));
            {
                bg->AddRectFilled(delMin, delMax, delHovered ? IM_COL32(60,22,24,a) : IM_COL32(24,16,17,a), 3.f);
                bg->AddRect(delMin, delMax, delHovered ? IM_COL32(220,80,80,a) : IM_COL32(110,45,48,a), 3.f);
                const ImVec2 ts = Theme::TitleFont()->CalcTextSizeA(11.f, FLT_MAX, 0.f, "Del");
                bg->AddText(Theme::TitleFont(), 11.f, ImVec2((delMin.x + delMax.x - ts.x) * 0.5f, (delMin.y + delMax.y - ts.y) * 0.5f),
                    delHovered ? IM_COL32(255,130,130,a) : IM_COL32(220,95,95,a), "Del");
                if (delHovered && ImGui::IsMouseClicked(0)) { g.cfg_modal = 2; g.cfg_delete_target = name; }
            }
        }
        if (g.cfg_profiles.empty())
            bg->AddText(Theme::TextFont(), 12.f, ImVec2(listMin.x + 14, listMin.y + 12), IM_COL32(110,110,120,a),
                        "No configs yet. Press New to save the current settings.");
        if (static_cast<int>(g.cfg_profiles.size()) > kRows) {
            const float span = kRows * 28.f;
            const float thumb = span * kRows / g.cfg_profiles.size();
            const float top = listMin.y + 3 + (span - thumb) * g.cfg_scroll / maxScroll;
            bg->AddRectFilled(ImVec2(listMax.x - 2, top), ImVec2(listMax.x, top + thumb), Theme::AccentA(a), 1.f);
        }

        const float by = 300.f;
        if (sigma::button("New", ImVec2(min.x + 16, min.y + by), ImVec2(150, 32), g.cfg_button_fade[0], 12.f, alpha, live)) {
            g.cfg_modal = 1; g.cfg_modal_focus = true; g.cfg_new_name[0] = '\0'; ++g.cfg_modal_serial;
        }
        if (sigma::button("Load", ImVec2(min.x + 176, min.y + by), ImVec2(150, 32), g.cfg_button_fade[1], 12.f, alpha, live)) {
            if (g.cfg_selected.empty()) ProfileStatus("Select a config first.", true);
            else LoadProfile(g.cfg_selected);
        }
        if (sigma::button("Save", ImVec2(min.x + 336, min.y + by), ImVec2(150, 32), g.cfg_button_fade[2], 12.f, alpha, live)) {
            if (g.cfg_selected.empty()) { g.cfg_modal = 1; g.cfg_modal_focus = true; g.cfg_new_name[0] = '\0'; ++g.cfg_modal_serial; }
            else SaveProfile(g.cfg_selected);
        }

        const bool wasAutoLoad = g.cfg_state.autoLoad, wasAutoSave = g.cfg_state.autoSave;
        const RowSpec toggles[] = { { "Auto load", &g.cfg_state.autoLoad, -1 }, { "Auto save", &g.cfg_state.autoSave, -1 } };
        DrawRows(ImVec2(min.x + W - 300, min.y + 256), "cfg_auto", toggles, 2, g.cfg_toggle_fade, g.cfg_toggle_hover,
                 alpha, live, ImGui::GetIO().DeltaTime);
        if (wasAutoLoad != g.cfg_state.autoLoad || wasAutoSave != g.cfg_state.autoSave) {
            if (!wasAutoSave && g.cfg_state.autoSave) g.cfg_autosaver.Reset(config);
            ConfigProfiles::SaveState(g.cfg_state);
        }

        if (g.status_time > 0) {
            g.status_time -= ImGui::GetIO().DeltaTime;
            bg->AddText(Theme::TextFont(), 11.f, ImVec2(min.x + 16,min.y + 368),
                g.cfg_error ? IM_COL32(230,130,130,a) : IM_COL32(145,195,160,a), g.status, nullptr, W - 32.f);
        }

        if (!modal) return;
        if (!interactive) { g.cfg_modal = 0; return; }
        bg->AddRectFilled(min, ImVec2(min.x + W, min.y + size.y), IM_COL32(0,0,0,static_cast<int>(150 * alpha)), 3.f);
        const ImVec2 boxMin(min.x + W * 0.5f - 170, min.y + 120), boxMax(boxMin.x + 340, boxMin.y + 150);
        bg->AddRectFilled(boxMin, boxMax, IM_COL32(16,16,18,a), 5.f);
        bg->AddRect(boxMin, boxMax, IM_COL32(40,40,46,a), 5.f);
        auto boxText = [&](float x, float y, const char* t, ImU32 c, ImFont* f, float fs) {
            bg->AddText(f, fs, ImVec2(boxMin.x + x, boxMin.y + y), c, t);
        };
        const ImVec2 okPos(boxMin.x + 180, boxMin.y + 100), cancelPos(boxMin.x + 20, boxMin.y + 100);
        const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);
        bool ok = false, cancel = false;

        if (g.cfg_modal == 1) {
            boxText(20, 16, "New config", IM_COL32(235,235,240,a), Theme::TitleFont(), 13.f);
            boxText(20, 34, "Saves the current settings under this name.", IM_COL32(130,130,140,a), Theme::TextFont(), 11.f);
            ImGui::SetNextWindowPos(ImVec2(boxMin.x + 20, boxMin.y + 54));
            ImGui::SetNextWindowSize(ImVec2(300, 30));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9,7));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(26,26,30,a));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220,220,228,a));
            ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(95,95,106,a));
            if (ImGui::Begin("##cfgNewName", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNavFocus)) {
                ImGui::PushID(g.cfg_modal_serial);
                if (g.cfg_modal_focus) { ImGui::SetKeyboardFocusHere(); g.cfg_modal_focus = false; }
                ImGui::SetNextItemWidth(-1.f);
                ok = ImGui::InputTextWithHint("##cfgName", "e.g. Competitive", g.cfg_new_name, sizeof(g.cfg_new_name),
                    ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::PopID();
            }
            ImGui::End(); ImGui::PopStyleColor(3); ImGui::PopStyleVar(4);
            const std::string typed = g.cfg_new_name;
            const char* problem = typed.empty() ? nullptr
                : !ConfigProfiles::ValidName(typed) ? "Use letters, numbers, spaces, - or _ (max 40)."
                : ConfigProfiles::Exists(typed) ? "A config with that name already exists."
                : nullptr;
            if (problem) boxText(20, 86, problem, IM_COL32(236,120,110,a), Theme::TextFont(), 11.f);
            const bool canCreate = !typed.empty() && !problem;
            ok = (ok && canCreate) | sigma::button("Create", okPos, ImVec2(140, 32), g.cfg_button_fade[3], 12.f, alpha * (canCreate ? 1.f : 0.45f), canCreate);
            cancel = sigma::button("Cancel", cancelPos, ImVec2(140, 32), g.cfg_button_fade[4], 12.f, alpha, true) || escape;
            if (ok && g.cfg_new_name[0]) {
                std::string error;
                const std::string name = g.cfg_new_name;
                if (ConfigProfiles::Save(name, config, true, error)) {
                    g.cfg_selected = name; g.cfg_new_name[0] = '\0'; RefreshProfiles();
                    const auto index = std::find(g.cfg_profiles.begin(), g.cfg_profiles.end(), name) - g.cfg_profiles.begin();
                    g.cfg_scroll = std::clamp(static_cast<int>(index) - (kRows - 1), 0,
                                              std::max(0, static_cast<int>(g.cfg_profiles.size()) - kRows));
                    SetActiveProfile(name);
                    ProfileStatus("Created " + name, false);
                    g.cfg_modal = 0;
                    ImGui::ClearActiveID();
                } else ProfileStatus(error, true);
            }
        } else {
            boxText(20, 16, "Delete config", IM_COL32(235,235,240,a), Theme::TitleFont(), 13.f);
            char question[128];
            std::snprintf(question, sizeof(question), "Delete \"%s\"? This can't be undone.", g.cfg_delete_target.c_str());
            boxText(20, 44, question, IM_COL32(200,200,208,a), Theme::TextFont(), 12.f);
            if (g.cfg_delete_target == active)
                boxText(20, 64, "It is the config in use: your current settings stay, unsaved.", IM_COL32(236,170,64,a), Theme::TextFont(), 11.f);
            ok = sigma::button("Delete", okPos, ImVec2(140, 32), g.cfg_button_fade[3], 12.f, alpha, true);
            cancel = sigma::button("Cancel", cancelPos, ImVec2(140, 32), g.cfg_button_fade[4], 12.f, alpha, true) || escape;
            if (ok) {
                std::string error;
                const std::string name = g.cfg_delete_target;
                if (ConfigProfiles::Remove(name, error)) {
                    if (name == active) SetActiveProfile("");
                    if (g.cfg_selected == name) g.cfg_selected = active;
                    RefreshProfiles();
                    ProfileStatus("Deleted " + name, false);
                } else ProfileStatus(error, true);
                g.cfg_modal = 0;
            }
        }
        if (cancel) { g.cfg_modal = 0; ImGui::ClearActiveID(); }
    }

    void DrawDevice(float content_alpha, bool interactive, float dt);

    void DrawSettings(float content_alpha, bool content_interactive, float dt)
    {
        auto& v = config.Visuals;
        UpdatePickerHover();
        const bool interactive = content_interactive && !g.picker.open;

        const ImVec2 menu_min = P(81.0f, 70.0f);
        const ImVec2 menu_size(285.0f, 230.0f);
        sigma::child(menu_min, menu_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(menu_min, menu_size, ICON_SLIDERS, "Overlay", content_alpha);
        const RowSpec rows[] = {
            { "Fuser", &config.Fuser.Enabled, -1 },
            { "VSync", &v.VSync, -1 },
            { "Black Background", &v.Background, -1 },
            { "Auto-hide Cursor", &v.AutoHideCursor, -1 },
        };
        DrawRows(menu_min, "settings", rows, 4, g.settings_toggle_fade, g.settings_hover_fade, content_alpha, interactive, dt);

        const float accent_y = menu_min.y + 48.0f + 4 * 27.0f;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->AddText(Theme::TextFont(), 13.0f, ImVec2(menu_min.x + 13.0f, accent_y), IM_COL32(255, 255, 255, static_cast<int>(255.0f * content_alpha)), "Menu Accent");
        const ImVec2 ring_center(menu_min.x + 234.0f, accent_y + 6.5f);
        ColorRing(bg, ring_center, v.MenuAccent, kOwnerAccent, g.accent_hover_fade, content_alpha, content_interactive, dt,
                  ImVec2(ring_center.x + 16.0f, ring_center.y - 18.0f));

        const ImVec2 session_min = P(81.f,308.f), session_size(285.f,116.f);
        sigma::child(session_min,session_size,3.f,IM_COL32(14,14,14,255),IM_COL32(22,22,22,255),IM_COL32(5,5,5,255),content_alpha);
        sigma::child_header(session_min,session_size,ICON_GEAR,"Session",content_alpha);
        if (sigma::button("Unload", ImVec2(session_min.x + 16,session_min.y + 58), ImVec2(253,30),
                g.button_hover_fade[2],12.f,content_alpha,interactive))
        {
            Globals::Running = false;
            Overlay::shouldRun = false;
        }

        DrawDevice(content_alpha, interactive, dt);
    }

    void DrawDevice(float content_alpha, bool interactive, float dt)
    {
        auto& kcfg = config.Kmbox;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.f * content_alpha);

        if (!g.device_bufs_init)
        {
            std::snprintf(g.device_ip_buf, sizeof(g.device_ip_buf), "%s", kcfg.Ip.c_str());
            std::snprintf(g.device_uuid_buf, sizeof(g.device_uuid_buf), "%s", kcfg.Uuid.c_str());
            g.device_port_val = kcfg.Port;
            g.device_com_val  = kcfg.ComPort > 0 ? kcfg.ComPort : 1;
            g.device_bufs_init = true;
        }

        const ImVec2 min = P(385.f, 70.f);
        const ImVec2 size(518.f, 354.f);
        sigma::child(min, size, 3.f, IM_COL32(14,14,14,255), IM_COL32(22,22,22,255), IM_COL32(5,5,5,255), content_alpha);
        sigma::child_header(min, size, ICON_GEAR, "Device", content_alpha);

        auto DrawStep = [&](int idx, float y, const char* title)
        {
            char num[4]; std::snprintf(num, sizeof(num), "%d", idx);
            const ImVec2 circle(min.x + 25.f, y + 9.f);
            bg->AddCircle(circle, 9.f, Theme::AccentA(a), 20, 1.4f);
            const ImVec2 ts = Theme::TitleFont()->CalcTextSizeA(11.f, FLT_MAX, 0.f, num);
            bg->AddText(Theme::TitleFont(), 11.f, ImVec2(circle.x - ts.x * 0.5f, circle.y - 7.f), IM_COL32(220,220,228,a), num);
            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(min.x + 46.f, y + 2.f), IM_COL32(150,150,160,a), title);
        };

        const float step1_y = min.y + 56.f;
        DrawStep(1, step1_y, "Backend");

        const ImVec2 tabs_min(min.x + 16.f, step1_y + 26.f);
        const ImVec2 tabs_size(size.x - 32.f, 30.f);
        const float  tab_w = tabs_size.x * 0.5f;
        bg->AddRectFilled(tabs_min, ImVec2(tabs_min.x + tabs_size.x, tabs_min.y + tabs_size.y), IM_COL32(18,18,20,a), 4.f);

        const char* backend_labels[2] = { "MAKCU / KMBox B", "KMBox NET" };
        for (int i = 0; i < 2; ++i)
        {
            const ImVec2 bmin(tabs_min.x + tab_w * i, tabs_min.y);
            const ImVec2 bmax(bmin.x + tab_w, bmin.y + tabs_size.y);
            const bool hov = interactive && MouseIn(bmin, bmax);
            const bool selected = kcfg.Backend == i;
            const float target = hov ? 1.f : 0.f;
            g.device_backend_fade[i] += (target - g.device_backend_fade[i]) * std::min(1.f, dt * 12.f);
            if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            if (selected)
                bg->AddRectFilled(ImVec2(bmin.x + 2, bmin.y + 2), ImVec2(bmax.x - 2, bmax.y - 2), IM_COL32(28,28,32,a), 3.f);
            else if (g.device_backend_fade[i] > 0.01f)
            {
                int hover_a = static_cast<int>(60.f * g.device_backend_fade[i] * content_alpha);
                bg->AddRectFilled(ImVec2(bmin.x + 2, bmin.y + 2), ImVec2(bmax.x - 2, bmax.y - 2), IM_COL32(28,28,32,hover_a), 3.f);
            }
            const ImVec2 ts = Theme::TitleFont()->CalcTextSizeA(12.f, FLT_MAX, 0.f, backend_labels[i]);
            ImU32 col = selected ? IM_COL32(230,230,238,a) : IM_COL32(140,140,150,a);
            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(bmin.x + (tab_w - ts.x) * 0.5f, bmin.y + 8.f), col, backend_labels[i]);
            if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                kcfg.Backend = i;
        }

        const float step2_y = min.y + 128.f;
        DrawStep(2, step2_y, kcfg.Backend == 0 ? "Port" : "Address");

        const float fields_y = step2_y + 28.f;
        if (kcfg.Backend == 0)
        {
            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(min.x + 16.f, fields_y + 7.f), IM_COL32(205,205,215,a), "COM");

            const ImVec2 com_min(min.x + 58.f, fields_y);
            const ImVec2 com_max(com_min.x + 56.f, com_min.y + 28.f);
            bg->AddRectFilled(com_min, com_max, IM_COL32(23,23,26,a), 3.f);

            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6,6));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(23,23,26,a));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220,220,228,a));
            ImGui::SetNextWindowPos(com_min);
            ImGui::SetNextWindowSize(ImVec2(com_max.x - com_min.x, com_max.y - com_min.y));
            if (ImGui::Begin("##devCom", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoBackground))
            {
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputInt("##comport", &g.device_com_val, 0, 0))
                {
                    if (g.device_com_val < 0) g.device_com_val = 0;
                    if (g.device_com_val > 255) g.device_com_val = 255;
                    kcfg.ComPort = g.device_com_val;
                }
            }
            ImGui::End();
            ImGui::PopStyleColor(2); ImGui::PopStyleVar(4);

            const ImVec2 conn(min.x + 122.f, fields_y);
            if (sigma::button("Connect", conn, ImVec2(84.f, 28.f), g.button_hover_fade[5], 12.f, content_alpha, interactive))
            {
                kcfg.ComPort = g.device_com_val;
                int baud = KmboxSerial.AutoBaud(kcfg.ComPort);
                if (baud > 0)
                {
                    const std::string& r = KmboxSerial.LastProbeReply();
                    if (KmboxSerial.Verified())
                        std::snprintf(g.device_status, sizeof(g.device_status),
                            "VERIFIED @ %d baud. Device said: \"%s\"", baud, r.c_str());
                    else
                        std::snprintf(g.device_status, sizeof(g.device_status),
                            "Port open @ %d baud but device did not respond. Try Move Mouse — if nothing happens the COM port is wrong or the firmware uses a different protocol.",
                            baud);
                    g.device_status_ok = KmboxSerial.Verified();
                }
                else
                {
                    std::snprintf(g.device_status, sizeof(g.device_status),
                        "Could not open COM%d. Check port number and that nothing else is using it.",
                        kcfg.ComPort);
                    g.device_status_ok = false;
                }
                g.device_status_time = 10.f;
            }

            const bool link = KmboxSerial.IsOpen();
            const ImU32 dot_col = link ? IM_COL32(120,210,120,a) : IM_COL32(220,80,80,a);
            bg->AddCircleFilled(ImVec2(min.x + 222.f, fields_y + 14.f), 3.5f, dot_col);
            bg->AddText(Theme::TextFont(), 11.f, ImVec2(min.x + 232.f, fields_y + 8.f),
                link ? IM_COL32(140,140,150,a) : IM_COL32(170,120,120,a),
                link ? "connected" : "no COM");
        }
        else
        {
            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(min.x + 16.f, fields_y + 7.f), IM_COL32(205,205,215,a), "IP");
            const ImVec2 ip_min(min.x + 40.f, fields_y);
            const ImVec2 ip_max(ip_min.x + 160.f, ip_min.y + 28.f);
            bg->AddRectFilled(ip_min, ip_max, IM_COL32(23,23,26,a), 3.f);

            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(min.x + 210.f, fields_y + 7.f), IM_COL32(205,205,215,a), "Port");
            const ImVec2 port_min(min.x + 246.f, fields_y);
            const ImVec2 port_max(port_min.x + 70.f, port_min.y + 28.f);
            bg->AddRectFilled(port_min, port_max, IM_COL32(23,23,26,a), 3.f);

            bg->AddText(Theme::TitleFont(), 12.f, ImVec2(min.x + 16.f, fields_y + 46.f), IM_COL32(205,205,215,a), "UUID");
            const ImVec2 uuid_min(min.x + 58.f, fields_y + 38.f);
            const ImVec2 uuid_max(uuid_min.x + 258.f, uuid_min.y + 28.f);
            bg->AddRectFilled(uuid_min, uuid_max, IM_COL32(23,23,26,a), 3.f);

            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0,0));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6,6));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(23,23,26,a));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220,220,228,a));
            ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(95,95,106,a));

            ImGui::SetNextWindowPos(ip_min);
            ImGui::SetNextWindowSize(ImVec2(ip_max.x - ip_min.x, ip_max.y - ip_min.y));
            if (ImGui::Begin("##devIp", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground))
            {
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputTextWithHint("##ip", "192.168.2.188", g.device_ip_buf, sizeof(g.device_ip_buf)))
                    kcfg.Ip = g.device_ip_buf;
            }
            ImGui::End();

            ImGui::SetNextWindowPos(port_min);
            ImGui::SetNextWindowSize(ImVec2(port_max.x - port_min.x, port_max.y - port_min.y));
            if (ImGui::Begin("##devPort", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground))
            {
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputInt("##netport", &g.device_port_val, 0, 0))
                {
                    if (g.device_port_val < 0) g.device_port_val = 0;
                    if (g.device_port_val > 65535) g.device_port_val = 65535;
                    kcfg.Port = static_cast<unsigned short>(g.device_port_val);
                }
            }
            ImGui::End();

            ImGui::SetNextWindowPos(uuid_min);
            ImGui::SetNextWindowSize(ImVec2(uuid_max.x - uuid_min.x, uuid_max.y - uuid_min.y));
            if (ImGui::Begin("##devUuid", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground))
            {
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputTextWithHint("##uuid", "device UUID", g.device_uuid_buf, sizeof(g.device_uuid_buf)))
                    kcfg.Uuid = g.device_uuid_buf;
            }
            ImGui::End();
            ImGui::PopStyleColor(3); ImGui::PopStyleVar(4);

            const ImVec2 conn(min.x + 324.f, fields_y);
            if (sigma::button("Connect", conn, ImVec2(100.f, 28.f), g.button_hover_fade[5], 12.f, content_alpha, interactive))
            {
                int rc = Kmbox.InitDevice(kcfg.Ip, kcfg.Port, kcfg.Uuid);
                if (rc == 0)
                {
                    ProcInfo::KmboxInitialized = true;
                    std::snprintf(g.device_status, sizeof(g.device_status), "Connected to %s:%u", kcfg.Ip.c_str(), kcfg.Port);
                    g.device_status_ok = true;
                }
                else
                {
                    std::snprintf(g.device_status, sizeof(g.device_status), "Connect failed (code %d). Check IP/Port/UUID.", rc);
                    g.device_status_ok = false;
                }
                g.device_status_time = 5.f;
            }

            const ImU32 dot_col = ProcInfo::KmboxInitialized && kcfg.Backend == 1 ? IM_COL32(120,210,120,a) : IM_COL32(220,80,80,a);
            bg->AddCircleFilled(ImVec2(min.x + 324.f + 108.f, fields_y + 14.f), 3.5f, dot_col);
            bg->AddText(Theme::TextFont(), 11.f, ImVec2(min.x + 324.f + 118.f, fields_y + 8.f),
                ProcInfo::KmboxInitialized && kcfg.Backend == 1 ? IM_COL32(140,140,150,a) : IM_COL32(170,120,120,a),
                ProcInfo::KmboxInitialized && kcfg.Backend == 1 ? "connected" : "no link");
        }

        const float step3_y = min.y + 232.f;
        DrawStep(3, step3_y, "Test");

        const bool can_test = KmboxOutput::IsConnected();
        if (sigma::button("Move Mouse", ImVec2(min.x + 16.f, step3_y + 28.f), ImVec2(150.f, 28.f),
                g.button_hover_fade[6], 12.f, content_alpha, interactive && can_test))
        {
            const int backend = kcfg.Backend;
            std::thread([backend]{
                if (backend == 0)
                {
                    int rc = KmboxSerial.WalkTest();
                    if (rc != 0) LOG_WARN("WalkTest write failed rc={}", rc);
                }
                else
                {
                    for (int i = 0; i < 6; ++i)
                    {
                        KmboxOutput::MouseMove(i % 2 == 0 ? 80 : -80, 0);
                        std::this_thread::sleep_for(std::chrono::milliseconds(80));
                    }
                }
            }).detach();
            std::snprintf(g.device_status, sizeof(g.device_status),
                "Sent walk test. If the cursor did not jump, the firmware ignored our writes.");
            g.device_status_ok = true;
            g.device_status_time = 5.f;
        }
        bg->AddText(Theme::TextFont(), 11.f, ImVec2(min.x + 174.f, step3_y + 34.f),
            can_test ? IM_COL32(140,140,150,a) : IM_COL32(100,100,108,a),
            "Shakes the cursor left and right.");

        if (g.device_status_time > 0.f)
        {
            g.device_status_time -= dt;
            const int sa = static_cast<int>(a * std::min(1.f, g.device_status_time));
            bg->AddText(Theme::TextFont(), 11.f, ImVec2(min.x + 16.f, min.y + 300.f),
                g.device_status_ok ? IM_COL32(120,210,120,sa) : IM_COL32(220,120,120,sa), g.device_status);
        }

    }

    float aim_toggle_fade[6] = {};
    float aim_hover_fade[6] = {};
    float aim_fov_display = 0.f;
    bool  aim_fov_dragging = false;
    float aim_smooth_display = 1.f;
    bool  aim_smooth_dragging = false;
    float aim_smooth_y_display = 1.f;
    float ind_toggle_fade[2] = {}, ind_hover_fade[2] = {}, ind_ring_hover[4] = {};
    float aim_priority_anim = 0.f;
    float aim_check_fade[4] = {}, aim_check_hover[4] = {};
    float trig_check_fade[3] = {}, trig_check_hover[3] = {};

    void SmallToggle(const char* id, const char* label, float x, float y, float width, bool& value,
                     float& fade, float& hover, float alpha, bool interactive)
    {
        sigma::checkbox(id, label, ImVec2(x, y - 9.0f), ImVec2(width, 29.0f), ImVec2(x, y), ImVec2(x + width - 34.0f, y - 2.0f),
                        value, fade, hover, 13.0f, false, alpha, interactive, false);
    }
    float aim_priority_hover[2] = {};
    bool  aim_smooth_y_dragging = false;
    float aim_trigger_cooldown_display = 0.f;
    float aim_trigger_cooldown_target  = 0.f;
    bool  aim_trigger_cooldown_dragging = false;
    bool  aim_key_selecting = false;
    bool  aim_key_click_consumed = false;
    bool  aim_trigger_key_selecting = false;
    bool  aim_bone_popup_open = false;
    float aim_bone_row_hover[7] = {};
    bool  trig_bone_popup_open = false;
    float trig_bone_row_hover[7] = {};

    const char* KeyName(int vk)
    {
        switch (vk)
        {
        case 0: return "None";
        case VK_LBUTTON: return "Mouse 1";
        case VK_RBUTTON: return "Mouse 2";
        case VK_MBUTTON: return "Mouse 3";
        case VK_XBUTTON1: return "Mouse 4";
        case VK_XBUTTON2: return "Mouse 5";
        case VK_SHIFT: return "Shift";
        case VK_CONTROL: return "Ctrl";
        case VK_MENU: return "Alt";
        default:
            {
                static char buf[16];
                if (vk >= 0x30 && vk <= 0x39) { buf[0] = static_cast<char>(vk); buf[1] = 0; return buf; }
                if (vk >= 0x41 && vk <= 0x5A) { buf[0] = static_cast<char>(vk); buf[1] = 0; return buf; }
                if (vk >= VK_F1 && vk <= VK_F12) { std::snprintf(buf, sizeof(buf), "F%d", vk - VK_F1 + 1); return buf; }
                std::snprintf(buf, sizeof(buf), "0x%02X", vk);
                return buf;
            }
        }
    }

    constexpr float kLegitTop = 112.0f;
    constexpr float kLegitH = 353.0f;
    constexpr float kHumanTop = 342.0f;
    constexpr float kHumanH = 331.0f;
    static_assert(kMenuHBase + (kHumanTop + kHumanH - kLegitH) == kMenuHTall, "Menu::kTallHeight must fit the Humanization section");
    constexpr float kLockedAlpha = 0.45f;
    int   legit_selected = -1;
    bool  legit_picker_open = false;
    float legit_general_hover = 0.f, legit_general_active = 1.f;
    float legit_tab_hover[LegitWeapons::kCount] = {};
    float legit_tab_active[LegitWeapons::kCount] = {};
    float legit_plus_hover = 0.f, legit_remove_hover = 0.f;

    int SelectedLegitWeapon()
    {
        if (legit_selected >= 0 && !config.Aim.Weapons[legit_selected].Override)
            legit_selected = -1;
        return legit_selected;
    }

    Structs::LegitSettings& EditedLegit(bool& editable)
    {
        const int w = SelectedLegitWeapon();
        editable = true;
        return w >= 0 ? config.Aim.Weapons[w].Settings : config.Aim.General;
    }

    const char* LegitTitle(const char* base)
    {
        static char buf[96];
        const int w = SelectedLegitWeapon();
        std::snprintf(buf, sizeof(buf), "%s  -  %s", base, w < 0 ? "General" : LegitWeapons::kList[w].name);
        return buf;
    }

    void DrawLegitBar(float content_alpha, bool content_interactive, float dt)
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.0f * content_alpha);
        const ImVec2 min = P(81.0f, 70.0f);
        const ImVec2 max(min.x + 820.0f, min.y + 36.0f);
        const float cy = (min.y + max.y) * 0.5f;
        bg->AddRectFilled(min, max, IM_COL32(14, 14, 14, a), 3.0f);
        bg->AddRect(min, max, IM_COL32(22, 22, 22, a), 3.0f);
        const int selected = SelectedLegitWeapon();
        const bool bar_interactive = content_interactive && !legit_picker_open;
        if (!content_interactive)
            legit_picker_open = false;

        int hand_def = 0;
        bool hand_known = false;
        if (const auto frame = sdk.Latest(); frame && frame->hasLocal)
        {
            hand_def = frame->localWeaponDef;
            hand_known = true;
        }
        const int hand_index = LegitWeapons::IndexOf(hand_def);
        const int in_use = hand_index >= 0 && config.Aim.Weapons[hand_index].Override ? hand_index : -1;
        auto in_use_dot = [&](ImVec2 c, bool used) {
            if (hand_known && used)
                bg->AddCircleFilled(ImVec2(c.x, min.y + 5.0f), 2.0f, IM_COL32(90, 205, 120, a));
        };

        float x = min.x + 6.0f;
        const char* tip = nullptr;
        auto cell = [&](float w, bool active, float& hover, float& act, const char* name, auto drawIcon) -> bool
        {
            const ImVec2 c0(x, min.y + 2.0f), c1(x + w, max.y - 2.0f);
            const bool hovered = bar_interactive && MouseIn(c0, c1);
            if (hovered) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); tip = name; }
            hover += ((hovered ? 1.0f : 0.0f) - hover) * Step(dt, 14.0f);
            act += ((active ? 1.0f : 0.0f) - act) * Step(dt, 14.0f);
            const float t = std::max(act, hover * 0.55f);
            const int rgb = static_cast<int>(115.0f + 125.0f * t);
            drawIcon(ImVec2(x + w * 0.5f, cy), IM_COL32(rgb, rgb, std::min(255, rgb + 8), a));
            if (act > 0.01f)
            {
                const float half = (w - 12.0f) * 0.5f * act;
                bg->AddRectFilled(ImVec2(x + w * 0.5f - half, max.y - 3.0f), ImVec2(x + w * 0.5f + half, max.y - 1.0f),
                                  Theme::AccentA(static_cast<int>(a * act)), 1.0f);
            }
            x += w;
            return hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        };

        if (cell(36.0f, selected < 0, legit_general_hover, legit_general_active, "General",
                 [&](ImVec2 c, ImU32 col) {
                     ImFont* f = Theme::IconFont();
                     const ImVec2 ts = f->CalcTextSizeA(14.0f, FLT_MAX, 0.0f, ICON_SLIDERS);
                     bg->AddText(f, 14.0f, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), col, ICON_SLIDERS);
                     in_use_dot(c, in_use < 0);
                 }))
            legit_selected = -1;

        const float right_area = 230.0f;
        const float avail = (max.x - right_area) - x - 36.0f;
        float icon_h = 14.0f, total = 0.0f;
        for (int i = 0; i < LegitWeapons::kCount; ++i)
            if (config.Aim.Weapons[i].Override)
                total += MenuIcons::WeaponWidth(i, icon_h) + 18.0f;
        if (total > avail && total > 0.0f)
            icon_h = std::max(8.0f, icon_h * avail / total);
        for (int i = 0; i < LegitWeapons::kCount; ++i)
        {
            if (!config.Aim.Weapons[i].Override)
            {
                legit_tab_active[i] = legit_tab_hover[i] = 0.0f;
                continue;
            }
            const float w = MenuIcons::WeaponWidth(i, icon_h) + 18.0f * icon_h / 14.0f;
            if (cell(w, selected == i, legit_tab_hover[i], legit_tab_active[i], LegitWeapons::kList[i].name,
                     [&](ImVec2 c, ImU32 col) { MenuIcons::DrawWeapon(bg, i, c, icon_h, col); in_use_dot(c, in_use == i); }))
                legit_selected = i;
        }

        const ImVec2 plus0(x + 4.0f, cy - 11.0f), plus1(x + 26.0f, cy + 11.0f);
        const bool plus_hovered = content_interactive && MouseIn(plus0, plus1);
        if (plus_hovered) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); if (!legit_picker_open) tip = "Add weapon"; }
        legit_plus_hover += ((plus_hovered || legit_picker_open ? 1.0f : 0.0f) - legit_plus_hover) * Step(dt, 14.0f);
        {
            const int rgb = static_cast<int>(120.0f + 120.0f * legit_plus_hover);
            bg->AddRectFilled(plus0, plus1, IM_COL32(22, 22, 26, a), 4.0f);
            if (legit_picker_open)
                bg->AddRect(plus0, plus1, Theme::AccentA(a), 4.0f);
            const ImVec2 pc((plus0.x + plus1.x) * 0.5f, cy);
            const ImU32 pcol = legit_picker_open ? Theme::AccentA(a) : IM_COL32(rgb, rgb, rgb + 5 > 255 ? 255 : rgb + 5, a);
            bg->AddRectFilled(ImVec2(pc.x - 5.0f, pc.y - 0.75f), ImVec2(pc.x + 5.0f, pc.y + 0.75f), pcol);
            bg->AddRectFilled(ImVec2(pc.x - 0.75f, pc.y - 5.0f), ImVec2(pc.x + 0.75f, pc.y + 5.0f), pcol);
        }
        const bool plus_clicked = plus_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (plus_clicked)
            legit_picker_open = !legit_picker_open;
        x = plus1.x + 10.0f;

        bg->AddRectFilled(ImVec2(x, min.y + 9.0f), ImVec2(x + 1.0f, max.y - 9.0f), IM_COL32(40, 40, 46, a));
        x += 12.0f;

        if (selected >= 0)
        {
            ImFont* tf = Theme::TitleFont();
            bg->AddText(tf, 12.0f, ImVec2(x, cy - 8.0f), IM_COL32(225, 225, 232, a), LegitWeapons::kList[selected].name);
            const char* rl = "Remove";
            const ImVec2 rs = tf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, rl);
            const ImVec2 r0(max.x - 14.0f - rs.x - 16.0f, cy - 11.0f), r1(max.x - 10.0f, cy + 11.0f);
            const bool rh = bar_interactive && MouseIn(r0, r1);
            if (rh) { ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); tip = "Use General for this weapon again"; }
            legit_remove_hover += ((rh ? 1.0f : 0.0f) - legit_remove_hover) * Step(dt, 14.0f);
            bg->AddRectFilled(r0, r1, IM_COL32(22, 22, 26, a), 4.0f);
            const int rr = static_cast<int>(150.0f + 85.0f * legit_remove_hover);
            bg->AddText(tf, 12.0f, ImVec2(r0.x + 8.0f, cy - rs.y * 0.5f), IM_COL32(rr, static_cast<int>(rr * 0.55f), static_cast<int>(rr * 0.55f), a), rl);
            if (rh && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                config.Aim.Weapons[selected].Override = false;
                legit_selected = -1;
            }
        }

        if (legit_picker_open)
        {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            ImFont* tf = Theme::TitleFont();
            constexpr float kRowH = 30.0f, kPad = 10.0f, kLabelW = 96.0f, kIconH = 13.0f;
            float width = 0.0f;
            for (int gi = 0; gi < LegitWeapons::GroupCount; ++gi)
            {
                float row = kLabelW;
                for (int i = 0; i < LegitWeapons::kCount; ++i)
                    if (LegitWeapons::kList[i].group == gi)
                        row += MenuIcons::WeaponWidth(i, kIconH) + 14.0f;
                width = std::max(width, row);
            }
            width += kPad * 2.0f;
            const float height = kRowH * static_cast<float>(LegitWeapons::GroupCount) + kPad * 2.0f;
            ImVec2 p0(plus0.x, max.y + 6.0f);
            p0.x = std::min(p0.x, max.x - width);
            const ImVec2 p1(p0.x + width, p0.y + height);
            fg->AddRectFilled(ImVec2(p0.x + 2.0f, p0.y + 3.0f), ImVec2(p1.x + 2.0f, p1.y + 3.0f), IM_COL32(0, 0, 0, a / 2), 5.0f);
            fg->AddRectFilled(p0, p1, IM_COL32(15, 15, 17, a), 5.0f);
            fg->AddRect(p0, p1, IM_COL32(36, 36, 42, a), 5.0f);

            bool over_cell = false;
            for (int gi = 0; gi < LegitWeapons::GroupCount; ++gi)
            {
                const float ry = p0.y + kPad + gi * kRowH;
                const float rcy = ry + kRowH * 0.5f;
                fg->AddText(tf, 12.0f, ImVec2(p0.x + kPad + 4.0f, rcy - 7.0f), IM_COL32(150, 150, 160, a), LegitWeapons::kGroupNames[gi]);
                if (gi > 0)
                    fg->AddRectFilled(ImVec2(p0.x + kPad, ry), ImVec2(p1.x - kPad, ry + 1.0f), IM_COL32(26, 26, 30, a));
                float cx = p0.x + kPad + kLabelW;
                for (int i = 0; i < LegitWeapons::kCount; ++i)
                {
                    if (LegitWeapons::kList[i].group != gi)
                        continue;
                    const float iw = MenuIcons::WeaponWidth(i, kIconH);
                    const ImVec2 c0(cx, ry + 3.0f), c1(cx + iw + 14.0f, ry + kRowH - 3.0f);
                    const bool added = config.Aim.Weapons[i].Override;
                    const bool h = content_interactive && MouseIn(c0, c1);
                    if (h)
                    {
                        over_cell = true;
                        tip = LegitWeapons::kList[i].name;
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                        fg->AddRectFilled(c0, c1, IM_COL32(32, 32, 38, a), 4.0f);
                    }
                    const int rgb = h ? 240 : (added ? 200 : 135);
                    MenuIcons::DrawWeapon(fg, i, ImVec2((c0.x + c1.x) * 0.5f, rcy), kIconH, IM_COL32(rgb, rgb, rgb + 6 > 255 ? 255 : rgb + 6, a));
                    if (added)
                        fg->AddCircleFilled(ImVec2(c1.x - 4.0f, c0.y + 4.0f), 2.0f, Theme::AccentA(a));
                    if (h && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    {
                        auto& wc = config.Aim.Weapons[i];
                        if (!wc.Override)
                        {
                            wc.Settings = config.Aim.General;
                            wc.Override = true;
                        }
                        legit_selected = i;
                        legit_picker_open = false;
                    }
                    cx = c1.x;
                }
            }
            if (legit_picker_open && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !plus_clicked && !over_cell && !MouseIn(p0, p1))
                legit_picker_open = false;
        }

        if (tip)
        {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            ImFont* tf = Theme::TitleFont();
            const ImVec2 mp = ImGui::GetIO().MousePos;
            const ImVec2 ts = tf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, tip);
            const ImVec2 t0(mp.x + 12.0f, mp.y + 16.0f), t1(t0.x + ts.x + 14.0f, t0.y + ts.y + 8.0f);
            fg->AddRectFilled(t0, t1, IM_COL32(16, 16, 18, a), 3.0f);
            fg->AddRect(t0, t1, IM_COL32(34, 34, 40, a), 3.0f);
            fg->AddText(tf, 12.0f, ImVec2(t0.x + 7.0f, t0.y + 4.0f), IM_COL32(220, 220, 228, a), tip);
        }
    }

    void DrawGameSettings(ImVec2 pos, int a, const char* note)
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* title = Theme::TitleFont();
        ImFont* text = Theme::TextFont();
        const float sens = Globals::GameSensitivity.load();
        char line[96];
        if (sens > 0.f) std::snprintf(line, sizeof(line), "Sensitivity: %.2f  (from the game)", sens);
        else std::snprintf(line, sizeof(line), "Sensitivity: waiting for the game...");
        bg->AddText(title, 12.0f, pos, sens > 0.f ? IM_COL32(205, 205, 210, a) : IM_COL32(236, 170, 64, a), line);
        float y = pos.y + 18.0f;
        if (note)
            bg->AddText(text, 11.0f, ImVec2(pos.x, y + 6.0f), IM_COL32(120, 120, 128, a), note);
    }

    void DrawIndicatorOptions(const ImVec2& child_min, float rowY, Structs::StatusIndicator& ind, int which,
                              float alpha, bool interactive, float dt)
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.0f * alpha);
        const RowSpec row[] = { { "Status text", &ind.Enabled, -1 } };
        DrawRows(ImVec2(child_min.x, child_min.y + rowY - 48.0f), which == 0 ? "aim_ind" : "trig_ind", row, 1,
                 &ind_toggle_fade[which], &ind_hover_fade[which], alpha, interactive, dt);
        const float y = child_min.y + rowY + 20.0f;
        const float ringAlpha = alpha * (ind.Enabled ? 1.0f : 0.45f);
        const int ta = static_cast<int>(255.0f * ringAlpha);
        bg->AddText(Theme::TextFont(), 12.0f, ImVec2(child_min.x + 16.0f, y), IM_COL32(190, 190, 198, ta), "On");
        ColorRing(bg, ImVec2(child_min.x + 50.0f, y + 7.0f), ind.OnColor, which == 0 ? kOwnerAimOn : kOwnerTriggerOn,
                  ind_ring_hover[which * 2], ringAlpha, interactive && ind.Enabled, dt, ImVec2(child_min.x + 66.0f, y - 10.0f));
        bg->AddText(Theme::TextFont(), 12.0f, ImVec2(child_min.x + 80.0f, y), IM_COL32(190, 190, 198, ta), "Off");
        ColorRing(bg, ImVec2(child_min.x + 116.0f, y + 7.0f), ind.OffColor, which == 0 ? kOwnerAimOff : kOwnerTriggerOff,
                  ind_ring_hover[which * 2 + 1], ringAlpha, interactive && ind.Enabled, dt, ImVec2(child_min.x + 132.0f, y - 10.0f));
        bg->AddText(Theme::TextFont(), 11.0f, ImVec2(child_min.x + 146.0f, y + 1.0f), IM_COL32(120, 120, 128, a),
                    "drag it on screen while the menu is open");
    }

    void DrawAimbot(float content_alpha, bool content_interactive, float dt)
    {
        auto& keys = config.Aim;
        bool editable = true;
        auto& a_cfg = EditedLegit(editable);
        const float sa_f = content_alpha * (editable ? 1.0f : kLockedAlpha);
        const int sa = static_cast<int>(255.0f * sa_f);
        const bool ia = content_interactive && editable;
        if (!ia) { aim_bone_popup_open = false; trig_bone_popup_open = false; }
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 main_min = P(81.0f, kLegitTop);
        const ImVec2 main_size(820.0f, kLegitH + (g_menuH - kMenuHBase));
        sigma::child(main_min, main_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(main_min, main_size, ICON_PLAYER, LegitTitle("Aimbot"), content_alpha);

        const RowSpec aim_rows[] = {
            { "Enable Aimbot", &a_cfg.Aimbot, -1 },
            { "Visible Only", &a_cfg.AimVisible, -1 },
            { "Aim Friendly", &a_cfg.AimFriendly, -1 },
            { "Draw FOV", &a_cfg.DrawFov, -1 },
        };
        DrawRows(main_min, "aimbot", aim_rows, 4, aim_toggle_fade, aim_hover_fade, sa_f, ia, dt);

        sigma::slider("FOV Radius", main_min, main_min.y + 152.0f, main_min.y + 170.0f, aim_fov_display, a_cfg.AimbotFov,
                      aim_fov_dragging, 500.0f, "%.0f px", sa_f, ia, 1.f, 400.f);
        const bool classic = a_cfg.SmoothType == 0;
        const float smooth_a = sa_f * (classic ? 1.0f : kLockedAlpha);
        sigma::slider("Smoothing X", main_min, main_min.y + 188.0f, main_min.y + 206.0f, aim_smooth_display, a_cfg.AimbotSmoothX,
                      aim_smooth_dragging, 50.0f, "%.1f", smooth_a, ia && classic, 1.f, 400.f);
        sigma::slider("Smoothing Y", main_min, main_min.y + 224.0f, main_min.y + 242.0f, aim_smooth_y_display, a_cfg.AimbotSmoothY,
                      aim_smooth_y_dragging, 50.0f, "%.1f", smooth_a, ia && classic, 1.f, 400.f);

        DrawIndicatorOptions(main_min, 272.0f, keys.AimIndicator, 0, content_alpha, content_interactive && !aim_bone_popup_open, dt);

        static const char* kBoneLabels[7] = { "Head", "Neck", "Chest", "Stomach", "Arms", "Legs", "Feet" };
        int& bone_mask = a_cfg.AimbotBoneMask;

        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(main_min.x + 440.0f, main_min.y + 130.0f),
                    IM_COL32(205, 205, 210, sa), "Target");

        char bone_label[96];
        if ((bone_mask & Structs::kAimBoneMaskAll) == Structs::kAimBoneMaskAll)
        {
            std::snprintf(bone_label, sizeof(bone_label), "All");
        }
        else if (bone_mask == 0)
        {
            std::snprintf(bone_label, sizeof(bone_label), "None");
        }
        else
        {
            bone_label[0] = 0;
            int w = 0;
            for (int i = 0; i < 7; ++i)
            {
                if ((bone_mask & (1 << i)) == 0) continue;
                int n = std::snprintf(bone_label + w, sizeof(bone_label) - w,
                                      w == 0 ? "%s" : ", %s", kBoneLabels[i]);
                if (n <= 0) break;
                w += n;
                if (w >= (int)sizeof(bone_label) - 4) break;
            }
        }

        const ImVec2 bone_btn(main_min.x + 540.0f, main_min.y + 126.0f);
        const ImVec2 bone_btn_max(bone_btn.x + 260.0f, bone_btn.y + 24.0f);
        bool bone_hovered = ia && MouseIn(bone_btn, bone_btn_max);
        if (bone_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(bone_btn, bone_btn_max, IM_COL32(22, 22, 22, sa), 3.0f);
        char display[48];
        std::snprintf(display, sizeof(display), "%s", bone_label);
        const float label_w = bone_btn_max.x - bone_btn.x - 24.0f;
        ImFont* tf = Theme::TitleFont();
        ImVec2 ts = tf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, display);
        if (ts.x > label_w)
        {
            int n = (int)std::strlen(display);
            while (n > 3 && ts.x > label_w)
            {
                display[--n] = 0;
                display[n - 1] = display[n - 2] = display[n - 3] = '.';
                ts = tf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, display);
            }
        }
        bg->AddText(tf, 12.0f, ImVec2(bone_btn.x + 10.0f, bone_btn.y + 5.0f),
                    IM_COL32(220, 220, 228, sa), display);
        bg->AddText(tf, 12.0f, ImVec2(bone_btn_max.x - 16.0f, bone_btn.y + 5.0f),
                    IM_COL32(140, 140, 150, sa), aim_bone_popup_open ? "^" : "v");

        if (bone_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            aim_bone_popup_open = !aim_bone_popup_open;

        const ImVec2 key_pos(main_min.x + 440.0f, main_min.y + 58.0f);
        bg->AddText(Theme::TitleFont(), 12.0f, key_pos, IM_COL32(205, 205, 210, a), "Aim Key");
        char key_label[32];
        std::snprintf(key_label, sizeof(key_label), aim_key_selecting ? "[ ... ]" : "[ %s ]", KeyName(keys.AimbotKey));
        const ImVec2 key_btn(main_min.x + 540.0f, main_min.y + 54.0f);
        const ImVec2 key_btn_max(key_btn.x + 260.0f, key_btn.y + 24.0f);
        bool key_hovered = content_interactive && MouseIn(key_btn, key_btn_max);
        if (key_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(key_btn, key_btn_max, IM_COL32(22, 22, 22, a), 3.0f);
        const ImVec2 kts = Theme::TitleFont()->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, key_label);
        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(key_btn.x + (260.0f - kts.x) * 0.5f, key_btn.y + 5.0f),
                    aim_key_selecting ? Theme::AccentA(a) : IM_COL32(180, 180, 188, a), key_label);
        if (key_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            aim_key_selecting = !aim_key_selecting;
            aim_key_click_consumed = aim_key_selecting;
        }
        if (aim_key_selecting)
        {
            if (Input::Down(VK_ESCAPE))
            {
                aim_key_selecting = false;
                keys.AimbotKey = 0;
            }
            else
            {
                if (aim_key_click_consumed && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000))
                    aim_key_click_consumed = false;

                for (int vk = 1; vk < 256; ++vk)
                {
                    if (vk == VK_ESCAPE) continue;
                    if (!Input::Down(vk)) continue;
                    if (vk == VK_LBUTTON && aim_key_click_consumed) continue;
                    keys.AimbotKey = vk;
                    aim_key_selecting = false;
                    aim_key_click_consumed = false;
                    break;
                }
            }
        }

        static const char* key_modes[] = { "Hold", "Toggle" };
        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(main_min.x + 440.0f, main_min.y + 94.0f), IM_COL32(205, 205, 210, a), "Key Mode");
        const ImVec2 mode_btn(main_min.x + 540.0f, main_min.y + 90.0f);
        const ImVec2 mode_btn_max(mode_btn.x + 260.0f, mode_btn.y + 24.0f);
        bool mode_hovered = content_interactive && MouseIn(mode_btn, mode_btn_max);
        if (mode_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(mode_btn, mode_btn_max, IM_COL32(22, 22, 22, a), 3.0f);
        const char* mode_label = key_modes[keys.AimbotKeyMode & 1];
        const ImVec2 mts = Theme::TitleFont()->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, mode_label);
        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(mode_btn.x + (260.0f - mts.x) * 0.5f, mode_btn.y + 5.0f), IM_COL32(180, 180, 188, a), mode_label);
        if (mode_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            keys.AimbotKeyMode = (keys.AimbotKeyMode + 1) % 2;


        {
            static const char* kPriority[] = { "Crosshair", "Distance" };
            bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(main_min.x + 440.0f, main_min.y + 166.0f),
                        IM_COL32(205, 205, 210, sa), "Priority");
            int priority = std::clamp(a_cfg.AimbotPriority, 0, 1);
            DrawSegment(ImVec2(main_min.x + 540.0f, main_min.y + 162.0f), ImVec2(260.0f, 24.0f), kPriority, 2, priority,
                        aim_priority_anim, aim_priority_hover, sa_f, ia && !aim_bone_popup_open, dt);
            a_cfg.AimbotPriority = priority;
        }

        DrawGameSettings(ImVec2(main_min.x + 440.0f, main_min.y + 206.0f), a, nullptr);

        {
            bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(main_min.x + 440.0f, main_min.y + 262.0f), IM_COL32(205, 205, 210, sa), "Checks");
            bool* checks[4] = { &a_cfg.AimSmokeCheck, &a_cfg.AimAirCheck, &a_cfg.AimFlashCheck, &a_cfg.AimScopeCheck };
            static const char* kLabels[4] = { "Smoke check", "Air check", "Flash check", "Scope check" };
            for (int i = 0; i < 4; ++i)
            {
                char id[24];
                std::snprintf(id, sizeof(id), "##aim_check_%d", i);
                SmallToggle(id, kLabels[i], main_min.x + 440.0f + (i % 2) * 190.0f, main_min.y + 288.0f + (i / 2) * 27.0f, 170.0f,
                            *checks[i], aim_check_fade[i], aim_check_hover[i], sa_f, ia && !aim_bone_popup_open);
            }
        }

        if (aim_bone_popup_open)
        {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            const float popup_w = bone_btn_max.x - bone_btn.x;
            const float row_h = 22.f;
            const float pad_v = 6.f;
            const float popup_h = row_h * 7.f + pad_v * 2.f;
            const ImVec2 pop_min(bone_btn.x, bone_btn_max.y + 4.f);
            const ImVec2 pop_max(pop_min.x + popup_w, pop_min.y + popup_h);

            fg->AddRectFilled(pop_min, pop_max, IM_COL32(16, 16, 18, a), 3.f);
            fg->AddRect(pop_min, pop_max, IM_COL32(34, 34, 40, a), 3.f, 0, 1.f);

            bool anyHovered = false;
            ImFont* tf = Theme::TitleFont();
            for (int i = 0; i < 7; ++i)
            {
                const ImVec2 row_min(pop_min.x + 3.f, pop_min.y + pad_v + row_h * i);
                const ImVec2 row_max(pop_max.x - 3.f, row_min.y + row_h);
                bool hov = content_interactive && MouseIn(row_min, row_max);
                if (hov) { anyHovered = true; ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }

                float target_f = hov ? 1.f : 0.f;
                aim_bone_row_hover[i] += (target_f - aim_bone_row_hover[i]) * std::min(1.f, dt * 14.f);

                bool checked = (bone_mask & (1 << i)) != 0;

                if (checked)
                    fg->AddRectFilled(row_min, row_max, IM_COL32(28, 28, 34, a), 2.f);

                if (aim_bone_row_hover[i] > 0.01f)
                {
                    int ha = static_cast<int>(70.f * aim_bone_row_hover[i] * content_alpha);
                    fg->AddRectFilled(row_min, row_max, IM_COL32(44, 44, 52, ha), 2.f);
                }

                if (checked)
                    fg->AddRectFilled(ImVec2(row_min.x + 1.f, row_min.y + 4.f),
                                      ImVec2(row_min.x + 3.f, row_max.y - 4.f),
                                      Theme::AccentA(a), 1.f);

                ImU32 txt_col = checked
                    ? IM_COL32(230, 230, 238, a)
                    : IM_COL32(120, 120, 128, a);
                fg->AddText(tf, 12.0f,
                            ImVec2(row_min.x + 14.f, row_min.y + 5.f),
                            txt_col, kBoneLabels[i]);

                if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    bone_mask ^= (1 << i);
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                !anyHovered && !bone_hovered)
                aim_bone_popup_open = false;
        }
    }

    bool MsStepButton(float x, float cy, const char* text, float alpha, bool interactive)
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* tf = Theme::TitleFont();
        const int a = static_cast<int>(255.0f * alpha);
        const ImVec2 b0(x, cy - 8.0f), b1(x + 16.0f, cy + 8.0f);
        const bool hov = interactive && MouseIn(b0, b1);
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(b0, b1, hov ? IM_COL32(34, 34, 40, a) : IM_COL32(22, 22, 26, a), 3.0f);
        const ImVec2 ts = tf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, text);
        bg->AddText(tf, 12.0f, ImVec2(x + 8.0f - ts.x * 0.5f, cy - ts.y * 0.5f - 1.0f),
                    hov ? IM_COL32(235, 235, 240, a) : IM_COL32(160, 160, 168, a), text);
        return hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left, true);
    }

    void MsSlider(const char* label, const ImVec2& child_min, float y, float& display, float& target, bool& dragging,
                  int max_ms, int& value, float alpha, bool interactive)
    {
        target = static_cast<float>(value);
        sigma::slider(label, child_min, child_min.y + y, child_min.y + y + 20.0f, display, target, dragging,
                      static_cast<float>(max_ms), "%.0f ms", alpha, interactive, 1.f, 400.f);
        int v = static_cast<int>(std::lround(target));

        if (interactive && MouseIn(ImVec2(child_min.x + 13.0f, child_min.y + y), ImVec2(child_min.x + 389.0f, child_min.y + y + 32.0f)))
        {
            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel > 0.f) ++v;
            else if (wheel < 0.f) --v;
        }

        const float cy = child_min.y + y + 22.5f;
        if (MsStepButton(child_min.x + 396.0f, cy, "-", alpha, interactive)) --v;
        if (MsStepButton(child_min.x + 416.0f, cy, "+", alpha, interactive)) ++v;

        value = std::clamp(v, 0, max_ms);
    }

    struct MsRangeState { float lo = 0.f, hi = 0.f; int dragging = -1; int active = 1; };
    MsRangeState trig_delay_range;
    float trig_nomap_fade[1] = {};
    float trig_still_fade[1] = {}, trig_still_hover[1] = {};
    float trig_speed_display = 0.f;
    bool  trig_speed_dragging = false;
    float trig_nomap_hover[1] = {};

    void MsRangeSlider(const char* label, const ImVec2& child_min, float y, MsRangeState& st, int max_ms,
                       int& lo, int& hi, float alpha, bool interactive, float dt)
    {
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* font = sigma::fallback_font(sigma::context().text_font);
        ImFont* num_font = Theme::TextFont();
        const ImGuiIO& io = ImGui::GetIO();
        const int a = static_cast<int>(255.0f * alpha);
        const float x0 = child_min.x + 13.0f, x1 = child_min.x + 389.0f;
        const float ty = child_min.y + y + 20.0f;
        const float cy = ty + 2.5f;
        const float span = static_cast<float>(max_ms);
        auto to_x = [&](float v) { return x0 + (x1 - x0) * v / span; };
        auto to_v = [&](float x) { return static_cast<int>(std::lround(std::clamp((x - x0) / (x1 - x0), 0.f, 1.f) * span)); };

        lo = std::clamp(lo, 0, max_ms);
        hi = std::clamp(hi, lo, max_ms);

        const bool over = interactive && MouseIn(ImVec2(x0 - 8.0f, ty - 10.0f), ImVec2(x1 + 8.0f, ty + 14.0f));
        if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            const float mx = io.MousePos.x;
            const float dlo = std::fabs(mx - to_x(static_cast<float>(lo)));
            const float dhi = std::fabs(mx - to_x(static_cast<float>(hi)));
            st.dragging = dlo < dhi ? 0 : dhi < dlo ? 1 : (mx < to_x(static_cast<float>(lo)) ? 0 : 1);
            st.active = st.dragging;
        }
        if (!interactive || !io.MouseDown[ImGuiMouseButton_Left])
            st.dragging = -1;
        if (st.dragging == 0) lo = std::min(to_v(io.MousePos.x), hi);
        if (st.dragging == 1) hi = std::max(to_v(io.MousePos.x), lo);
        if (over || st.dragging >= 0)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

        int step = 0;
        if (over && io.MouseWheel != 0.f) step = io.MouseWheel > 0.f ? 1 : -1;
        if (MsStepButton(child_min.x + 396.0f, cy, "-", alpha, interactive)) step = -1;
        if (MsStepButton(child_min.x + 416.0f, cy, "+", alpha, interactive)) step = +1;
        if (step != 0)
        {
            if (st.active == 0) lo = std::clamp(lo + step, 0, hi);
            else                hi = std::clamp(hi + step, lo, max_ms);
        }

        const float k = Step(dt, 18.0f);
        st.lo += (static_cast<float>(lo) - st.lo) * k;
        st.hi += (static_cast<float>(hi) - st.hi) * k;
        if (std::fabs(st.lo - lo) < 0.01f) st.lo = static_cast<float>(lo);
        if (std::fabs(st.hi - hi) < 0.01f) st.hi = static_cast<float>(hi);

        bg->AddText(font, 13.0f, ImVec2(x0, child_min.y + y), IM_COL32(205, 205, 210, a), label);
        const char* mode = lo == hi ? "fixed" : "random in range";
        const ImVec2 ms = font->CalcTextSizeA(13.0f, FLT_MAX, 0.0f, mode);
        bg->AddText(font, 13.0f, ImVec2(x1 - ms.x, child_min.y + y), IM_COL32(88, 88, 94, a), mode);

        const float lx = to_x(st.lo), hx = to_x(st.hi);
        bg->AddRectFilled(ImVec2(x0, ty), ImVec2(x1, ty + 5.0f), IM_COL32(24, 24, 24, a), 2.5f);
        bg->AddRectFilled(ImVec2(lx, ty), ImVec2(std::max(hx, lx + 1.0f), ty + 5.0f), Theme::AccentA(a), 2.5f);
        auto knob = [&](float x, int which) {
            bg->AddCircleFilled(ImVec2(x, cy), 7.0f, IM_COL32(44, 44, 44, a), 24);
            if (st.active == which && lo != hi)
                bg->AddCircle(ImVec2(x, cy), 7.0f, Theme::AccentA(a * 3 / 4), 24, 1.5f);
        };
        knob(lx, 0);
        knob(hx, 1);

        char lt[16], ht[16];
        std::snprintf(lt, sizeof(lt), "%d", lo);
        std::snprintf(ht, sizeof(ht), "%d", hi);
        const ImU32 num_col = IM_COL32(150, 150, 160, a);
        const float ny = ty + 11.0f;
        if (lo == hi)
        {
            const ImVec2 ts = num_font->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, lt);
            bg->AddText(num_font, 11.0f, ImVec2(std::clamp(lx - ts.x * 0.5f, x0, x1 - ts.x), ny), num_col, lt);
        }
        else
        {
            const ImVec2 ls = num_font->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, lt);
            const ImVec2 hs = num_font->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, ht);
            const float mid = (lx + hx) * 0.5f;
            float lpos = lx - ls.x * 0.5f, hpos = hx - hs.x * 0.5f;
            if (lpos + ls.x + 6.0f > hpos)
            {
                lpos = mid - 3.0f - ls.x;
                hpos = mid + 3.0f;
            }
            bg->AddText(num_font, 11.0f, ImVec2(std::max(lpos, x0), ny), num_col, lt);
            bg->AddText(num_font, 11.0f, ImVec2(std::min(hpos, x1 - hs.x), ny), num_col, ht);
        }
    }

    void DrawTrigger(float content_alpha, bool content_interactive, float dt)
    {
        auto& keys = config.Aim;
        bool editable = true;
        auto& a_cfg = EditedLegit(editable);
        const float sa_f = content_alpha * (editable ? 1.0f : kLockedAlpha);
        const int sa = static_cast<int>(255.0f * sa_f);
        const bool ia = content_interactive && editable;
        if (!ia) { aim_bone_popup_open = false; trig_bone_popup_open = false; }
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 min = P(81.0f, kLegitTop);
        const ImVec2 size(820.0f, kLegitH);
        sigma::child(min, size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(min, size, ICON_EYE, LegitTitle("Triggerbot"), content_alpha);

        const RowSpec trigger_rows[] = {
            { "Enable Trigger", &a_cfg.Trigger, -1 },
        };
        DrawRows(min, "trigger", trigger_rows, 1, &aim_toggle_fade[4], &aim_hover_fade[4], sa_f, ia, dt);

        MsRangeSlider("Delay (ms)", min, 92.0f, trig_delay_range, Structs::kTriggerDelayMaxMs, a_cfg.TriggerDelayMin, a_cfg.TriggerDelayMax, sa_f, ia, dt);
        DrawIndicatorOptions(min, 206.0f, keys.TriggerIndicator, 1, content_alpha, content_interactive && !trig_bone_popup_open, dt);
        MsSlider("Shot Cooldown (ms)", min, 150.0f, aim_trigger_cooldown_display, aim_trigger_cooldown_target, aim_trigger_cooldown_dragging,
                 Structs::kTriggerCooldownMaxMs, a_cfg.TriggerCooldownMs, sa_f, ia);

        {
            const RowSpec check_rows[] = {
                { "Air check", &a_cfg.TriggerAirCheck, -1 },
                { "Flash check", &a_cfg.TriggerFlashCheck, -1 },
                { "Scope check", &a_cfg.TriggerScopeCheck, -1 },
            };
            DrawRows(ImVec2(min.x, min.y + 212.0f), "trig_checks", check_rows, 3, trig_check_fade, trig_check_hover,
                     sa_f, ia && !trig_bone_popup_open, dt);
        }

        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(min.x + 440.0f, min.y + 58.0f),
                    IM_COL32(205, 205, 210, a), "Trigger Key");
        char tkey_label[32];
        std::snprintf(tkey_label, sizeof(tkey_label), aim_trigger_key_selecting ? "[ ... ]" : "[ %s ]",
                      KeyName(keys.TriggerKey));
        const ImVec2 tkey_btn(min.x + 540.0f, min.y + 54.0f);
        const ImVec2 tkey_btn_max(tkey_btn.x + 260.0f, tkey_btn.y + 24.0f);
        bool tkey_hovered = content_interactive && MouseIn(tkey_btn, tkey_btn_max);
        if (tkey_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(tkey_btn, tkey_btn_max, IM_COL32(22, 22, 22, a), 3.0f);
        ImVec2 tts = Theme::TitleFont()->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, tkey_label);
        bg->AddText(Theme::TitleFont(), 12.0f,
                    ImVec2(tkey_btn.x + (260.0f - tts.x) * 0.5f, tkey_btn.y + 5.0f),
                    aim_trigger_key_selecting ? Theme::AccentA(a) : IM_COL32(180, 180, 188, a),
                    tkey_label);
        if (tkey_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            aim_trigger_key_selecting = !aim_trigger_key_selecting;
        if (aim_trigger_key_selecting)
        {
            if (Input::Down(VK_ESCAPE))
            {
                aim_trigger_key_selecting = false;
                keys.TriggerKey = 0;
            }
            else
            {
                static bool tk_consumed = false;
                if (tk_consumed && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000))
                    tk_consumed = false;
                if (tkey_hovered) tk_consumed = true;
                for (int vk = 1; vk < 256; ++vk)
                {
                    if (vk == VK_ESCAPE) continue;
                    if (!Input::Down(vk)) continue;
                    if (vk == VK_LBUTTON && tk_consumed) continue;
                    keys.TriggerKey = vk;
                    aim_trigger_key_selecting = false;
                    tk_consumed = false;
                    break;
                }
            }
        }

        static const char* tmode_labels[] = { "Hold", "Toggle" };
        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(min.x + 440.0f, min.y + 94.0f),
                    IM_COL32(205, 205, 210, a), "Key Mode");
        const ImVec2 tmode_btn(min.x + 540.0f, min.y + 90.0f);
        const ImVec2 tmode_btn_max(tmode_btn.x + 260.0f, tmode_btn.y + 24.0f);
        bool tmode_hovered = content_interactive && MouseIn(tmode_btn, tmode_btn_max);
        if (tmode_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(tmode_btn, tmode_btn_max, IM_COL32(22, 22, 22, a), 3.0f);
        const char* tmode_label = tmode_labels[keys.TriggerKeyMode & 1];
        ImVec2 tms = Theme::TitleFont()->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, tmode_label);
        bg->AddText(Theme::TitleFont(), 12.0f,
                    ImVec2(tmode_btn.x + (260.0f - tms.x) * 0.5f, tmode_btn.y + 5.0f),
                    IM_COL32(180, 180, 188, a), tmode_label);
        if (tmode_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            keys.TriggerKeyMode = (keys.TriggerKeyMode + 1) % 2;

        static const char* kTBoneLabels[7] = { "Head", "Neck", "Chest", "Stomach", "Arms", "Legs", "Feet" };
        int& tbone_mask = a_cfg.TriggerBoneMask;

        bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(min.x + 440.0f, min.y + 130.0f),
                    IM_COL32(205, 205, 210, sa), "Target");

        char tbone_label[96];
        if ((tbone_mask & Structs::kAimBoneMaskAll) == Structs::kAimBoneMaskAll)
            std::snprintf(tbone_label, sizeof(tbone_label), "All");
        else if (tbone_mask == 0)
            std::snprintf(tbone_label, sizeof(tbone_label), "None");
        else
        {
            tbone_label[0] = 0;
            int w = 0;
            for (int i = 0; i < 7; ++i)
            {
                if ((tbone_mask & (1 << i)) == 0) continue;
                int n = std::snprintf(tbone_label + w, sizeof(tbone_label) - w,
                                      w == 0 ? "%s" : ", %s", kTBoneLabels[i]);
                if (n <= 0) break;
                w += n;
                if (w >= (int)sizeof(tbone_label) - 4) break;
            }
        }

        const ImVec2 tbone_btn(min.x + 540.0f, min.y + 126.0f);
        const ImVec2 tbone_btn_max(tbone_btn.x + 260.0f, tbone_btn.y + 24.0f);
        bool tbone_hovered = ia && MouseIn(tbone_btn, tbone_btn_max);
        if (tbone_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bg->AddRectFilled(tbone_btn, tbone_btn_max, IM_COL32(22, 22, 22, sa), 3.0f);

        char tdisplay[64];
        std::snprintf(tdisplay, sizeof(tdisplay), "%s", tbone_label);
        const float tlabel_w = tbone_btn_max.x - tbone_btn.x - 24.0f;
        ImFont* ttf = Theme::TitleFont();
        ImVec2 ttts = ttf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, tdisplay);
        if (ttts.x > tlabel_w)
        {
            int n = (int)std::strlen(tdisplay);
            while (n > 3 && ttts.x > tlabel_w)
            {
                tdisplay[--n] = 0;
                tdisplay[n - 1] = tdisplay[n - 2] = tdisplay[n - 3] = '.';
                ttts = ttf->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, tdisplay);
            }
        }
        bg->AddText(ttf, 12.0f, ImVec2(tbone_btn.x + 10.0f, tbone_btn.y + 5.0f),
                    IM_COL32(220, 220, 228, sa), tdisplay);
        bg->AddText(ttf, 12.0f, ImVec2(tbone_btn_max.x - 16.0f, tbone_btn.y + 5.0f),
                    IM_COL32(140, 140, 150, sa), trig_bone_popup_open ? "^" : "v");

        if (tbone_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            trig_bone_popup_open = !trig_bone_popup_open;

        if (trig_bone_popup_open)
        {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            const float popup_w = tbone_btn_max.x - tbone_btn.x;
            const float row_h = 22.f;
            const float pad_v = 6.f;
            const float popup_h = row_h * 7.f + pad_v * 2.f;
            const ImVec2 pop_min(tbone_btn.x, tbone_btn_max.y + 4.f);
            const ImVec2 pop_max(pop_min.x + popup_w, pop_min.y + popup_h);

            fg->AddRectFilled(pop_min, pop_max, IM_COL32(16, 16, 18, a), 3.f);
            fg->AddRect(pop_min, pop_max, IM_COL32(34, 34, 40, a), 3.f, 0, 1.f);

            bool anyHovered = false;
            ImFont* tf = Theme::TitleFont();
            for (int i = 0; i < 7; ++i)
            {
                const ImVec2 row_min(pop_min.x + 3.f, pop_min.y + pad_v + row_h * i);
                const ImVec2 row_max(pop_max.x - 3.f, row_min.y + row_h);
                bool hov = content_interactive && MouseIn(row_min, row_max);
                if (hov) { anyHovered = true; ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }

                float target_f = hov ? 1.f : 0.f;
                trig_bone_row_hover[i] += (target_f - trig_bone_row_hover[i]) * std::min(1.f, dt * 14.f);

                bool checked = (tbone_mask & (1 << i)) != 0;

                if (checked)
                    fg->AddRectFilled(row_min, row_max, IM_COL32(28, 28, 34, a), 2.f);
                if (trig_bone_row_hover[i] > 0.01f)
                {
                    int ha = static_cast<int>(70.f * trig_bone_row_hover[i] * content_alpha);
                    fg->AddRectFilled(row_min, row_max, IM_COL32(44, 44, 52, ha), 2.f);
                }
                if (checked)
                    fg->AddRectFilled(ImVec2(row_min.x + 1.f, row_min.y + 4.f),
                                      ImVec2(row_min.x + 3.f, row_max.y - 4.f),
                                      Theme::AccentA(a), 1.f);

                ImU32 txt_col = checked
                    ? IM_COL32(230, 230, 238, a)
                    : IM_COL32(120, 120, 128, a);
                fg->AddText(tf, 12.0f,
                            ImVec2(row_min.x + 14.f, row_min.y + 5.f),
                            txt_col, kTBoneLabels[i]);

                if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    tbone_mask ^= (1 << i);
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !anyHovered && !tbone_hovered)
                trig_bone_popup_open = false;
        }

        {
            const RowSpec still_row[] = { { "Only when still", &a_cfg.TriggerStillOnly, -1 } };
            DrawRows(ImVec2(min.x + 427.0f, min.y + 158.0f), "trig_still", still_row, 1, trig_still_fade, trig_still_hover,
                     sa_f, ia && !trig_bone_popup_open, dt);
            const bool on = a_cfg.TriggerStillOnly;
            sigma::slider("Max speed (cl_showpos vel)", ImVec2(min.x + 427.0f, min.y), min.y + 234.0f, min.y + 252.0f,
                          trig_speed_display, a_cfg.TriggerMaxSpeed, trig_speed_dragging, 100.0f, "%.0f",
                          sa_f * (on ? 1.0f : 0.45f), ia && on && !trig_bone_popup_open, 1.f, 386.0f);
            a_cfg.TriggerMaxSpeed = std::clamp(std::round(a_cfg.TriggerMaxSpeed), 0.f, 100.f);
        }


        const RowSpec nomap_row[] = { { "Fire without map data", &keys.TriggerNoMapFallback, -1 } };
        DrawRows(ImVec2(min.x + 427.0f, min.y + 124.0f), "trig_nomap", nomap_row, 1, trig_nomap_fade, trig_nomap_hover,
                 content_alpha, content_interactive && !trig_bone_popup_open, dt);
        if (const auto frame = sdk.Latest(); frame && frame->visMapMissing)
        {
            char msg[200];
            std::snprintf(msg, sizeof(msg),
                "No collision map for \"%s\": the trigger can't check walls here.\n"
                "Run Tests/BuildWorkshopMaps.bat after downloading the map, or\n"
                "enable \"Fire without map data\" (game spotted only).", frame->mapName.c_str());
            bg->AddText(Theme::TextFont(), 11.0f, ImVec2(min.x + 16.0f, min.y + 270.0f), IM_COL32(236, 170, 64, a), msg);
        }
    }

    struct RcsSlider { float display = 0.f, target = 0.f; bool dragging = false; };
    RcsSlider rcs_start_slider, rcs_end_slider, rcs_x_slider, rcs_y_slider;
    float rcs_toggle_fade[2] = {};
    float rcs_hover_fade[2] = {};

    void DrawRcs(float content_alpha, bool content_interactive, float dt)
    {
        auto& keys = config.Aim;
        bool editable = true;
        auto& a_cfg = EditedLegit(editable);
        const float sa_f = content_alpha * (editable ? 1.0f : kLockedAlpha);
        const bool ia = content_interactive && editable;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 min = P(81.0f, kLegitTop);
        const ImVec2 size(820.0f, kLegitH);
        sigma::child(min, size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(min, size, ICON_SLIDERS, LegitTitle("RCS"), content_alpha);

        const RowSpec enable_row[] = { { "Enable", &a_cfg.Rcs, -1 } };
        DrawRows(min, "rcs", enable_row, 1, &rcs_toggle_fade[0], &rcs_hover_fade[0], sa_f, ia, dt);

        const RowSpec return_row[] = { { "Return crosshair", &a_cfg.RcsReturn, -1 } };
        DrawRows(ImVec2(min.x, min.y + 27.0f), "rcs_return", return_row, 1, &rcs_toggle_fade[1], &rcs_hover_fade[1],
                 sa_f * (a_cfg.Rcs ? 1.0f : kLockedAlpha), ia && a_cfg.Rcs, dt);

        auto slider = [&](const char* label, float y, RcsSlider& sl, float value, float max, const char* fmt, float alpha, bool enabled) {
            sl.target = value;
            sigma::slider(label, min, min.y + y, min.y + y + 20.0f, sl.display, sl.target, sl.dragging, max, fmt,
                          alpha, enabled, 1.f, 400.f);
            return sl.target;
        };

        a_cfg.RcsBulletStart = std::clamp(static_cast<int>(std::lround(
            slider("Bullet start", 104.0f, rcs_start_slider, static_cast<float>(a_cfg.RcsBulletStart), 30.0f, "%.0f", sa_f, ia))), 1, 30);
        a_cfg.RcsBulletEnd = std::clamp(static_cast<int>(std::lround(
            slider("Bullet end", 142.0f, rcs_end_slider, static_cast<float>(a_cfg.RcsBulletEnd), 30.0f, "%.0f", sa_f, ia))), 1, 30);
        if (a_cfg.RcsBulletEnd < a_cfg.RcsBulletStart)
            a_cfg.RcsBulletEnd = a_cfg.RcsBulletStart;
        a_cfg.RcsX = std::clamp(slider("X", 180.0f, rcs_x_slider, a_cfg.RcsX, 2.0f, "%.3f", sa_f, ia), 0.f, 2.f);
        a_cfg.RcsY = std::clamp(slider("Y", 218.0f, rcs_y_slider, a_cfg.RcsY, 2.0f, "%.3f", sa_f, ia), 0.f, 2.f);
        DrawGameSettings(ImVec2(min.x + 440.0f, min.y + 56.0f), a, nullptr);


    }

    RcsSlider hz_deadzone, hz_switch, hz_aimtime, hz_curve, hz_min, hz_max, hz_x1, hz_x2, hz_y1, hz_y2;
    float hz_toggle_fade[2] = {}, hz_hover_fade[2] = {};
    float hz_path_anim = 0.f, hz_path_hover[2] = {};
    float hz_type_anim = 0.f, hz_type_hover[2] = {};
    int   hz_graph_drag = -1;

    void DrawHumanization(float alpha, bool interactive, float dt)
    {
        if (alpha <= 0.005f)
            return;
        bool editable = true;
        auto& h = EditedLegit(editable);
        const float sa_f = alpha * (editable ? 1.0f : kLockedAlpha);
        const bool ia = interactive && editable && !aim_bone_popup_open;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        const int sa = static_cast<int>(255.0f * sa_f);

        const ImVec2 min = P(81.0f, kLegitTop + kHumanTop);
        const ImVec2 size(820.0f, kHumanH);
        bg->AddLine(ImVec2(min.x + 1.0f, min.y), ImVec2(min.x + size.x - 1.0f, min.y), IM_COL32(22, 22, 22, static_cast<int>(255.0f * alpha)));
        sigma::child_header(min, size, ICON_GEAR, LegitTitle("Humanization"), alpha);

        constexpr float kColW = 273.0f;
        auto slider = [&](const ImVec2& col, const char* label, float y, RcsSlider& sl, float& value, float max,
                          const char* fmt, bool on) {
            sl.target = value;
            sigma::slider(label, col, col.y + y, col.y + y + 18.0f, sl.display, sl.target, sl.dragging, max, fmt,
                          sa_f * (on ? 1.0f : kLockedAlpha), ia && on, 1.f, kColW - 3.0f);
            value = std::clamp(sl.target, 0.0f, max);
        };
        auto caption = [&](const ImVec2& col, float y, const char* text) {
            bg->AddText(Theme::TitleFont(), 12.0f, ImVec2(col.x + 13.0f, col.y + y), IM_COL32(205, 205, 210, sa), text);
        };

        const ImVec2 c1 = min;
        const RowSpec rows[] = {
            { "Enable Humanization", &h.HumanEnabled, -1 },
            { "Deadzone", &h.Deadzone, -1 },
        };
        DrawRows(c1, "humanize", rows, 2, hz_toggle_fade, hz_hover_fade, sa_f, ia, dt);
        slider(c1, "Deadzone Radius", 98.0f, hz_deadzone, h.DeadzonePx, 20.0f, "%.0f px", h.Deadzone);
        float switch_ms = static_cast<float>(h.AimbotSwitchDelayMs);
        slider(c1, "Target Switch Delay", 134.0f, hz_switch, switch_ms, static_cast<float>(Structs::kAimSwitchDelayMaxMs), "%.0f ms", true);
        h.AimbotSwitchDelayMs = static_cast<int>(std::lround(switch_ms));
        slider(c1, "Max Aim Time", 170.0f, hz_aimtime, h.MaxAimTime, 2.0f, "%.2f s", true);
        caption(c1, 206.0f, "Aim Path");
        static const char* kPaths[] = { "Linear", "Arc" };
        DrawSegment(ImVec2(c1.x + 13.0f, c1.y + 224.0f), ImVec2(kColW - 27.0f, 24.0f), kPaths, 2, h.AimPath,
                    hz_path_anim, hz_path_hover, sa_f, ia, dt);
        slider(c1, "Path Curve", 262.0f, hz_curve, h.PathCurve, 100.0f, "%.0f %%", h.AimPath == 1);

        const ImVec2 c2(min.x + kColW, min.y);
        const bool curve = h.SmoothType == 1;
        caption(c2, 52.0f, "Smoothing Type");
        static const char* kTypes[] = { "Classic", "Speed Curve" };
        DrawSegment(ImVec2(c2.x + 13.0f, c2.y + 70.0f), ImVec2(kColW - 27.0f, 24.0f), kTypes, 2, h.SmoothType,
                    hz_type_anim, hz_type_hover, sa_f, ia, dt);
        slider(c2, "Min Speed", 106.0f, hz_min, h.MinSpeed, 25.0f, "%.1f %%", curve);
        slider(c2, "Max Speed", 140.0f, hz_max, h.MaxSpeed, 25.0f, "%.1f %%", curve);
        slider(c2, "Bezier X1", 174.0f, hz_x1, h.BezierX1, 1.0f, "%.2f", curve);
        slider(c2, "Bezier X2", 208.0f, hz_x2, h.BezierX2, 1.0f, "%.2f", curve);
        slider(c2, "Bezier Y1", 242.0f, hz_y1, h.BezierY1, 1.0f, "%.2f", curve);
        slider(c2, "Bezier Y2", 276.0f, hz_y2, h.BezierY2, 1.0f, "%.2f", curve);
        if (h.MaxSpeed < h.MinSpeed) h.MaxSpeed = h.MinSpeed;

        const ImVec2 c3(min.x + 2.0f * kColW, min.y);
        caption(c3, 52.0f, "Speed Curve");
        const float graph_a = curve ? 1.0f : kLockedAlpha;
        const int ga = static_cast<int>(255.0f * sa_f * graph_a);
        const ImVec2 box_min(c3.x + 14.0f, c3.y + 72.0f), box_max(c3.x + kColW - 12.0f, min.y + size.y - 14.0f);
        bg->AddRectFilled(box_min, box_max, IM_COL32(9, 9, 11, sa), 4.0f);
        bg->AddRect(box_min, box_max, IM_COL32(40, 40, 46, sa), 4.0f);
        const ImVec2 g0(box_min.x + 10.0f, box_max.y - 10.0f), g1(box_max.x - 10.0f, box_min.y + 10.0f);
        const float gw = g1.x - g0.x, gh = g0.y - g1.y;
        for (int i = 1; i < 4; ++i)
        {
            const float gx = g0.x + gw * i / 4.0f, gy = g0.y - gh * i / 4.0f;
            bg->AddLine(ImVec2(gx, g1.y), ImVec2(gx, g0.y), IM_COL32(26, 26, 30, sa));
            bg->AddLine(ImVec2(g0.x, gy), ImVec2(g1.x, gy), IM_COL32(26, 26, 30, sa));
        }
        auto toScreen = [&](float x, float y) { return ImVec2(g0.x + gw * x, g0.y - gh * y); };
        ImVec2 pts[64];
        for (int i = 0; i < 64; ++i)
        {
            const float x = i / 63.0f;
            pts[i] = toScreen(x, AimHumanizer::BezierY(x, h.BezierX1, h.BezierY1, h.BezierX2, h.BezierY2));
        }
        const ImVec2 p1 = toScreen(h.BezierX1, h.BezierY1), p2 = toScreen(h.BezierX2, h.BezierY2);
        bg->AddLine(toScreen(0, 0), p1, IM_COL32(90, 90, 100, ga), 1.0f);
        bg->AddLine(toScreen(1, 1), p2, IM_COL32(90, 90, 100, ga), 1.0f);
        bg->AddPolyline(pts, 64, IM_COL32(225, 225, 232, ga), ImDrawFlags_None, 2.0f);
        bg->AddCircleFilled(p1, 5.0f, IM_COL32(220, 50, 80, ga), 16);
        bg->AddCircleFilled(p2, 5.0f, IM_COL32(70, 120, 230, ga), 16);
        ImFont* tf = Theme::TextFont();
        bg->AddText(tf, 11.0f, ImVec2(box_min.x + 6.0f, box_min.y + 4.0f), IM_COL32(150, 150, 160, ga), "Speed (Y)");
        const char* xl = "Dist (X)";
        const ImVec2 xs = tf->CalcTextSizeA(11.0f, FLT_MAX, 0.0f, xl);
        bg->AddText(tf, 11.0f, ImVec2(box_max.x - 6.0f - xs.x, box_max.y - 4.0f - xs.y), IM_COL32(150, 150, 160, ga), xl);

        const ImGuiIO& io = ImGui::GetIO();
        if (!io.MouseDown[ImGuiMouseButton_Left] || !ia || !curve)
            hz_graph_drag = -1;
        auto near_point = [&](const ImVec2& p) { const float dx = io.MousePos.x - p.x, dy = io.MousePos.y - p.y; return dx * dx + dy * dy < 81.0f; };
        if (ia && curve && hz_graph_drag < 0)
        {
            const int hover = near_point(p1) ? 0 : near_point(p2) ? 1 : -1;
            if (hover >= 0)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) hz_graph_drag = hover;
            }
        }
        if (hz_graph_drag >= 0)
        {
            const float x = std::clamp((io.MousePos.x - g0.x) / gw, 0.0f, 1.0f);
            const float y = std::clamp((g0.y - io.MousePos.y) / gh, 0.0f, 1.0f);
            if (hz_graph_drag == 0) { h.BezierX1 = x; h.BezierY1 = y; }
            else                    { h.BezierX2 = x; h.BezierY2 = y; }
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
    }

    void DrawAim(float content_alpha, bool content_interactive, float dt, int subtab)
    {
        DrawLegitBar(content_alpha, content_interactive, dt);
        const bool panels_interactive = content_interactive && !legit_picker_open && !g.picker.open;
        if (subtab == 0)
        {
            DrawAimbot(content_alpha, panels_interactive, dt);
            const float grown = std::clamp((g_menuH - kMenuHBase) / (kMenuHTall - kMenuHBase), 0.0f, 1.0f);
            DrawHumanization(content_alpha * grown * grown, panels_interactive && grown > 0.98f, dt);
        }
        else if (subtab == 1) DrawTrigger(content_alpha, panels_interactive, dt);
        else DrawRcs(content_alpha, panels_interactive, dt);
    }

    ImU32 LineupTypeColor(int type, float alpha)
    {
        ImU32 c;
        switch (type)
        {
        case 43: c = IM_COL32(250, 240, 140, 255); break;
        case 44: c = IM_COL32(255, 110, 90, 255); break;
        case 45: c = IM_COL32(200, 200, 210, 255); break;
        case 46: case 48: c = IM_COL32(255, 160, 60, 255); break;
        case 47: c = IM_COL32(150, 150, 200, 255); break;
        default: c = Theme::AccentA(255); break;
        }
        return Theme::WithAlpha(c, alpha);
    }

    void DrawPlayersCard(float content_alpha, bool content_interactive, float dt)
    {
        auto& m = config.Misc;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* text = Theme::TextFont();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 bomb_min = P(81.0f, 70.0f);
        const ImVec2 bomb_size(405.0f, 180.0f);
        sigma::child(bomb_min, bomb_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(bomb_min, bomb_size, ICON_SLIDERS, "Bomb Timer", content_alpha);
        const RowSpec bomb_rows[] = {
            { "Enabled", &m.Bomb.Enabled, -1 },
            { "World Marker", &m.Bomb.WorldMarker, -1 },
        };
        DrawRows(bomb_min, "misc_bomb", bomb_rows, 2, g.misc_bomb_fade, g.misc_bomb_hover, content_alpha, content_interactive, dt);
        bg->AddText(text, 11.0f, ImVec2(bomb_min.x + 16.0f, bomb_min.y + 148.0f),
                    IM_COL32(120, 120, 128, a), "Panel is draggable while the menu is open.");

        const ImVec2 timers_min = P(81.0f, 262.0f);
        const ImVec2 timers_size(405.0f, 180.0f);
        sigma::child(timers_min, timers_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(timers_min, timers_size, ICON_SLIDERS, "Utility Timers", content_alpha);
        const RowSpec timer_rows[] = {
            { "Smoke Timer", &m.UtilityTimers.Smoke, -1 },
            { "Molotov / Incendiary Timer", &m.UtilityTimers.Molotov, 5 },
            { "Grenade ESP", &m.UtilityTimers.GrenadeEsp, -1 },
        };
        DrawRows(timers_min, "misc_timers", timer_rows, 3, g.misc_timers_fade, g.misc_timers_hover, content_alpha, content_interactive, dt);

        const ImVec2 spec_min = P(498.0f, 70.0f);
        const ImVec2 spec_size(405.0f, 180.0f);
        sigma::child(spec_min, spec_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(spec_min, spec_size, ICON_PLAYER, "Spectator List", content_alpha);
        const RowSpec spec_rows[] = {
            { "Enabled", &m.Spectators.Enabled, -1 },
        };
        DrawRows(spec_min, "misc_spec", spec_rows, 1, g.misc_spec_fade, g.misc_spec_hover, content_alpha, content_interactive, dt);
    }

    void DrawWebRadarCard(float content_alpha, bool content_interactive, float dt)
    {
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        const ImVec2 web_min = P(601.f, 70.f);
        const ImVec2 web_size(300.0f, 395.0f);
        sigma::child(web_min, web_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(web_min, web_size, ICON_SLIDERS, "Web Radar", content_alpha);
        const RowSpec web_rows[] = {
            { "Enable", &config.Misc.WebRadar.Enabled, -1 },
            { "Allow LAN (phone)", &config.Misc.WebRadar.AllowLan, -1 },
            { "Public link (internet)", &config.Misc.WebRadar.Public, -1 },
        };
        DrawRows(web_min, "visuals_webradar", web_rows, 3, g.webradar_toggle_fade, g.webradar_hover_fade, content_alpha, content_interactive, dt);

        const int a = static_cast<int>(255.0f * content_alpha);
        const float text_x = web_min.x + 13.0f;
        const float wrap_w = web_size.x - 26.0f;

        {
            static const char* kStyles[] = { "Black", "Original" };
            constexpr int kStyleCount = 2;
            int& style = config.Misc.WebRadar.MapStyle;
            style = std::clamp(style, 0, kStyleCount - 1);
            ImFont* tf = Theme::TitleFont();
            dl->AddText(tf, 12.0f, ImVec2(text_x + 3.0f, web_min.y + 140.0f), IM_COL32(205, 205, 210, a), "Map style");

            const ImVec2 btn(web_min.x + web_size.x - 14.0f - 160.0f, web_min.y + 136.0f);
            const ImVec2 btn_max(btn.x + 160.0f, btn.y + 24.0f);
            const bool btn_hovered = content_interactive && MouseIn(btn, btn_max);
            if (btn_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(btn, btn_max, IM_COL32(22, 22, 22, a), 3.0f);
            dl->AddText(tf, 12.0f, ImVec2(btn.x + 10.0f, btn.y + 5.0f), IM_COL32(220, 220, 228, a), kStyles[style]);
            dl->AddText(tf, 12.0f, ImVec2(btn_max.x - 16.0f, btn.y + 5.0f), IM_COL32(140, 140, 150, a), g.webradar_style_open ? "^" : "v");
            if (btn_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                g.webradar_style_open = !g.webradar_style_open;

            if (g.webradar_style_open)
            {
                ImDrawList* fg = ImGui::GetForegroundDrawList();
                const float row_h = 22.f, pad_v = 6.f;
                const ImVec2 pop_min(btn.x, btn_max.y + 4.f);
                const ImVec2 pop_max(btn_max.x, pop_min.y + row_h * kStyleCount + pad_v * 2.f);
                fg->AddRectFilled(pop_min, pop_max, IM_COL32(16, 16, 18, a), 3.f);
                fg->AddRect(pop_min, pop_max, IM_COL32(34, 34, 40, a), 3.f, 0, 1.f);

                bool anyHovered = false;
                for (int i = 0; i < kStyleCount; ++i)
                {
                    const ImVec2 row_min(pop_min.x + 3.f, pop_min.y + pad_v + row_h * i);
                    const ImVec2 row_max(pop_max.x - 3.f, row_min.y + row_h);
                    const bool hov = content_interactive && MouseIn(row_min, row_max);
                    if (hov) { anyHovered = true; ImGui::SetMouseCursor(ImGuiMouseCursor_Hand); }
                    g.webradar_style_hover[i] += ((hov ? 1.f : 0.f) - g.webradar_style_hover[i]) * std::min(1.f, dt * 14.f);

                    const bool checked = style == i;
                    if (checked)
                        fg->AddRectFilled(row_min, row_max, IM_COL32(28, 28, 34, a), 2.f);
                    if (g.webradar_style_hover[i] > 0.01f)
                        fg->AddRectFilled(row_min, row_max, IM_COL32(44, 44, 52, static_cast<int>(70.f * g.webradar_style_hover[i] * content_alpha)), 2.f);
                    if (checked)
                        fg->AddRectFilled(ImVec2(row_min.x + 1.f, row_min.y + 4.f), ImVec2(row_min.x + 3.f, row_max.y - 4.f), Theme::AccentA(a), 1.f);
                    fg->AddText(tf, 12.0f, ImVec2(row_min.x + 14.f, row_min.y + 5.f),
                                checked ? IM_COL32(230, 230, 238, a) : IM_COL32(120, 120, 128, a), kStyles[i]);

                    if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    {
                        style = i;
                        g.webradar_style_open = false;
                    }
                }
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !anyHovered && !btn_hovered)
                    g.webradar_style_open = false;
            }
        }

        if (!config.Misc.WebRadar.Enabled)
        {
            return;
        }
        const std::string link = WebRadar::Link();
        const std::string status = WebRadar::Status();
        ImFont* font = Theme::TextFont();
        const ImVec4 clip(text_x, web_min.y, web_min.x + web_size.x - 13.0f, web_min.y + web_size.y);
        dl->AddText(font, 11.5f, ImVec2(text_x, web_min.y + 176.0f), Theme::AccentA(a), link.empty() ? "starting..." : link.c_str(), nullptr, 0.0f, &clip);
        dl->AddText(font, 11.0f, ImVec2(text_x, web_min.y + 194.0f), IM_COL32(110, 110, 118, a), status.c_str(), nullptr, wrap_w);

        const ImVec2 bmin(text_x, web_min.y + web_size.y - 36.0f);
        const ImVec2 bmax(bmin.x + 104.0f, bmin.y + 24.0f);
        const bool can_copy = content_interactive && !link.empty();
        const bool hovered = can_copy && MouseIn(bmin, bmax);
        g.webradar_copy_hover += ((hovered ? 1.0f : 0.0f) - g.webradar_copy_hover) * Step(dt, 14.0f);
        if (hovered)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                ImGui::SetClipboardText(link.c_str());
                g.webradar_copied_ms = GetTickCount64();
            }
        }
        const bool copied = GetTickCount64() - g.webradar_copied_ms < 1500;
        const float hv = Smooth(g.webradar_copy_hover);
        dl->AddRectFilled(bmin, bmax, Theme::AccentA(static_cast<int>((can_copy ? 60.0f + 50.0f * hv : 25.0f) * content_alpha)), 4.0f);
        dl->AddRect(bmin, bmax, Theme::AccentA(static_cast<int>((can_copy ? 170.0f : 70.0f) * content_alpha)), 4.0f, 0, 1.0f);
        const char* label = copied ? "Copied!" : "Copy link";
        const ImVec2 ts = Theme::TitleFont()->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, label);
        dl->AddText(Theme::TitleFont(), 12.0f, ImVec2(std::floor((bmin.x + bmax.x - ts.x) * 0.5f), std::floor((bmin.y + bmax.y - ts.y) * 0.5f)),
                    IM_COL32(235, 235, 240, can_copy ? a : a / 2), label);
    }

    void DrawRadarCard(float content_alpha, bool content_interactive, float dt)
    {
        auto& r = config.Misc.Radar;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* text = Theme::TextFont();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 min = P(81.0f, 70.0f);
        const ImVec2 size(500.0f, 395.0f);
        sigma::child(min, size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(min, size, ICON_SLIDERS, "Radar  (read only)", content_alpha);

        const RowSpec rows[] = {
            { "Enabled", &r.Enabled, -1 },
            { "Show teammates", &r.ShowTeam, -1 },
            { "Show dead / dormant", &r.ShowDead, -1 },
        };
        DrawRows(min, "radar_rows", rows, 3, g.radar_toggle_fade, g.radar_hover_fade, content_alpha, content_interactive, dt);

    }

    void DrawTrajectory(float alpha, bool interactive, float dt)
    {
        auto& cfg = config.Misc.Trajectory;
        UpdatePickerHover();
        interactive = interactive && !g.picker.open;
        const ImVec2 min=P(81.f,70.f),size(400.f,240.f);
        sigma::child(min,size,3.f,IM_COL32(14,14,14,255),IM_COL32(22,22,22,255),IM_COL32(5,5,5,255),alpha);
        sigma::child_header(min,size,ICON_EYE,"Utility trajectory",alpha);
        const RowSpec rows[]{{"Trajectory",&cfg.Enabled,-1}};
        DrawRows(min,"trajectory",rows,1,&g.trajectory_enabled_fade,&g.trajectory_enabled_hover,alpha,interactive,dt);
        ImDrawList* bg=ImGui::GetBackgroundDrawList();const int a=static_cast<int>(255*alpha);
        bg->AddText(Theme::TextFont(),13.f,ImVec2(min.x+13,min.y+83),IM_COL32(220,220,228,a),"Path color");
        const ImVec2 color(min.x+234,min.y+89);
        ColorRing(bg,color,cfg.Color,kOwnerTrajectory,g.trajectory_color_hover,alpha,interactive,dt,ImVec2(color.x+16,color.y-18));
        const std::string state=UtilityTrajectory::Status();
        bg->AddText(Theme::TextFont(),11.f,ImVec2(min.x+16,min.y+135),IM_COL32(155,155,168,a),state.c_str(),nullptr,365.f);
    }

    void DrawLineupEditor()
    {
        if (!g.lineup_edit_id) return;
        if (g.displayed_tab != kTabGrenade || g.utility_subtab != 0 ||
            grenadeLineups.CurrentLineupMap() != g.lineup_draft.map) {
            g.lineup_edit_id = 0;
            return;
        }
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        constexpr int a = 255;
        bg->AddRectFilled(P(4.f, 4.f), P(kMenuW - 4.f, g_menuH - 4.f), IM_COL32(0, 0, 0, 150), 4.f);

        const ImVec2 boxMin = P(kMenuW * 0.5f - 190.f, g_menuH * 0.5f - 118.f);
        const ImVec2 boxMax(boxMin.x + 380.f, boxMin.y + 236.f);
        bg->AddRectFilled(boxMin, boxMax, IM_COL32(16, 16, 18, a), 5.f);
        bg->AddRect(boxMin, boxMax, IM_COL32(40, 40, 46, a), 5.f);
        auto boxText = [&](float x, float y, const char* t, ImU32 c, ImFont* f, float fs) {
            bg->AddText(f, fs, ImVec2(boxMin.x + x, boxMin.y + y), c, t);
        };
        boxText(20, 16, "Edit lineup", IM_COL32(235, 235, 240, a), Theme::TitleFont(), 13.f);
        boxText(20, 34, g.lineup_draft.map.c_str(), IM_COL32(130, 130, 140, a), Theme::TextFont(), 11.f);

        bool submit = false;
        auto field = [&](const char* label, float y, const char* id, const char* hint, char* buf, size_t size, bool first) {
            boxText(20, y, label, IM_COL32(205, 205, 210, a), Theme::TitleFont(), 12.f);
            ImGui::SetNextWindowPos(ImVec2(boxMin.x + 20.f, boxMin.y + y + 18.f));
            ImGui::SetNextWindowSize(ImVec2(340.f, 30.f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9, 7));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f);
            ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(26, 26, 30, a));
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(220, 220, 228, a));
            ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(95, 95, 106, a));
            ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, Theme::AccentA(90));
            if (first && !g.lineup_edit_focused) ImGui::SetNextWindowFocus();
            if (ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                    ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoBackground | (first ? 0 : ImGuiWindowFlags_NoFocusOnAppearing))) {
                if (first && !g.lineup_edit_focused) { ImGui::SetKeyboardFocusHere(); g.lineup_edit_focused = true; }
                ImGui::SetNextItemWidth(-1.f);
                submit |= ImGui::InputTextWithHint("##field", hint, buf, size,
                    ImGuiInputTextFlags_EnterReturnsTrue | (first ? ImGuiInputTextFlags_AutoSelectAll : 0));
            }
            ImGui::End();
            ImGui::PopStyleColor(4); ImGui::PopStyleVar(4);
        };
        field("Name", 58.f, "##lineupEditName", "e.g. CT smoke", g.lineup_edit_buf, sizeof(g.lineup_edit_buf), true);
        field("Description", 110.f, "##lineupEditNote", "optional", g.lineup_note_buf, sizeof(g.lineup_note_buf), false);

        if (!g.lineup_edit_error.empty())
            bg->AddText(Theme::TextFont(), 11.f, ImVec2(boxMin.x + 20.f, boxMin.y + 164.f), IM_COL32(236, 120, 110, a),
                        g.lineup_edit_error.c_str(), nullptr, 340.f);

        bool open = true;
        const float by = 184.f;
        const bool cancel = sigma::button("Cancel", ImVec2(boxMin.x + 20.f, boxMin.y + by), ImVec2(165.f, 32.f),
                                          g.lineup_edit_btn_fade[0], 12.f, 1.f, true) || ImGui::IsKeyPressed(ImGuiKey_Escape);
        const bool save = sigma::button("Save", ImVec2(boxMin.x + 195.f, boxMin.y + by), ImVec2(165.f, 32.f),
                                        g.lineup_edit_btn_fade[1], 12.f, 1.f, true) || submit;
        if (save) {
            g.lineup_draft.name = g.lineup_edit_buf;
            g.lineup_draft.note = g.lineup_note_buf;
            if (grenadeLineups.Edit(g.lineup_edit_id, g.lineup_draft, g.lineup_edit_error)) open = false;
        }
        if (cancel) open = false;
        if (!open) { g.lineup_edit_id = 0; ImGui::ClearActiveID(); }
    }

    void DrawLineups(float content_alpha, bool content_interactive, float dt)
    {
        auto& m = config.Misc;
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        ImFont* text = Theme::TextFont();
        const int a = static_cast<int>(255.0f * content_alpha);

        const ImVec2 lu_min = P(81.0f, 70.0f);
        const ImVec2 lu_size(820.0f, 395.0f);
        sigma::child(lu_min, lu_size, 3.0f, IM_COL32(14, 14, 14, 255), IM_COL32(22, 22, 22, 255), IM_COL32(5, 5, 5, 255), content_alpha);
        sigma::child_header(lu_min, lu_size, ICON_SLIDERS, "Grenade Lineups", content_alpha);

        char eid[32]; ImFormatString(eid, IM_ARRAYSIZE(eid), "##lu_enabled");
        sigma::checkbox(eid, "Enabled",
                        ImVec2(lu_min.x + 16.f, lu_min.y + 38.f), ImVec2(263.f, 29.f),
                        ImVec2(lu_min.x + 13.f, lu_min.y + 47.f),
                        ImVec2(lu_min.x + 248.f, lu_min.y + 45.f),
                        m.Lineups.Enabled, g.lineup_enabled_fade, g.lineup_enabled_hover,
                        13.f, false, content_alpha, content_interactive, false);

        const std::string map = grenadeLineups.CurrentMap();
        const std::string lineupMap = grenadeLineups.CurrentLineupMap();
        const std::string map_text = map.empty() ? "no map detected"
                                   : lineupMap != map ? map + "  ->  " + lineupMap : map;
        const char* map_label = map_text.c_str();
        const ImVec2 map_ts = text->CalcTextSizeA(12.f, FLT_MAX, 0.f, map_label);
        bg->AddText(text, 12.f, ImVec2(lu_min.x + lu_size.x - 14.f - map_ts.x, lu_min.y + 16.f),
                    IM_COL32(120, 120, 128, a), map_label);

        if (m.Lineups.Range < 100.f) m.Lineups.Range = 100.f;
        sigma::slider("Marker Distance", lu_min,
                      lu_min.y + 70.f, lu_min.y + 92.f,
                      g.lineup_range_value, m.Lineups.Range,
                      g.lineup_range_dragging, 5000.f, "%.0f u",
                      content_alpha, content_interactive, 1.f, lu_size.x - 20.f);

        const ImVec2 list_min(lu_min.x + 10.f, lu_min.y + 110.f);
        const ImVec2 list_max(lu_min.x + lu_size.x - 10.f, lu_min.y + lu_size.y - 24.f);
        bg->AddRectFilled(list_min, list_max, IM_COL32(10, 10, 11, a), 2.f);

        if (map.empty())
        {
            const char* hint = "Join a map to see and save its lineups.";
            const ImVec2 hts = text->CalcTextSizeA(12.f, FLT_MAX, 0.f, hint);
            bg->AddText(text, 12.f, ImVec2(list_min.x + (list_max.x - list_min.x - hts.x) * 0.5f, list_min.y + 60.f),
                        IM_COL32(120, 120, 128, a), hint);
            return;
        }

        const std::vector<GrenadeLineups::View> all_lineups = grenadeLineups.ListForMap(map);
        static constexpr int kFilterDef[5] = { 45, 46, 43, 44, 47 };
        static const char* kFilterName[5] = { "Smoke", "Molotov", "Flash", "HE", "Decoy" };
        auto matches = [](int filter, int type) {
            switch (filter) {
            case 0: return type == 45;
            case 1: return type == 46 || type == 48;
            case 2: return type == 43;
            case 3: return type == 44;
            default: return type == 47;
            }
        };
        int counts[5] = {};
        for (const auto& l : all_lineups)
            for (int f = 0; f < 5; ++f)
                if (matches(f, l.type)) ++counts[f];
        const int tab_count = counts[4] > 0 ? 5 : 4;
        g.lineup_filter = std::clamp(g.lineup_filter, 0, tab_count - 1);
        {
            ImFont* title = Theme::TitleFont();
            const float bar_y = list_min.y + 6.f, bar_h = 28.f, icon_h = 16.f;
            float bx = list_min.x + 8.f;
            for (int f = 0; f < tab_count; ++f)
            {
                char count[12];
                std::snprintf(count, sizeof(count), "%d", counts[f]);
                const float count_w = text->CalcTextSizeA(11.f, FLT_MAX, 0.f, count).x;
                float icon_w = MenuIcons::WeaponWidthByDef(kFilterDef[f], icon_h);
                const bool text_label = icon_w <= 0.f;
                if (text_label) icon_w = title->CalcTextSizeA(12.f, FLT_MAX, 0.f, kFilterName[f]).x;
                const float w = 12.f + icon_w + 7.f + count_w + 12.f;
                const ImVec2 tmin(bx, bar_y), tmax(bx + w, bar_y + bar_h);
                const bool selected = g.lineup_filter == f;
                const bool hovered = content_interactive && MouseIn(tmin, tmax);
                g.lineup_filter_hover[f] += ((hovered ? 1.f : 0.f) - g.lineup_filter_hover[f]) * Step(dt, 14.f);
                if (hovered)
                {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !selected)
                    {
                        g.lineup_filter = f;
                        g.lineup_scroll = 0;
                    }
                }
                const float hv = Smooth(g.lineup_filter_hover[f]);
                if (selected)
                {
                    bg->AddRectFilled(tmin, tmax, Theme::AccentA(static_cast<int>(42.f * content_alpha)), 4.f);
                    bg->AddRect(tmin, tmax, Theme::AccentA(static_cast<int>(150.f * content_alpha)), 4.f, 0, 1.f);
                }
                else
                {
                    bg->AddRectFilled(tmin, tmax, IM_COL32(20, 20, 23, a), 4.f);
                    if (hv > 0.01f)
                        bg->AddRectFilled(tmin, tmax, IM_COL32(40, 40, 46, static_cast<int>(120.f * hv * content_alpha)), 4.f);
                }
                const int tone = selected ? 236 : static_cast<int>(130 + 70 * hv);
                const ImU32 tint = IM_COL32(tone, tone, std::min(255, tone + 6), a);
                const float cx = tmin.x + 12.f;
                if (text_label)
                    bg->AddText(title, 12.f, ImVec2(cx, bar_y + (bar_h - 12.f) * 0.5f - 1.f), tint, kFilterName[f]);
                else
                    MenuIcons::DrawWeaponByDef(bg, kFilterDef[f], ImVec2(cx, bar_y + (bar_h - icon_h) * 0.5f), icon_h, tint);
                bg->AddText(text, 11.f, ImVec2(cx + icon_w + 7.f, bar_y + (bar_h - 11.f) * 0.5f - 1.f),
                            selected ? Theme::AccentA(a) : IM_COL32(110, 110, 120, a), count);
                bx += w + 6.f;
            }
            bg->AddRectFilled(ImVec2(list_min.x + 6.f, bar_y + bar_h + 5.f), ImVec2(list_max.x - 6.f, bar_y + bar_h + 6.f),
                              IM_COL32(24, 24, 27, a));
        }
        const float rows_top = list_min.y + 46.f;

        std::vector<GrenadeLineups::View> lineups;
        for (const auto& l : all_lineups)
            if (matches(g.lineup_filter, l.type)) lineups.push_back(l);
        if (lineups.empty())
        {
            char hint[160];
            if (all_lineups.empty())
                std::snprintf(hint, sizeof(hint), "No lineups on %s yet. Stand on the spot, aim, hold grenade and press F5.", map.c_str());
            else
                std::snprintf(hint, sizeof(hint), "No %s lineups on %s yet.", kFilterName[g.lineup_filter], map.c_str());
            const ImVec2 hts = text->CalcTextSizeA(12.f, FLT_MAX, 0.f, hint);
            bg->AddText(text, 12.f, ImVec2(list_min.x + (list_max.x - list_min.x - hts.x) * 0.5f, list_min.y + 100.f),
                        IM_COL32(120, 120, 128, a), hint);
            return;
        }

        if (g.lineup_scroll_map != map)
        {
            g.lineup_scroll = 0;
            g.lineup_scroll_map = map;
            g.lineup_edit_id = 0;
        }
        const int total = static_cast<int>(lineups.size());
        const int max_scroll = std::max(0, total - kMaxLineupRows);
        const ImGuiIO& io = ImGui::GetIO();
        if (content_interactive && MouseIn(list_min, list_max) && io.MouseWheel != 0.f)
            g.lineup_scroll -= static_cast<int>(io.MouseWheel * 3.f);
        g.lineup_scroll = std::clamp(g.lineup_scroll, 0, max_scroll);

        const int shown = std::min(total - g.lineup_scroll, kMaxLineupRows);
        uint32_t remove_id = 0;
        uint32_t toggle_id = 0;
        bool    toggle_to = false;

        for (int i = 0; i < shown; ++i)
        {
            const GrenadeLineups::View& l = lineups[g.lineup_scroll + i];
            const float y = rows_top + i * 28.f;
            const float row_alpha = content_alpha * (l.enabled ? 1.f : 0.45f);
            const int ra = static_cast<int>(255.0f * row_alpha);
            if (i > 0)
                bg->AddRectFilled(ImVec2(list_min.x + 6.f, y - 2.f), ImVec2(list_max.x - 10.f, y - 1.f), IM_COL32(22, 22, 24, a));

            const ImVec2 sw_min(list_min.x + 10.f, y + 2.f);
            const ImVec2 sw_max(sw_min.x + 25.f, sw_min.y + 15.f);
            const bool sw_hovered = content_interactive && MouseIn(ImVec2(sw_min.x - 3.f, sw_min.y - 4.f), ImVec2(sw_max.x + 3.f, sw_max.y + 4.f));
            if (sw_hovered)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    toggle_id = l.id;
                    toggle_to = !l.enabled;
                }
            }
            float& fade = g.lineup_toggle_fade[i];
            fade += ((l.enabled ? 1.0f : 0.0f) - fade) * Step(dt, 14.f);
            const float on = Smooth(fade);
            const int tr = (int)(32 + (Theme::AccentR + 6 - 32) * on);
            const int tg = (int)(32 + (Theme::AccentG + 6 - 32) * on);
            const int tb = (int)(34 + (Theme::AccentB - 34) * on);
            bg->AddRectFilled(sw_min, sw_max, IM_COL32(tr < 255 ? tr : 255, tg < 255 ? tg : 255, tb, a), 7.5f);
            const int knob = (int)(86 + (10 - 86) * on);
            bg->AddCircleFilled(ImVec2(sw_min.x + 7.5f + 10.f * on, sw_min.y + 7.5f),
                                sw_hovered ? 5.f : 4.6f, IM_COL32(knob, knob, knob, a), 24);

            const ImVec2 name_pos(list_min.x + 48.f, y + 2.f);
            const ImVec2 name_hit_min(name_pos.x - 2.f, y);
            const ImVec2 name_hit_max(list_min.x + 220.f, y + 22.f);
            const ImVec2 edit_min(list_max.x - 94.f, y), edit_max(list_max.x - 46.f, y + 22.f);
            const bool name_hovered = content_interactive && g.lineup_edit_id == 0 &&
                (MouseIn(name_hit_min, name_hit_max) || MouseIn(edit_min, edit_max));
            bg->AddRectFilled(edit_min, edit_max, IM_COL32(26, 25, 32, a), 3.f);
            bg->AddText(text, 11.f, ImVec2(edit_min.x + 12.f, y + 4.f), Theme::AccentA(a), "Edit");
            g.lineup_name_hover[i] += ((name_hovered ? 1.f : 0.f) - g.lineup_name_hover[i]) * Step(dt, 14.f);
            if (name_hovered)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    g.lineup_edit_id = l.id;
                    g.lineup_draft = l;
                    g.lineup_edit_error.clear();
                    std::snprintf(g.lineup_note_buf, sizeof(g.lineup_note_buf), "%s", l.note.c_str());
                    std::snprintf(g.lineup_edit_buf, sizeof(g.lineup_edit_buf), "%s", l.name.c_str());
                    g.lineup_edit_focused = false;
                }
            }
            {
                const int nameR = (int)(205 + (255 - 205) * g.lineup_name_hover[i]);
                bg->PushClipRect(name_hit_min, name_hit_max, true);
                bg->AddText(text, 12.f, name_pos, IM_COL32(nameR, nameR, nameR, ra), l.name.c_str());
                bg->PopClipRect();
            }

            const char* tname = GrenadeLineups::TypeName(l.type);
            const ImVec2 tts = text->CalcTextSizeA(11.f, FLT_MAX, 0.f, tname);
            const ImU32 type_col = LineupTypeColor(l.type, row_alpha);
            const ImVec2 pill_min(list_min.x + 228.f, y + 3.f);
            const ImVec2 pill_max(pill_min.x + tts.x + 14.f, y + 19.f);
            bg->AddRectFilled(pill_min, pill_max, IM_COL32(24, 24, 26, a), 3.f);
            bg->AddRect(pill_min, pill_max, type_col, 3.f, 0, 1.f);
            bg->AddText(text, 11.f, ImVec2(pill_min.x + 7.f, pill_min.y + 2.f), type_col, tname);

            const std::string tn = GrenadeLineups::ThrowName(l);
            bg->PushClipRect(ImVec2(list_min.x + 320.f, y - 2.f), ImVec2(list_max.x - 104.f, y + 22.f), true);
            bg->AddText(text, 12.f, ImVec2(list_min.x + 320.f, y + 3.f), IM_COL32(130, 130, 138, ra), tn.c_str());
            bg->PopClipRect();

            const ImVec2 x_min(list_max.x - 38.f, y + 2.f);
            const ImVec2 x_max(x_min.x + 22.f, y + 20.f);
            const bool x_hovered = content_interactive && MouseIn(x_min, x_max);
            if (x_hovered)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    remove_id = l.id;
            }
            g.lineup_trash_hover[i] += ((x_hovered ? 1.f : 0.f) - g.lineup_trash_hover[i]) * Step(dt, 14.f);
            const int xr = (int)(120 + (236 - 120) * g.lineup_trash_hover[i]);
            const int xg = (int)(120 + (80 - 120) * g.lineup_trash_hover[i]);
            const int xb = (int)(128 + (80 - 128) * g.lineup_trash_hover[i]);
            const ImVec2 xp(x_min.x + 7.f, x_min.y + 2.f);
            const ImU32 xc = IM_COL32(xr, xg, xb, a);
            bg->AddLine(ImVec2(xp.x, xp.y), ImVec2(xp.x + 8.f, xp.y + 8.f), xc, 1.5f);
            bg->AddLine(ImVec2(xp.x + 8.f, xp.y), ImVec2(xp.x, xp.y + 8.f), xc, 1.5f);
        }

        if (max_scroll > 0)
        {
            const float track_h = (float)kMaxLineupRows * 28.f;
            const float thumb_h = std::max(24.f, track_h * kMaxLineupRows / total);
            const float thumb_y = rows_top + (track_h - thumb_h) * g.lineup_scroll / max_scroll;
            const float x = list_max.x - 6.f;
            bg->AddRectFilled(ImVec2(x, rows_top), ImVec2(x + 3.f, rows_top + track_h), IM_COL32(22, 22, 24, a), 1.5f);
            bg->AddRectFilled(ImVec2(x, thumb_y), ImVec2(x + 3.f, thumb_y + thumb_h), Theme::AccentA(static_cast<int>(180.f * content_alpha)), 1.5f);
        }

        char footer[160];
        std::snprintf(footer, sizeof(footer), "%d lineups  -  click Edit to modify  -  F5 to save a new one", total);
        bg->AddText(text, 11.f, ImVec2(list_min.x + 6.f, list_max.y + 5.f),
                    IM_COL32(120, 120, 128, a), footer);

        if (toggle_id)
            grenadeLineups.SetEnabled(toggle_id, toggle_to);
        if (remove_id)
        {
            if (g.lineup_edit_id == remove_id)
                g.lineup_edit_id = 0;
            grenadeLineups.Remove(remove_id);
        }
    }
}

void Menu::LoadFonts()
{
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig title_config;
    title_config.FontDataOwnedByAtlas = false;
    Theme::Bold = io.Fonts->AddFontFromMemoryTTF(bold, static_cast<int>(sizeof(bold)), 14.0f, &title_config);

    ImFontConfig medium_config;
    medium_config.FontDataOwnedByAtlas = false;
    Theme::Medium = io.Fonts->AddFontFromMemoryTTF(medium, static_cast<int>(sizeof(medium)), 14.0f, &medium_config);

    ImFontConfig icon_config;
    icon_config.FontDataOwnedByAtlas = false;
    icon_config.PixelSnapH = true;
    static const ImWchar icon_ranges[] = { 0xF000, 0xF9FF, 0 };
    Theme::Icons = io.Fonts->AddFontFromMemoryTTF(iconFontData, static_cast<int>(sizeof(iconFontData)), 16.0f, &icon_config, icon_ranges);

    ImFontConfig tabs_config;
    tabs_config.FontDataOwnedByAtlas = false;
    tabs_config.PixelSnapH = true;
    static const ImWchar tabs_ranges[] = { 0x0041, 0x0048, 0 };
    Theme::Tabs = io.Fonts->AddFontFromMemoryTTF(const_cast<unsigned char*>(font_embedded::tab_icons_data), static_cast<int>(font_embedded::tab_icons_size), 24.0f, &tabs_config, tabs_ranges);

    io.FontDefault = Theme::Medium;
    io.IniFilename = nullptr;
}

void Menu::Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    if (!ModelPreview::Init(device, context))
        LOG_WARN("ModelPreview init failed: {}", ModelPreview::Error() ? ModelPreview::Error() : "unknown");
    C4Icon::Init(device, context);
    MenuIcons::Init(device);
}

void Menu::Shutdown()
{
    MenuIcons::Shutdown();
    C4Icon::Shutdown();
    ModelPreview::Shutdown();
}

void Menu::OnClosed()
{
    AutoSaveTick(true);
    g.cfg_modal = 0;
    g.lineup_edit_id = 0;
    ClosePopups(-1);
    ClosePicker();
    g.box_type_open = false;
    g.skeleton_type_open = false;
    g.preview_dragging = false;
    g_dragging = false;
}

void Menu::ShowSettings()
{
    g.active_tab = kTabSaveCfg;
    g.cfg_refresh = true;
    ClosePopups(-1);
    ClosePicker();
}

void Menu::ShowTrajectory()
{
    g.active_tab = kTabGrenade;
    g.utility_subtab = 1;
    ClosePopups(-1);
    ClosePicker();
}

bool Menu::WantsRemoteKeyboard()
{
    return g.lineup_edit_id != 0 || g.cfg_modal != 0 ||
           (ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
}

void Menu::Render()
{
    auto& v = config.Visuals;
    AutoSaveTick(false);
    Theme::SetAccent(v.MenuAccent);

    ImGuiIO& io = ImGui::GetIO();
    const float dt = io.DeltaTime;
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    const ImVec2 display = io.DisplaySize;
    {
        const float want = (g.displayed_tab == kTabAim && g.aim_subtab == 0) ? kMenuHTall : kMenuHBase;
        g_menuH += (want - g_menuH) * Step(dt, 12.0f);
        if (std::fabs(want - g_menuH) < 0.5f) g_menuH = want;
    }
    const float max_x = display.x - kMenuW;
    const float max_y = display.y - g_menuH;
    if (!g_pos_init)
    {
        g_pos = ImVec2(std::round((display.x - kMenuW) * 0.5f), std::max(0.0f, std::round((display.y - kMenuHTall) * 0.5f)));
        g.max_distance_value = v.MaxDistance;
        g.box_rounding_value = v.BoxRounding;
        g.lineup_range_value = config.Misc.Lineups.Range;
        g.box_thickness_value = v.BoxThickness;
        g.skeleton_thickness_value = v.SkeletonThickness;
        g_pos_init = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        g_dragging = false;
    if (g_dragging)
        g_pos = ImVec2(std::round(io.MousePos.x - g_drag_delta.x), std::round(io.MousePos.y - g_drag_delta.y));
    if (max_x > 0.0f && g_pos.x > max_x) g_pos.x = max_x;
    if (max_y > 0.0f && g_pos.y > max_y) g_pos.y = max_y;
    if (g_pos.x < 0.0f) g_pos.x = 0.0f;
    if (g_pos.y < 0.0f) g_pos.y = 0.0f;

    ImFont* title_font = Theme::TitleFont();
    ImFont* icon_font = Theme::IconFont();
    ImFont* medium_font = Theme::TextFont();
    sigma::set_context(title_font, icon_font, medium_font, dt);

    bg->AddRectFilled(P(0.0f, 0.0f), P(kMenuW, g_menuH), IM_COL32(45, 45, 45, 120), 5.0f);
    bg->AddRectFilled(P(1.0f, 1.0f), P(kMenuW - 1.0f, g_menuH - 1.0f), IM_COL32(10, 10, 10, 120), 4.0f);
    bg->AddRectFilled(P(4.0f, 4.0f), P(kMenuW - 4.0f, g_menuH - 4.0f), IM_COL32(6, 6, 6, 255), 2.0f);
    bg->AddRectFilled(P(117.0f, 28.0f), P(118.0f, 36.0f), IM_COL32(16, 16, 16, 255));

    const char* sidebar_icons[kTabCount] = { "C", "A", "", "", "H", "D" };
    const char* main_tab_labels[kTabCount] = { "ESP", "Legitbot", "Grenade helper", "Misc", "CFG", "Menu config" };
    auto svg_icon = [](int tab) -> int {
        if (tab == kTabGrenade) return static_cast<int>(MenuIcons::Icon::Grenade);
        if (tab == kTabMisc)    return static_cast<int>(MenuIcons::Icon::Globe);
        return -1;
    };

    if (!g.anim_initialized)
    {
        g.sidebar_icon_fade[0] = 1.0f;
        g.sidebar_bar_fade[0] = 1.0f;
        g.anim_initialized = true;
    }

    const float topbar_step = Step(dt, 9.0f);
    if (g.active_tab != g.displayed_tab)
    {
        g.topbar_visibility += (0.0f - g.topbar_visibility) * topbar_step;
        if (g.topbar_visibility <= 0.45f)
        {
            g.displayed_tab = g.active_tab;
            if (g.displayed_tab == kTabSaveCfg) g.cfg_refresh = true;
            g.topbar_visibility = 0.0f;
            ClosePopups(-1);
            ClosePicker();
            for (int p = 0; p < kPopupCount; ++p)
                g.popup_fade[p] = 0.0f;
            g.picker.fade = 0.0f;
        }
    }
    else
    {
        g.topbar_visibility += (1.0f - g.topbar_visibility) * topbar_step;
    }

    const float content_alpha = Smooth(g.topbar_visibility);
    const bool content_interactive = g.active_tab == g.displayed_tab && g.topbar_visibility > 0.82f && g.lineup_edit_id == 0;
    const float top_tab_text_x = 90.0f;
    const float second_bar_x = top_tab_text_x + title_font->CalcTextSizeA(14.0f, 1000.0f, 0.0f, main_tab_labels[g.displayed_tab]).x + 12.0f;
    bg->AddRectFilled(P(second_bar_x, 28.0f), P(second_bar_x + 1.0f, 36.0f), IM_COL32(16, 16, 16, static_cast<int>(255.0f * content_alpha)));

    ImFont* sidebar_font = Theme::TabsFont();
    for (int i = 0; i < kTabCount; ++i)
    {
        const bool bottom = IsBottomTab(i);
        const float y = SidebarTabY(i);
        sigma::tab(main_tab_labels[i], sidebar_icons[i], i, g.active_tab, P(12.0f, y - 15.0f), P(35.0f, y + (bottom ? 2.0f : 0.0f)),
                   P(18.0f, y + 2.0f), P(58.0f, y - 4.0f), g.sidebar_icon_fade[i], g.sidebar_bar_fade[i],
                   g.sidebar_hover_fade[i], sidebar_font, g.lineup_edit_id == 0);
        if (const int svg = svg_icon(i); svg >= 0) {
            const int tint = sigma::lerp_channel(86, 245, Smooth(g.sidebar_icon_fade[i]));
            MenuIcons::Draw(bg, static_cast<MenuIcons::Icon>(svg), P(35.f, y + 8.f),
                i == kTabGrenade ? 20.f : 18.f, IM_COL32(tint, tint, tint, 255));
        }
    }

    if (content_alpha > 0.005f)
    {
        const int tab_alpha = static_cast<int>(255.0f * content_alpha);
        if (const int svg = svg_icon(g.displayed_tab); svg >= 0)
            MenuIcons::Draw(bg, static_cast<MenuIcons::Icon>(svg), P(78.f, 30.f), 16.f, Theme::AccentA(tab_alpha));
        else
            bg->AddText(sidebar_font, 16.0f, P(70.0f, 22.0f), Theme::AccentA(tab_alpha), sidebar_icons[g.displayed_tab]);
        bg->AddText(title_font, 14.0f, P(top_tab_text_x, 23.0f), IM_COL32(235, 235, 235, tab_alpha), main_tab_labels[g.displayed_tab]);

        auto subtabs = [&](const char* const* labels, const char* const* icons, int count, int& active, float* active_fade, float* hover_fade, const int* svgs = nullptr) {
            float x = P(second_bar_x + 12, 0).x;
            for (int i = 0; i < count; ++i) {
                const bool svg = svgs && svgs[i] >= 0;
                constexpr float svg_width = 14.f;
                const float tab_x = svg ? x + svg_width : x;
                sigma::subtab(labels[i], i, active, svg ? "" : icons[i], labels[i], icon_font, title_font,
                    ImVec2(tab_x, P(0, 22).y), 14.f, 13.f, content_alpha, active_fade[i], hover_fade[i], dt, content_interactive && !g.picker.open);
                if (svg) {
                    const float on = sigma::smooth(active_fade[i]);
                    const float hover = sigma::smooth(hover_fade[i]) * (1.f - on);
                    const int base = sigma::lerp_channel(86, 58, hover);
                    MenuIcons::Draw(bg, static_cast<MenuIcons::Icon>(svgs[i]), ImVec2(x + svg_width * .5f, P(0, 29).y), 15.f,
                        IM_COL32(sigma::lerp_channel(base, Theme::AccentR, on), sigma::lerp_channel(base, Theme::AccentG, on),
                                 sigma::lerp_channel(base, Theme::AccentB, on), static_cast<int>(255.f * sigma::smooth(content_alpha))));
                }
                x = tab_x + sigma::subtab_width(svg ? "" : icons[i], labels[i], icon_font, title_font, 14.f, 13.f) + 10;
            }
        };
        if (g.displayed_tab == kTabAim) {
            const char* labels[]{ "Aimbot", "Trigger", "RCS" }; const char* icons[]{ ICON_PLAYER, ICON_EYE, ICON_SLIDERS };
            subtabs(labels, icons, 3, g.aim_subtab, g.aim_tab_active, g.aim_tab_hover);
        }
        else if (g.displayed_tab == kTabGrenade) {
            const char* labels[]{ "Lineups", "Trajectory" }; const char* icons[]{ ICON_SLIDERS, ICON_EYE };
            subtabs(labels, icons, 2, g.utility_subtab, g.utility_tab_active, g.utility_tab_hover);
        }
        else if (g.displayed_tab == kTabMisc) {
            const char* labels[]{ "General", "Radar" }; const char* icons[]{ ICON_SLIDERS, "" };
            const int svgs[]{ -1, static_cast<int>(MenuIcons::Icon::Globe) };
            subtabs(labels, icons, 2, g.misc_subtab, g.misc_tab_active, g.misc_tab_hover, svgs);
        }
    }

    {
        const bool ok = ProcInfo::DmaInitialized;
        const auto frame = sdk.Latest();
        char text[160];
        char mode[48] = "";
        if (frame && frame->gameMode != GameMode::Unknown)
            std::snprintf(mode, sizeof(mode), "  |  %s%s", GameModeName(frame->gameMode),
                          frame->teammatesAreEnemies ? " (FFA)" : "");
        std::snprintf(text, sizeof(text), "DMA %s  |  %s  |  players %d%s  |  %.0f fps", ok ? "connected" : "disconnected",
                      Globals::FuserMode ? "fuser" : "overlay", frame ? static_cast<int>(frame->players.size()) : 0, mode, io.Framerate);
        const ImVec2 ts = medium_font->CalcTextSizeA(12.0f, 1000.0f, 0.0f, text);
        bg->AddText(medium_font, 12.0f, P(kMenuW - 20.0f - ts.x, 24.0f), ok ? IM_COL32(150, 150, 158, 255) : IM_COL32(230, 80, 80, 255), text);
    }

    sigma::child(P(66.0f, 56.0f), ImVec2(840.0f, g_menuH - 70.0f), 3.0f, IM_COL32(9, 9, 9, 255), IM_COL32(17, 17, 17, 255), IM_COL32(5, 5, 5, 255));

    if (content_alpha > 0.005f)
    {
        switch (g.displayed_tab)
        {
        case kTabEsp:
            DrawVisuals(content_alpha, content_interactive && !g.picker_hovered, dt);
            break;
        case kTabAim:
            DrawAim(content_alpha, content_interactive, dt, g.aim_subtab);
            break;
        case kTabGrenade:
            if (g.utility_subtab == 0) DrawLineups(content_alpha, content_interactive, dt);
            else DrawTrajectory(content_alpha, content_interactive, dt);
            break;
        case kTabMisc:
            if (g.misc_subtab == 0) DrawPlayersCard(content_alpha, content_interactive, dt);
            else {
                DrawRadarCard(content_alpha, content_interactive, dt);
                DrawWebRadarCard(content_alpha, content_interactive, dt);
            }
            break;
        case kTabSaveCfg:
            DrawConfigProfiles(content_alpha, content_interactive && !g.picker.open);
            break;
        case kTabMenuConfig:
            DrawSettings(content_alpha, content_interactive, dt);
            break;
        }
    }

    bool over_sidebar_tab = false;
    for (int i = 0; i < kTabCount; ++i)
    {
        const float y = SidebarTabY(i) - 15.0f;
        if (MouseIn(P(12.0f, y), P(60.0f, y + 30.0f)))
            over_sidebar_tab = true;
    }
    const bool over_menu = MouseIn(P(4.0f, 4.0f), P(kMenuW - 4.0f, g_menuH - 4.0f));
    const bool over_content = MouseIn(P(66.0f, 56.0f), P(906.0f, g_menuH - 14.0f));
    const bool drag_background = over_menu && !over_content && !over_sidebar_tab && !AnyPopupActive() && g.lineup_edit_id == 0;
    if (!g_dragging && drag_background && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        g_dragging = true;
        g_drag_delta = ImVec2(io.MousePos.x - g_pos.x, io.MousePos.y - g_pos.y);
    }

    UpdateAndDrawPicker(dt);
    DrawLineupEditor();
}
