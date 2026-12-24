#include <Pch.hpp>
#include <SDK.hpp>
#include "ESP.hpp"
#include "EspDraw.hpp"
#include <algorithm>

namespace
{
    constexpr float kUnitsToMeters = 0.0254f;
    constexpr float kMetersToUnits = 1.0f / kUnitsToMeters;
    constexpr uint64_t kHardStaleMs = 600;
    constexpr uint64_t kPersistHoldMs = 120;
    constexpr uint64_t kUncheckedHoldMs = 500;

    constexpr int kSkeletonOnlyBones[] =
    {
        (int)BoneID::Spine1, (int)BoneID::Spine2, (int)BoneID::LeftHip, (int)BoneID::RightHip,
    };

    inline float DistanceSq(const Vector3& a, const Vector3& b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return dx * dx + dy * dy + dz * dz;
    }

    inline float ClipW(const Matrix& m, const Vector3& p)
    {
        return m[3][0] * p.x + m[3][1] * p.y + m[3][2] * p.z + m[3][3];
    }

    struct PersistedPlayer
    {
        PlayerData data;
        uint64_t lastSeenMs = 0;
        uint64_t checkedMs = 0;
        bool checkedVisible = false;
        uint8_t checkedRegions = 0;
        bool checkedBones[kBoneSlots] = {};
    };

    void RememberChecked(PersistedPlayer& e, const PlayerData& p, uint64_t now)
    {
        if (!p.visibilityChecked) return;
        e.checkedMs = now;
        e.checkedVisible = p.visible;
        e.checkedRegions = p.visibleRegions;
        std::memcpy(e.checkedBones, p.visibleBones, sizeof(e.checkedBones));
    }

    struct EffectiveVisibility { bool visible; uint8_t regions; const bool* bones; };

    EffectiveVisibility Visibility(const PersistedPlayer& e, uint64_t now)
    {
        const PlayerData& p = e.data;
        if (!p.visibilityChecked && e.checkedMs && now - e.checkedMs <= kUncheckedHoldMs)
            return { e.checkedVisible, e.checkedRegions, e.checkedBones };
        return { p.visible, p.visibleRegions, p.visibleBones };
    }

    struct Persistence
    {
        std::vector<PersistedPlayer> entries;
        Vector3 localOrigin{};
        int localTeam = 0;
        bool hasLocal = false;
        uint64_t lastLocalMs = 0;
    };

    struct Candidate { const PersistedPlayer* e; float distSq; };
}

