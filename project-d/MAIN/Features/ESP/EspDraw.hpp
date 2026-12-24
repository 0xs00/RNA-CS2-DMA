#pragma once
#include <Menu/Theme.hpp>
#include "WeaponNames.hpp"
#include <Menu/MenuIcons.hpp>

namespace EspDraw
{
    struct BoneConnection { int bone1; int bone2; };

    inline constexpr BoneConnection kConnections[] =
    {
        { (int)BoneID::Pelvis,        (int)BoneID::Spine1 },
        { (int)BoneID::Spine1,        (int)BoneID::Spine2 },
        { (int)BoneID::Spine2,        (int)BoneID::Neck },
        { (int)BoneID::Neck,          (int)BoneID::Head },

        { (int)BoneID::Neck,          (int)BoneID::LeftShoulder },
        { (int)BoneID::LeftShoulder,  (int)BoneID::LeftElbow },
        { (int)BoneID::LeftElbow,     (int)BoneID::LeftHand },

        { (int)BoneID::Neck,          (int)BoneID::RightShoulder },
        { (int)BoneID::RightShoulder, (int)BoneID::RightElbow },
        { (int)BoneID::RightElbow,    (int)BoneID::RightHand },

        { (int)BoneID::Pelvis,        (int)BoneID::LeftHip },
        { (int)BoneID::LeftHip,       (int)BoneID::LeftKnee },
        { (int)BoneID::LeftKnee,      (int)BoneID::LeftFootHeel },
        { (int)BoneID::LeftFootHeel,  (int)BoneID::LeftFootToesT },

        { (int)BoneID::Pelvis,        (int)BoneID::RightHip },
        { (int)BoneID::RightHip,      (int)BoneID::RightKnee },
        { (int)BoneID::RightKnee,     (int)BoneID::RightFootHeel },
        { (int)BoneID::RightFootHeel, (int)BoneID::RightFootToesT },
    };

    inline constexpr int kConnectionRegionBit[] = {
        3,
        2,
        1,
        0,
        4, 4, 4,
        4, 4, 4,
        3,
        5, 5, 6,
        3,
        5, 5, 6,
    };
    static_assert(sizeof(kConnectionRegionBit) / sizeof(int) ==
                  sizeof(kConnections) / sizeof(BoneConnection),
                  "kConnectionRegionBit size must match kConnections");

    inline constexpr int kExtentBones[] =
    {
        (int)BoneID::Pelvis, (int)BoneID::Neck, (int)BoneID::Head,
        (int)BoneID::LeftShoulder, (int)BoneID::LeftElbow, (int)BoneID::LeftHand,
        (int)BoneID::RightShoulder, (int)BoneID::RightElbow, (int)BoneID::RightHand,
        (int)BoneID::LeftKnee, (int)BoneID::LeftFootHeel, (int)BoneID::RightKnee, (int)BoneID::RightFootHeel,
    };

    struct BoneScreen { bool valid = false; ImVec2 pos{}; };

    inline int ToeLeft(int team) { return team == 2 ? (int)BoneID::LeftFootToesT : (int)BoneID::LeftFootToesCT; }
    inline int ToeRight(int team) { return team == 2 ? (int)BoneID::RightFootToesT : (int)BoneID::RightFootToesCT; }

    inline ImU32 ShadowFor(ImU32 color)
    {
        return IM_COL32(0, 0, 0, static_cast<int>(((color >> IM_COL32_A_SHIFT) & 0xFF) * 0.82f));
    }