static void RenderEspFrame(ImDrawList* drawList, const std::shared_ptr<const SdkFrame>& frame, Persistence& persist)
{
    const auto& v = config.Visuals;
    if (!v.Enabled)
        return;

    const uint64_t now = GetTickCount64();

    if (frame && frame->hasLocal && now - frame->capturedMs <= kHardStaleMs)
    {
        persist.localOrigin = frame->localOrigin;
        persist.localTeam = frame->localTeam;
        persist.hasLocal = true;
        persist.lastLocalMs = now;
        if (!frame->deadPlayerIndices.empty())
        {
            persist.entries.erase(
                std::remove_if(persist.entries.begin(), persist.entries.end(),
                    [&](const PersistedPlayer& e) {
                        return std::find(frame->deadPlayerIndices.begin(),
                                         frame->deadPlayerIndices.end(),
                                         e.data.index) != frame->deadPlayerIndices.end();
                    }),
                persist.entries.end());
        }
        for (const PlayerData& p : frame->players)
        {
            if (!p.hasBones)
                continue;
            auto it = std::find_if(persist.entries.begin(), persist.entries.end(),
                [&](const PersistedPlayer& e) { return e.data.index == p.index; });
            if (it == persist.entries.end())
            {
                PersistedPlayer e{ p, now };
                RememberChecked(e, p, now);
                persist.entries.push_back(std::move(e));
            }
            else
            {
                it->data = p;
                it->lastSeenMs = now;
                RememberChecked(*it, p, now);
            }
        }
    }

    persist.entries.erase(
        std::remove_if(persist.entries.begin(), persist.entries.end(),
            [&](const PersistedPlayer& e) { return now - e.lastSeenMs > kPersistHoldMs; }),
        persist.entries.end());
    if (now - persist.lastLocalMs > kHardStaleMs)
    {
        persist.entries.clear();
        return;
    }
    if (!persist.hasLocal)
        return;

    const std::shared_ptr<const Matrix> liveMatrix = sdk.LatestViewMatrix();
    static const Matrix kIdentity{};
    const Matrix& vm = liveMatrix ? *liveMatrix
                                  : (frame ? frame->viewMatrix : kIdentity);

    ImVec2 half(ScreenCenter.x, ScreenCenter.y);
    if (ImGui::GetCurrentContext())
    {
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        if (size.x > 1.f && size.y > 1.f) half = ImVec2(size.x * .5f, size.y * .5f);
    }
    auto project = [&](const Vector3& world, ImVec2& out)
    {
        Vector2 s;
        if (!sdk.WorldToScreen(world, s, vm))
            return false;
        out = ImVec2(s.x, s.y);
        return true;
    };

    const bool distanceLimit = v.MaxDistance < 499.5f;
    const float maxUnits = v.MaxDistance * kMetersToUnits;
    const float maxUnitsSq = maxUnits * maxUnits;

    std::vector<Candidate> queue;
    queue.reserve(persist.entries.size());
    for (const PersistedPlayer& e : persist.entries)
    {
        const PlayerData& p = e.data;
        const Structs::EspGroup& group = config.Visuals.GroupFor(p.team);
        if (!group.Enabled || (!group.Box && !group.Skeleton && !group.Head && !group.Health && !group.Name && !group.Weapon))
            continue;
        if (!p.enemy && v.TeamCheck)
            continue;
        if (p.dormant && !v.ShowDormant)
            continue;
        if (p.enemy && v.VisibleOnly && !Visibility(e, now).visible)
            continue;

        const float dsq = DistanceSq(p.origin, persist.localOrigin);
        if (distanceLimit && dsq > maxUnitsSq)
            continue;

        const Vector3& headBone = p.bones[(int)BoneID::Head];
        if (ClipW(vm, headBone) < 0.001f && ClipW(vm, p.origin) < 0.001f)
            continue;

        queue.push_back({ &e, dsq });
    }

    std::sort(queue.begin(), queue.end(), [](const Candidate& a, const Candidate& b)
    {
        return a.distSq > b.distSq;
    });

    const uint64_t frameAge = frame ? (now - frame->capturedMs) : kHardStaleMs + 1;
    if (frameAge > kHardStaleMs)
        return;

    static constexpr EspDraw::BoneScreen emptyBones[kBoneSlots]{};
    const std::shared_ptr<const FastBones> fast = sdk.LatestBones();

    for (const Candidate& c : queue)
    {
        const PersistedPlayer& entry = *c.e;
        PlayerData p = entry.data;
        SDK::ApplyFastBones(fast.get(), p, now);
        const Structs::EspGroup& group = config.Visuals.GroupFor(p.team);

        if (p.bones[(int)BoneID::Head].Zero())
            continue;
        Vector3 head = p.bones[(int)BoneID::Head];
        head.z += 8.2f;

        EspDraw::PlayerDraw d;
        if (!project(p.origin, d.feet) || !project(head, d.headTop))
            continue;
        if (d.feet.y - d.headTop.y < 5.f)
            continue;

        if (group.Head)
        {
            const auto& center = p.bones[(int)BoneID::Head];
            const float depth = vm[3][0] * center.x + vm[3][1] * center.y + vm[3][2] * center.z + vm[3][3];
            const float focal = std::sqrt(vm[1][0] * vm[1][0] + vm[1][1] * vm[1][1] + vm[1][2] * vm[1][2]);
            if (std::isfinite(depth) && depth > .001f)
                d.headPixelsPerUnit = focal * half.y / depth;
        }

        EspDraw::BoneScreen bones[kBoneSlots]{};
        auto projectBone = [&](int id)
        {
            const Vector3& w = p.bones[id];
            bones[id].valid = !w.Zero() && project(w, bones[id].pos);
        };
        const bool is3dBox = v.BoxType == 2 && group.Box;
        const bool needBones = group.Skeleton || (group.Box && !is3dBox);
        if (needBones)
        {
            for (int id : EspDraw::kExtentBones)
                projectBone(id);
            projectBone(EspDraw::ToeLeft(p.team));
            projectBone(EspDraw::ToeRight(p.team));
            if (group.Skeleton)
                for (int id : kSkeletonOnlyBones)
                    projectBone(id);
        }
        if (group.Head)
            projectBone((int)BoneID::Head);

        ImVec2 corners[8];
        bool box3dValid = false;
        if (is3dBox)
        {
            const float r = 16.0f;
            const Vector3& o = p.origin;
            const Vector3 world[8] = {
                { o.x - r, o.y - r, o.z }, { o.x + r, o.y - r, o.z }, { o.x + r, o.y + r, o.z }, { o.x - r, o.y + r, o.z },
                { o.x - r, o.y - r, head.z }, { o.x + r, o.y - r, head.z }, { o.x + r, o.y + r, head.z }, { o.x - r, o.y + r, head.z }
            };
            box3dValid = true;
            for (int i = 0; i < 8 && box3dValid; ++i)
                box3dValid = project(world[i], corners[i]);
        }

        const float alpha = p.dormant ? 0.45f : 1.0f;

        const EffectiveVisibility vis = Visibility(entry, now);

        d.group = &group;
        d.team = p.team;
        d.health = p.health;
        d.weaponDef = p.weaponDef;
        d.name = p.name.empty() ? nullptr : p.name.c_str();
        d.bones = (needBones || group.Head) ? bones : emptyBones;
        d.box3d = is3dBox && box3dValid ? corners : nullptr;
        d.boxColor = Theme::ToU32(group.BoxColor, alpha);
        d.skeletonColor = Theme::ToU32(group.SkeletonColor, alpha);
        d.skeletonHiddenColor = Theme::ToU32(group.SkeletonHiddenColor, alpha);
        if (!group.SkeletonVisCheck || !p.enemy)
        {
            d.visibleRegions = 0xFF;
            d.visibleBones = nullptr;
        }
        else if (!vis.visible)
        {
            d.visibleRegions = 0;
            d.visibleBones = nullptr;
        }
        else
        {
            d.visibleRegions = vis.regions;
            d.visibleBones = vis.bones;
        }
        d.alpha = alpha;

        EspDraw::Player(drawList, d);
    }
}

void ESP::Render(ImDrawList* drawList)
{
    if (!config.Visuals.Enabled) return;
    static thread_local Persistence persist;
    RenderEspFrame(drawList, sdk.Latest(), persist);
}