    inline void Box(ImDrawList* dl, const ImVec2& min, const ImVec2& max, ImU32 color, float thickness, int type, bool outline, bool filled, float rounding)
    {
        const ImU32 shadow = ShadowFor(color);
        if (filled)
            dl->AddRectFilled(min, max, Theme::WithAlpha(color, 0.16f), rounding);

        if (type == 1)
        {
            const float w = max.x - min.x;
            const float h = max.y - min.y;
            const float lx = w * 0.28f;
            const float ly = h * 0.18f;
            const ImVec2 corners[4][3] = {
                { ImVec2(min.x, min.y + ly), ImVec2(min.x, min.y), ImVec2(min.x + lx, min.y) },
                { ImVec2(max.x - lx, min.y), ImVec2(max.x, min.y), ImVec2(max.x, min.y + ly) },
                { ImVec2(max.x, max.y - ly), ImVec2(max.x, max.y), ImVec2(max.x - lx, max.y) },
                { ImVec2(min.x + lx, max.y), ImVec2(min.x, max.y), ImVec2(min.x, max.y - ly) },
            };
            if (outline)
                for (const auto& c : corners)
                    dl->AddPolyline(c, 3, shadow, ImDrawFlags_None, thickness + 2.0f);
            for (const auto& c : corners)
                dl->AddPolyline(c, 3, color, ImDrawFlags_None, thickness);
            return;
        }

        if (outline)
            dl->AddRect(min, max, shadow, rounding, 0, thickness + 2.0f);
        dl->AddRect(min, max, color, rounding, 0, thickness);
    }

    inline void Box3D(ImDrawList* dl, const ImVec2 (&p)[8], ImU32 color, float thickness, bool outline, bool filled)
    {
        static const int edges[12][2] = { {0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7} };
        if (filled)
        {
            dl->AddQuadFilled(p[4], p[5], p[6], p[7], Theme::WithAlpha(color, 0.12f));
            dl->AddQuadFilled(p[0], p[1], p[2], p[3], Theme::WithAlpha(color, 0.12f));
        }
        if (outline)
            for (const auto& e : edges)
                dl->AddLine(p[e[0]], p[e[1]], ShadowFor(color), thickness + 2.0f);
        for (const auto& e : edges)
            dl->AddLine(p[e[0]], p[e[1]], color, thickness);
    }

    inline void Bones(ImDrawList* dl, const ImVec2* a, const ImVec2* b, int count, ImU32 color, float thickness, int style)
    {
        thickness = thickness < 0.5f ? 0.5f : thickness;
        const ImU32 shadow = ShadowFor(color);
        ImVec2 points[32][2];
        if (count > 32)
        {
            if (style != 1)
                for (int i = 0; i < count; ++i) dl->AddLine(a[i], b[i], shadow, thickness + 1.0f);
            for (int i = 0; i < count; ++i) dl->AddLine(a[i], b[i], color, thickness);
        }
        else
        {
            for (int i = 0; i < count; ++i)
            {
                points[i][0] = ImVec2(a[i].x + 0.5f, a[i].y + 0.5f);
                points[i][1] = ImVec2(b[i].x + 0.5f, b[i].y + 0.5f);
            }
            if (style != 1)
                for (int i = 0; i < count; ++i)
                    dl->AddPolyline(points[i], 2, shadow, thickness + 1.0f);
            for (int i = 0; i < count; ++i)
                dl->AddPolyline(points[i], 2, color, thickness);
        }
        if (style == 2)
        {
            const float r = thickness * 0.6f + 0.9f;
            for (int i = 0; i < count; ++i)
            {
                dl->AddCircleFilled(b[i], r + 1.0f, shadow, 8);
                dl->AddCircleFilled(b[i], r, color, 8);
            }
        }
    }

    inline void Skeleton(ImDrawList* dl, int team, const BoneScreen* screen,
                         ImU32 color, ImU32 hiddenColor, uint8_t visibleRegions,
                         const bool* visibleBones = nullptr)
    {
        const auto& v = config.Visuals;
        auto resolve = [&](int id)
        {
            if (id == (int)BoneID::LeftFootToesT) return ToeLeft(team);
            if (id == (int)BoneID::RightFootToesT) return ToeRight(team);
            return id;
        };

        constexpr float kNeckShrink = 0.72f;
        const BoneScreen& neck = screen[(int)BoneID::Neck];
        const BoneScreen& head = screen[(int)BoneID::Head];
        const bool headShortValid = neck.valid && head.valid;
        const ImVec2 headShort = headShortValid
            ? ImVec2(neck.pos.x + kNeckShrink * (head.pos.x - neck.pos.x), neck.pos.y + kNeckShrink * (head.pos.y - neck.pos.y))
            : ImVec2();

        const bool limbValid =
            screen[(int)BoneID::LeftShoulder].valid ||
            screen[(int)BoneID::RightShoulder].valid ||
            screen[(int)BoneID::LeftHand].valid ||
            screen[(int)BoneID::RightHand].valid ||
            screen[(int)BoneID::LeftKnee].valid ||
            screen[(int)BoneID::RightKnee].valid ||
            screen[(int)BoneID::LeftFootHeel].valid ||
            screen[(int)BoneID::RightFootHeel].valid;
        if (!limbValid) return;

        constexpr int kConnCount = (int)(sizeof(kConnections) / sizeof(BoneConnection));
        ImVec2 fromVis[32], toVis[32];
        ImVec2 fromHid[32], toHid[32];
        int visCount = 0, hidCount = 0;
        for (int i = 0; i < kConnCount; ++i)
        {
            const auto& conn = kConnections[i];
            const BoneScreen& a = screen[resolve(conn.bone1)];
            const BoneScreen& b = screen[resolve(conn.bone2)];
            if (!a.valid || !b.valid) continue;

            const ImVec2 toPos = (conn.bone1 == (int)BoneID::Neck &&
                                  conn.bone2 == (int)BoneID::Head && headShortValid)
                                 ? headShort : b.pos;

            auto push = [&](bool vis, const ImVec2& p0, const ImVec2& p1)
            {
                if (vis) { if (visCount < 32) { fromVis[visCount] = p0; toVis[visCount] = p1; ++visCount; } }
                else     { if (hidCount < 32) { fromHid[hidCount] = p0; toHid[hidCount] = p1; ++hidCount; } }
            };

            if (visibleBones)
            {
                const bool v1 = visibleBones[resolve(conn.bone1)];
                const bool v2 = visibleBones[resolve(conn.bone2)];
                if (v1 == v2)
                    push(v1, a.pos, toPos);
                else
                {
                    const ImVec2 mid((a.pos.x + toPos.x) * 0.5f, (a.pos.y + toPos.y) * 0.5f);
                    push(v1, a.pos, mid);
                    push(v2, mid, toPos);
                }
            }
            else
            {
                push((visibleRegions & (1 << kConnectionRegionBit[i])) != 0, a.pos, toPos);
            }
        }
        if (visCount) Bones(dl, fromVis, toVis, visCount, color, v.SkeletonThickness, v.SkeletonType);
        if (hidCount) Bones(dl, fromHid, toHid, hidCount, hiddenColor, v.SkeletonThickness, v.SkeletonType);
    }

    inline void Skeleton(ImDrawList* dl, int team, const BoneScreen* screen, ImU32 color)
    {
        Skeleton(dl, team, screen, color, color, 0xFF);
    }

    inline void HealthBarRect(ImDrawList* dl, const ImVec2& min, const ImVec2& max, int health, float alpha)
    {
        const float frac = std::clamp(health / 100.0f, 0.0f, 1.0f);
        const int r = frac < 0.5f ? 255 : static_cast<int>(255.0f * (1.0f - frac) * 2.0f);
        const int g = frac > 0.5f ? 230 : static_cast<int>(230.0f * frac * 2.0f);
        const ImU32 fill = IM_COL32(r, g, 60, static_cast<int>(255.0f * alpha));
        dl->AddRectFilled(min, max, IM_COL32(0, 0, 0, static_cast<int>(170.0f * alpha)));
        const ImVec2 imin(min.x + 1.0f, min.y + 1.0f), imax(max.x - 1.0f, max.y - 1.0f);
        dl->AddRectFilled(ImVec2(imin.x, imax.y - (imax.y - imin.y) * frac), imax, fill);
    }

    struct EspLayout
    {
        static constexpr int kElCount = 3;
        bool  valid = false;
        ImVec2 box_min{}, box_max{};
        bool  shown[kElCount] = {};
        ImVec2 min[kElCount] = {};
        ImVec2 max[kElCount] = {};
    };

    struct PlayerDraw
    {
        const Structs::EspGroup* group = nullptr;
        int team = 0;
        int health = 100;
        int weaponDef = 0;
        const char* name = nullptr;
        ImVec2 headTop{};
        ImVec2 feet{};
        float headPixelsPerUnit = 0.f;
        const BoneScreen* bones = nullptr;
        const ImVec2* box3d = nullptr;
        ImU32 boxColor = 0;
        ImU32 skeletonColor = 0;
        ImU32 skeletonHiddenColor = 0;
        uint8_t visibleRegions = 0xFF;
        const bool* visibleBones = nullptr;
        float alpha = 1.0f;
        EspLayout* layoutOut = nullptr;
    };

    inline void Player(ImDrawList* dl, const PlayerDraw& p)
    {
        const auto& v = config.Visuals;
        const float h = p.feet.y - p.headTop.y;
        if (h < 5.f)
            return;

        const Structs::EspGroup& group = *p.group;
        const bool headBoneVisible = p.visibleBones
            ? p.visibleBones[(int)BoneID::Head]
            : (p.visibleRegions & (1 << 0)) != 0;
        const ImU32 headColor = headBoneVisible ? p.skeletonColor : p.skeletonHiddenColor;
        if (group.Head && p.bones)
        {
            const auto& head = p.bones[(int)BoneID::Head];
            if (head.valid && std::isfinite(head.pos.x) && std::isfinite(head.pos.y))
            {
                const float size = std::isfinite(group.HeadSize) ? std::clamp(group.HeadSize, 1.f, 20.f) : 6.f;
                const float radius = size * p.headPixelsPerUnit;
                if (std::isfinite(radius) && radius > 0.f)
                {
                    const float thickness = std::min(1.5f, radius * .25f);
                    dl->AddCircle(head.pos, radius, ShadowFor(headColor), 32, thickness * 2.f);
                    dl->AddCircle(head.pos, radius, headColor, 32, thickness);
                }
            }
        }
        if (!p.layoutOut && !group.Box && !group.Health && !group.Name && !group.Weapon)
        {
            if (group.Skeleton)
                Skeleton(dl, p.team, p.bones, p.skeletonColor, p.skeletonHiddenColor,
                         p.visibleRegions, p.visibleBones);
            return;
        }

        float minX = std::min(p.headTop.x, p.feet.x), maxX = std::max(p.headTop.x, p.feet.x);
        float minY = p.headTop.y, maxY = p.feet.y;
        auto extend = [&](int id)
        {
            const BoneScreen& bs = p.bones[id];
            if (!bs.valid)
                return;
            minX = std::min(minX, bs.pos.x); maxX = std::max(maxX, bs.pos.x);
            minY = std::min(minY, bs.pos.y); maxY = std::max(maxY, bs.pos.y);
        };
        for (int id : kExtentBones)
            extend(id);
        extend(ToeLeft(p.team));
        extend(ToeRight(p.team));

        const float padX = std::max(2.0f, h * 0.06f);
        const float padY = std::max(1.0f, h * 0.025f);
        minX -= padX; maxX += padX; maxY += padY;
        const float minW = h * 0.36f;
        if (maxX - minX < minW)
        {
            const float c = (minX + maxX) * 0.5f;
            minX = c - minW * 0.5f;
            maxX = c + minW * 0.5f;
        }
        const ImVec2 bmin(std::floor(minX) + 0.5f, std::floor(minY) + 0.5f);
        const ImVec2 bmax(std::floor(maxX) + 0.5f, std::floor(maxY) + 0.5f);

        if (p.layoutOut)
        {
            *p.layoutOut = EspLayout();
            p.layoutOut->valid = true;
            p.layoutOut->box_min = bmin;
            p.layoutOut->box_max = bmax;
        }
        if (group.Skeleton)
            Skeleton(dl, p.team, p.bones, p.skeletonColor, p.skeletonHiddenColor,
                     p.visibleRegions, p.visibleBones);

        if (group.Box)
        {
            if (v.BoxType == 2 && p.box3d)
                Box3D(dl, *reinterpret_cast<const ImVec2(*)[8]>(p.box3d), p.boxColor, v.BoxThickness, v.BoxOutline, v.BoxFilled);
            else
                Box(dl, bmin, bmax, p.boxColor, v.BoxThickness, v.BoxType == 1 ? 1 : 0, v.BoxOutline, v.BoxFilled, v.BoxRounding);
        }

        constexpr float kGap = 2.0f;
        constexpr float kBarW = 4.0f;
        float out[4] = {};
        float column[4] = {};
        const float cx = (bmin.x + bmax.x) * 0.5f;
        auto place = [&](int side, const ImVec2& size) -> ImVec2
        {
            side = (side < 0 || side > 3) ? 0 : side;
            ImVec2 at;
            switch (side)
            {
            case 0:  at = ImVec2(cx - size.x * 0.5f, bmin.y - kGap - out[side] - size.y); out[side] += size.y + 1.f; break;
            case 1:  at = ImVec2(cx - size.x * 0.5f, bmax.y + kGap + out[side]);          out[side] += size.y + 1.f; break;
            case 2:  at = ImVec2(bmin.x - kGap - 1.f - out[side] - size.x, bmin.y + column[side]); column[side] += size.y + 1.f; break;
            default: at = ImVec2(bmax.x + kGap + 1.f + out[side],          bmin.y + column[side]); column[side] += size.y + 1.f; break;
            }
            return ImVec2(std::floor(at.x), std::floor(at.y));
        };

        auto report = [&](int el, const ImVec2& mn, const ImVec2& mx)
        {
            if (!p.layoutOut) return;
            p.layoutOut->shown[el] = true;
            p.layoutOut->min[el] = mn;
            p.layoutOut->max[el] = mx;
        };

        if (group.Health)
        {
            const int side = group.HealthSide;
            const float gap = std::isfinite(group.HealthGap) ? std::clamp(group.HealthGap, 0.f, 20.f) : kGap;
            ImVec2 hmin, hmax;
            if (side == 2 || side == 3)
            {
                const float x = side == 2 ? bmin.x - gap - 1.f - out[side] - kBarW
                                          : bmax.x + gap + 1.f + out[side];
                hmin = ImVec2(std::floor(x), std::floor(bmin.y - 1.f));
                hmax = ImVec2(hmin.x + kBarW, std::floor(bmax.y + 2.f));
                out[side] += kBarW + gap;
            }
            else
            {
                out[side] += gap - kGap;
                hmin = place(side, ImVec2(bmax.x - bmin.x + 2.f, kBarW));
                hmax = ImVec2(hmin.x + (bmax.x - bmin.x + 2.f), hmin.y + kBarW);
            }
            HealthBarRect(dl, hmin, hmax, p.health, p.alpha);
            report(0, hmin, hmax);
        }

        ImFont* textFont = Theme::TextFont();
        auto drawText = [&](int el, int side, float size, ImU32 color, const char* str)
        {
            const ImVec2 ts = textFont->CalcTextSizeA(size, FLT_MAX, 0.f, str);
            const ImVec2 at = place(side, ts);
            Theme::TextOutlined(dl, textFont, size, at, color, str);
            report(el, at, ImVec2(at.x + ts.x, at.y + ts.y));
        };
        if (group.Name && p.name && p.name[0])
            drawText(1, group.NameSide, 12.f, Theme::ToU32(group.NameColor, p.alpha), p.name);
        if (group.Weapon && p.weaponDef)
        {
            constexpr float kIconH = 12.f;
            const float iconW = group.WeaponIcon ? MenuIcons::WeaponWidthByDef(p.weaponDef, kIconH) : 0.f;
            if (iconW > 0.f)
            {
                const ImVec2 at = place(group.WeaponSide, ImVec2(iconW, kIconH));
                MenuIcons::DrawWeaponByDef(dl, p.weaponDef, ImVec2(at.x + 1.f, at.y + 1.f), kIconH, IM_COL32(0, 0, 0, (int)(200.f * p.alpha)));
                MenuIcons::DrawWeaponByDef(dl, p.weaponDef, at, kIconH, IM_COL32(225, 225, 230, (int)(240.f * p.alpha)));
                report(2, at, ImVec2(at.x + iconW, at.y + kIconH));
            }
            else if (const char* wname = WeaponNames::Get(p.weaponDef))
                drawText(2, group.WeaponSide, 11.f, IM_COL32(220, 220, 225, (int)(235.f * p.alpha)), wname);
        }
    }
}
