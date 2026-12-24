#include <Pch.hpp>
#include <SDK.hpp>
#include <VisibilityCheck.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "Aimbot.hpp"
#include "AimHumanizer.hpp"
#include "Kmbox/Serial.hpp"

#define TLOG(...) do {} while (0)

static const char* kRegionNames[7] = { "head", "neck", "chest", "stomach", "arms", "legs", "feet" };

void Aimbot::Init()
{
    std::string modelPath = "renderer_global_h80.bin";
    if (!std::filesystem::exists(modelPath))
    {
        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        auto dir = std::filesystem::path(exePath).parent_path();
        modelPath = (dir / "renderer_global_h80.bin").string();
    }

    if (m_Curves.Init(modelPath))
        LOG_INFO("ABCurves renderer initialized");
    else
        LOG_WARN("ABCurves renderer failed to load (aimbot will use linear smoothing)");
}

bool Aimbot::IsKeyActive()
{
    auto& aimCfg = config.Aim;
    if (aimCfg.AimbotKey == 0)
        return false;

    bool down = false;

    if (ProcInfo::KmboxInitialized && Kmbox.KeyBoard.ListenerRuned)
    {
        if (aimCfg.AimbotKey == VK_LBUTTON)
            down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x01) != 0;
        else if (aimCfg.AimbotKey == VK_RBUTTON)
            down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x02) != 0;
        else if (aimCfg.AimbotKey == VK_MBUTTON)
            down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x04) != 0;
        else if (aimCfg.AimbotKey == VK_XBUTTON1)
            down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x08) != 0;
        else if (aimCfg.AimbotKey == VK_XBUTTON2)
            down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x10) != 0;
        else
            down = Kmbox.KeyBoard.GetKeyState(static_cast<WORD>(aimCfg.AimbotKey));
    }

    if (ProcInfo::MainKeyboard)
        down = down || Input::RemoteDown(aimCfg.AimbotKey);

    if (aimCfg.AimbotKeyMode == 1)
    {
        static bool toggled = false;
        static bool prevDown = false;
        if (down && !prevDown)
            toggled = !toggled;
        prevDown = down;
        return toggled;
    }

    return down;
}

namespace {
struct BoneRegion { int bit; const int* bones; int count; };
static bool IsSniper(int def) { return def == 9 || def == 40 || def == 38 || def == 11; }

static const int kRegionHead[]    = { (int)BoneID::Head };
static const int kRegionNeck[]    = { (int)BoneID::Neck };
static const int kRegionChest[]   = { (int)BoneID::Chest, (int)BoneID::Spine2,
                                      (int)BoneID::LeftClavicle, (int)BoneID::RightClavicle };
static const int kRegionStomach[] = { (int)BoneID::Spine1, (int)BoneID::Spine0, (int)BoneID::Pelvis };
static const int kRegionArms[]    = { (int)BoneID::LeftShoulder,  (int)BoneID::LeftElbow,  (int)BoneID::LeftHand,
                                      (int)BoneID::RightShoulder, (int)BoneID::RightElbow, (int)BoneID::RightHand };
static const int kRegionLegs[]    = { (int)BoneID::LeftHip,  (int)BoneID::LeftKnee,
                                      (int)BoneID::RightHip, (int)BoneID::RightKnee };
static const int kRegionFeet[]    = { (int)BoneID::LeftFootHeel,  (int)BoneID::RightFootHeel,
                                      (int)BoneID::LeftFootToesT, (int)BoneID::RightFootToesT };

static const BoneRegion kRegions[7] = {
    { 1 << 0, kRegionHead,    (int)std::size(kRegionHead) },
    { 1 << 1, kRegionNeck,    (int)std::size(kRegionNeck) },
    { 1 << 2, kRegionChest,   (int)std::size(kRegionChest) },
    { 1 << 3, kRegionStomach, (int)std::size(kRegionStomach) },
    { 1 << 4, kRegionArms,    (int)std::size(kRegionArms) },
    { 1 << 5, kRegionLegs,    (int)std::size(kRegionLegs) },
    { 1 << 6, kRegionFeet,    (int)std::size(kRegionFeet) },
};
}

Aimbot::Target Aimbot::FindTarget(const std::shared_ptr<const SdkFrame>& frame, const Matrix& viewMatrix)
{
    const auto& legit = config.Aim.For(frame->localWeaponDef);
    Target best;
    best.distance = legit.AimbotFov;

    int mask = legit.AimbotBoneMask;
    if (mask == 0) mask = 1;

    const bool byDistance = legit.AimbotPriority == 1;
    float bestWorld = std::numeric_limits<float>::max();

    const auto fast = sdk.LatestBones();
    const uint64_t now = GetTickCount64();
    const auto recheck = frame->recheck;
    const bool smokeCheck = legit.AimSmokeCheck && recheck && recheck->smoke;
    for (const auto& slow : frame->players)
    {
        PlayerData player = slow;
        SDK::ApplyFastBones(fast.get(), player, now);
        if (player.health <= 0 || player.dormant)
            continue;
        if (!legit.AimFriendly && !player.enemy)
            continue;
        if (legit.AimVisible && !player.visible)
            continue;
        if (!player.hasBones)
            continue;

        Target own;
        own.distance = legit.AimbotFov;

        for (const auto& region : kRegions)
        {
            if ((mask & region.bit) == 0) continue;

            for (int i = 0; i < region.count; ++i)
            {
                const Vector3& bonePos = player.bones[region.bones[i]];
                if (bonePos.Zero()) continue;
                if (smokeCheck && SmokeVisibility::Blocked(recheck->eye, VisibilityCheck::Vec{ bonePos.x, bonePos.y, bonePos.z }, recheck->smoke->grids))
                    continue;

                Vector2 screenPos;
                if (!sdk.WorldToScreen(bonePos, screenPos, viewMatrix)) continue;

                float dx = screenPos.x - ScreenCenter.x;
                float dy = screenPos.y - ScreenCenter.y;
                float dist = std::sqrt(dx * dx + dy * dy);

                if (dist < own.distance)
                {
                    own.index = player.index;
                    own.screenPos = screenPos;
                    own.distance = dist;
                }
            }
        }
        if (own.index < 0)
            continue;

        if (byDistance)
        {
            const float wx = player.origin.x - frame->localOrigin.x, wy = player.origin.y - frame->localOrigin.y,
                        wz = player.origin.z - frame->localOrigin.z;
            const float world = wx * wx + wy * wy + wz * wz;
            if (world < bestWorld || (world == bestWorld && own.distance < best.distance))
            {
                bestWorld = world;
                best = own;
            }
        }
        else if (own.distance < best.distance)
            best = own;
    }

    return best;
}

static bool PixelsToCounts(const Matrix& m, float dx, float dy, float& countsX, float& countsY)
{
    float halfW = ScreenCenter.x, halfH = ScreenCenter.y;
    if (ImGui::GetCurrentContext())
    {
        const ImVec2 ds = ImGui::GetIO().DisplaySize;
        if (ds.x > 1.f && ds.y > 1.f) { halfW = ds.x * 0.5f; halfH = ds.y * 0.5f; }
    }
    const auto rowLen = [&](int r) { return std::sqrt(m[r][0] * m[r][0] + m[r][1] * m[r][1] + m[r][2] * m[r][2]); };
    const float depth = rowLen(3);
    if (!(depth > 1e-6f) || halfW < 1.f || halfH < 1.f) return false;
    const float projX = rowLen(0) / depth, projY = rowLen(1) / depth;
    if (!(projX > 1e-3f) || !(projY > 1e-3f)) return false;
    constexpr float kRadToDeg = 57.2957795f, kDegPerCount = 0.022f;
    const float sens = Globals::GameSensitivity.load();
    if (!(sens > 0.f)) return false;
    const float yawDeg = std::atan((dx / halfW) / projX) * kRadToDeg;
    const float pitchDeg = std::atan((dy / halfH) / projY) * kRadToDeg;
    countsX = yawDeg / (sens * kDegPerCount);
    countsY = pitchDeg / (sens * kDegPerCount);
    return std::isfinite(countsX) && std::isfinite(countsY);
}

void Aimbot::Update()
{
    if (!KmboxOutput::IsConnected())
    {
        Globals::AimActive = false;
        return;
    }

    auto frame = sdk.Latest();
    if (!frame || !frame->hasLocal)
    {
        Globals::AimActive = false;
        return;
    }

    const auto& aimCfg = config.Aim.For(frame->localWeaponDef);
    if (!aimCfg.Aimbot)
    {
        Globals::AimActive = false;
        if (m_WasActive && m_Curves.IsEventActive())
            m_Curves.EndEvent();
        m_WasActive = false;
        m_LastTargetIndex = -1;
        return;
    }

    auto viewMatPtr = sdk.LatestViewMatrix();
    const Matrix& viewMatrix = viewMatPtr ? *viewMatPtr : frame->viewMatrix;

    bool active = aimCfg.Aimbot && IsKeyActive();
    Globals::AimActive = active;

    bool aimed = false;
    if (active)
    {
        const bool checkFailed =
            (aimCfg.AimAirCheck && !(frame->localFlags & 1u)) ||
            (aimCfg.AimFlashCheck && frame->localFlashed) ||
            (aimCfg.AimScopeCheck && IsSniper(frame->localWeaponDef) && !frame->localScoped);
        Target target = checkFailed ? Target{} : FindTarget(frame, viewMatrix);
        const uint64_t nowMs = GetTickCount64();
        const uint64_t switchDelay = static_cast<uint64_t>(std::clamp(aimCfg.AimbotSwitchDelayMs, 0, Structs::kAimSwitchDelayMaxMs));
        if (target.index >= 0 && m_LastTargetIndex >= 0 && target.index != m_LastTargetIndex &&
            nowMs - m_LastTargetMs < switchDelay)
            target.index = -1;
        if (target.index >= 0)
        {
            m_LastTargetIndex = target.index;
            m_LastTargetMs = nowMs;
        }
        if (target.index < 0)
        {
            if (m_WasActive && m_Curves.IsEventActive())
                m_Curves.EndEvent();
            m_WasActive = false;
        }
        else
        {
            aimed = true;
        float dx = target.screenPos.x - ScreenCenter.x;
        float dy = target.screenPos.y - ScreenCenter.y;

        float countsX = dx, countsY = dy;
        PixelsToCounts(viewMatrix, dx, dy, countsX, countsY);
        const float distPx = std::sqrt(dx * dx + dy * dy);
        const uint64_t lockNow = GetTickCount64();
        if (!m_WasActive || target.index != m_LockTarget)
        {
            m_Lock = AimHumanizer::NewLock(distPx, lockNow, m_Rng);
            m_LockTarget = target.index;
        }
        if (distPx <= std::max(3.f, aimCfg.Deadzone ? aimCfg.DeadzonePx : 0.f))
            m_Lock.reached = true;
        const float elapsedS = static_cast<float>(lockNow - m_Lock.startMs) / 1000.f;
        const float deadline = m_Lock.reached ? 0.f : AimHumanizer::DeadlineFraction(aimCfg.MaxAimTime, elapsedS);
        const bool curve = aimCfg.SmoothType == 1;
        const bool snap = !curve && aimCfg.AimbotSmoothX < 0.5f && aimCfg.AimbotSmoothY < 0.5f;
        float fracX, fracY;
        if (curve)
            fracX = fracY = AimHumanizer::CurveFraction(distPx, aimCfg.AimbotFov, aimCfg.MinSpeed, aimCfg.MaxSpeed,
                                                        aimCfg.BezierX1, aimCfg.BezierY1, aimCfg.BezierX2, aimCfg.BezierY2);
        else
        {
            auto classic = [](float sm) { return sm < 0.5f ? 1.f : 1.f / std::max(sm, 1.f); };
            fracX = classic(aimCfg.AimbotSmoothX);
            fracY = classic(aimCfg.AimbotSmoothY);
        }
        fracX = std::clamp(std::max(fracX, deadline), 0.f, 1.f);
        fracY = std::clamp(std::max(fracY, deadline), 0.f, 1.f);
        float moveDx = countsX * fracX;
        float moveDy = countsY * fracY;
        if (!snap && aimCfg.AimPath == 1)
            AimHumanizer::Bend(moveDx, moveDy, distPx, aimCfg.PathCurve, m_Lock);

        if (aimCfg.Deadzone && distPx < aimCfg.DeadzonePx) moveDx = moveDy = 0.f;
        if (std::fabs(dx) < 1.0f) moveDx = 0.f;
        if (std::fabs(dy) < 1.0f) moveDy = 0.f;

        int sendDx = static_cast<int>(std::round(moveDx));
        int sendDy = static_cast<int>(std::round(moveDy));

        if (!snap && aimCfg.HumanEnabled && m_Curves.IsReady())
        {
            if (!m_WasActive)
            {
                m_EventSeed = m_Rng();
                m_Curves.BeginEvent(m_EventSeed);
            }
            int16_t humanDx = 0, humanDy = 0;
            if (m_Curves.Step(static_cast<double>(moveDx), static_cast<double>(moveDy), humanDx, humanDy))
            {
                sendDx = humanDx;
                sendDy = humanDy;
            }
        }

        if (sendDx != 0 || sendDy != 0)
            KmboxOutput::MouseMove(sendDx, sendDy);

        m_WasActive = true;
        }
    }
    else
    {
        if (m_WasActive && m_Curves.IsEventActive())
            m_Curves.EndEvent();
        m_WasActive = false;
        m_LastTargetIndex = -1;
    }
    (void)aimed;

}

void Aimbot::TriggerTick()
{
    const auto frame = sdk.Latest();
    if (!frame || !frame->hasLocal)
    {
        m_TriggerState = TriggerState::Off;
        Globals::TriggerActive = false;
        return;
    }
    const auto viewMatPtr = sdk.LatestViewMatrix();
    TriggerUpdate(frame, viewMatPtr ? *viewMatPtr : frame->viewMatrix);

    if (const uint64_t vmMs = sdk.LatestViewMatrixMs(); viewMatPtr && vmMs && vmMs != m_AngPrevMs)
    {
        const Matrix& m = *viewMatPtr;
        float d[3] = { m[3][0], m[3][1], m[3][2] };
        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (len > 1e-6f)
        {
            for (float& v : d) v /= len;
            if (m_AngPrevMs && vmMs > m_AngPrevMs && vmMs - m_AngPrevMs < 250)
            {
                const float dot = std::clamp(d[0] * m_AngPrevDir[0] + d[1] * m_AngPrevDir[1] + d[2] * m_AngPrevDir[2], -1.f, 1.f);
                m_AngVelDegS = std::acos(dot) * 57.2957795f * 1000.f / static_cast<float>(vmMs - m_AngPrevMs);
            }
            std::copy(d, d + 3, m_AngPrevDir);
            m_AngPrevMs = vmMs;
        }
    }
}

bool Aimbot::IsTriggerKeyActive()
{
    auto& aimCfg = config.Aim;
    if (aimCfg.TriggerKey == 0)
        return true;

    bool down = false;

    if (ProcInfo::KmboxInitialized && Kmbox.KeyBoard.ListenerRuned)
    {
        if      (aimCfg.TriggerKey == VK_LBUTTON)  down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x01) != 0;
        else if (aimCfg.TriggerKey == VK_RBUTTON)  down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x02) != 0;
        else if (aimCfg.TriggerKey == VK_MBUTTON)  down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x04) != 0;
        else if (aimCfg.TriggerKey == VK_XBUTTON1) down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x08) != 0;
        else if (aimCfg.TriggerKey == VK_XBUTTON2) down = (Kmbox.KeyBoard.hw_Mouse.buttons & 0x10) != 0;
        else                                       down = Kmbox.KeyBoard.GetKeyState(static_cast<WORD>(aimCfg.TriggerKey));
    }
    if (ProcInfo::MainKeyboard)
        down = down || Input::RemoteDown(aimCfg.TriggerKey);

    if (aimCfg.TriggerKeyMode == 1)
    {
        static bool toggled = false;
        static bool prevDown = false;
        if (down && !prevDown) toggled = !toggled;
        prevDown = down;
        return toggled;
    }
    return down;
}

static const float kRegionWorldRadius[7] = {
    5.0f,
    3.0f,
    7.0f,
    7.0f,
    3.0f,
    5.0f,
    3.5f,
};
static constexpr float kUpperArmRadius = 3.0f;
static constexpr float kForearmRadius = 2.6f;
static const float kRegionHitRadius[7] = { 4.5f, 5.0f, 7.0f, 7.0f, 3.0f, 5.0f, 3.5f };


struct WeaponHitModel { float headRadius; float coneScale; float extraSpread; float headOffsetZ; };
static WeaponHitModel HitModelFor(int weaponDef)
{
    switch (weaponDef)
    {
    case 7: return { 4.5f, 1.0f, 0.0f, 0.5f };
    case 1: return { 5.0f, 1.0f, 0.0f, 1.0f };
    default: return { 4.5f, 1.0f, 0.0f, 0.5f };
    }
}
static WeaponHitModel g_HitModel = HitModelFor(0);
static float ConeAt(float inaccuracy, float depth)
{
    return (inaccuracy + g_HitModel.extraSpread) * g_HitModel.coneScale * depth;
}
static constexpr float kMoveBlurSec = 0.020f;
static constexpr float kAutoCertain   = 0.95f;
static constexpr float kAutoGood      = 0.90f;
static constexpr float kAutoStep      = 0.005f;
static constexpr float kAutoTrendMs   = 10.f;
static constexpr float kAutoMaxWaitMs = 30.f;
template <class Candidate>
static float CandidateCone(const Candidate& c, float inaccuracy)
{
    return std::hypot(ConeAt(inaccuracy, c.depth), c.lateral * kMoveBlurSec);
}

static float HitChance(float miss, float h, float cone);
static float RelativeChance(float miss, float h, float cone)
{
    const float centered = HitChance(0.f, h, cone);
    return centered > 1e-4f ? std::min(HitChance(miss, h, cone) / centered, 1.f) : 0.f;
}

static float HitChance(float miss, float h, float cone)
{
    if (!(cone > 1e-3f)) return miss <= h ? 1.f : 0.f;
    constexpr int kSteps = 48;
    constexpr float kPi = 3.14159265f;
    float sum = 0.f;
    for (int k = 0; k < kSteps; ++k)
    {
        const float rho = cone * (k + 0.5f) / kSteps;
        float frac;
        if (miss < 1e-3f) frac = rho <= h ? 1.f : 0.f;
        else
        {
            const float c = (h * h - miss * miss - rho * rho) / (2.f * miss * rho);
            frac = c >= 1.f ? 1.f : c <= -1.f ? 0.f : 1.f - std::acos(c) / kPi;
        }
        sum += frac;
    }
    return sum / kSteps;
}

bool Aimbot::SpottedCrosshairHit(const std::shared_ptr<const SdkFrame>& frame, const Matrix& viewMatrix, int mask)
{
    const auto fast = sdk.LatestBones();
    const uint64_t now = GetTickCount64();
    const Vector2 cross{ ScreenCenter.x, ScreenCenter.y };
    for (const auto& slow : frame->players)
    {
        PlayerData p = slow;
        SDK::ApplyFastBones(fast.get(), p, now);
        if (p.health <= 0 || p.dormant || !p.enemy || !p.hasBones || !p.spotted) continue;

        const Vector3& headW = p.bones[(int)BoneID::Head];
        const Vector3& pelvisW = p.bones[(int)BoneID::Pelvis];
        if (headW.Zero() || pelvisW.Zero()) continue;
        Vector2 headSp, pelvisSp;
        if (!sdk.WorldToScreen(headW, headSp, viewMatrix) || !sdk.WorldToScreen(pelvisW, pelvisSp, viewMatrix)) continue;
        const float worldLen = std::sqrt((headW.x - pelvisW.x) * (headW.x - pelvisW.x) +
                                         (headW.y - pelvisW.y) * (headW.y - pelvisW.y) +
                                         (headW.z - pelvisW.z) * (headW.z - pelvisW.z));
        const float screenLen = std::hypot(headSp.x - pelvisSp.x, headSp.y - pelvisSp.y);
        if (worldLen < 1.f || screenLen < 1.f) continue;
        const float pixelsPerUnit = screenLen / worldLen;

        for (int r = 0; r < 7; ++r)
        {
            const auto& region = kRegions[r];
            if ((mask & region.bit) == 0) continue;
            const float screenRadius = kRegionWorldRadius[r] * pixelsPerUnit;
            for (int i = 0; i < region.count; ++i)
            {
                const Vector3& b = p.bones[region.bones[i]];
                if (b.Zero()) continue;
                Vector2 sp;
                if (!sdk.WorldToScreen(b, sp, viewMatrix)) continue;
                if (std::hypot(sp.x - cross.x, sp.y - cross.y) <= screenRadius)
                    return true;
            }
        }
    }
    return false;
}

bool Aimbot::CrosshairOnEnemy(const std::shared_ptr<const SdkFrame>& frame, const Matrix& viewMatrix)
{
    int mask = config.Aim.For(frame->localWeaponDef).TriggerBoneMask;
    if (mask == 0) mask = 1;

    m_TriggerSawUnchecked = false;
    m_TriggerHitCount = 0;
    g_HitModel = HitModelFor(frame->localWeaponDef);
    const auto fast = sdk.LatestBones();
    const uint64_t now = GetTickCount64();

    const auto recheck = frame->recheck;
    VisibilityCheck::Vec dir{ viewMatrix[3][0], viewMatrix[3][1], viewMatrix[3][2] };
    const float dirLen = TrajectoryPhysics::Length(dir);
    const bool stale = now - frame->capturedMs > 150;
    if (!recheck && !stale && frame->visMapMissing && config.Aim.TriggerNoMapFallback)
        return SpottedCrosshairHit(frame, viewMatrix, mask);

    if (!recheck || stale || !std::isfinite(dirLen) || dirLen < 1e-6f)
    {
        for (const auto& p : frame->players)
            if (p.enemy && p.health > 0 && !p.dormant) { m_TriggerSawUnchecked = true; break; }
        return false;
    }
    dir = dir * (1.f / dirLen);
    m_TriggerDir[0] = dir.x; m_TriggerDir[1] = dir.y; m_TriggerDir[2] = dir.z;

    for (const auto& slow : frame->players)
    {
        PlayerData p = slow;
        SDK::ApplyFastBones(fast.get(), p, now);
        if (p.health <= 0 || p.dormant || !p.enemy || !p.hasBones) continue;

        if (!p.visibilityChecked)
        {
            m_TriggerSawUnchecked = true;
            continue;
        }
        if (!p.visible || p.visibleRegions == 0) continue;

        for (int r = 0; r < 7; ++r)
        {
            const auto& region = kRegions[r];
            if ((mask & region.bit) == 0) continue;
            if ((p.visibleRegions & region.bit) == 0) continue;

            const bool isHead = r == 0;
            const float radius = isHead ? std::max(kRegionWorldRadius[r], g_HitModel.headRadius) : kRegionWorldRadius[r];
            const float zShift = isHead ? g_HitModel.headOffsetZ : 0.f;
            auto test = [&](const Vector3& b, float sphere, float hitRadius)
            {
                if (b.Zero()) return;
                float miss = 0.f, depth = 0.f;
                if (recheck->BulletPathHits(dir, VisibilityCheck::Vec{ b.x, b.y, b.z + zShift }, sphere, &miss, &depth) &&
                    m_TriggerHitCount < static_cast<int>(m_TriggerHits.size()))
                {
                    const VisibilityCheck::Vec onPath = recheck->eye + dir * depth;
                    const float dz = onPath.z - b.z;
                    const float rawMiss = std::sqrt((onPath.x - b.x) * (onPath.x - b.x) + (onPath.y - b.y) * (onPath.y - b.y) + dz * dz);
                    m_TriggerHits[m_TriggerHitCount++] = { miss, depth, hitRadius, r,
                                                           static_cast<int>(&slow - frame->players.data()), dz, rawMiss };
                }
            };
            if (r == 4)
            {
                const BoneID sides[2][3] = { { BoneID::LeftShoulder, BoneID::LeftElbow, BoneID::LeftHand },
                                             { BoneID::RightShoulder, BoneID::RightElbow, BoneID::RightHand } };
                for (const auto& side : sides)
                {
                    const Vector3& s = p.bones[(int)side[0]];
                    const Vector3& e = p.bones[(int)side[1]];
                    const Vector3& h = p.bones[(int)side[2]];
                    auto lerp = [](const Vector3& a, const Vector3& b, float t) {
                        return Vector3{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
                    };
                    if (!s.Zero() && !e.Zero())
                        for (float t : { 0.f, 1.f / 3.f, 2.f / 3.f }) test(lerp(s, e, t), kUpperArmRadius, kUpperArmRadius);
                    if (!e.Zero() && !h.Zero())
                        for (float t : { 0.f, 1.f / 3.f, 2.f / 3.f, 1.f }) test(lerp(e, h, t), kForearmRadius, kForearmRadius);
                }
                continue;
            }
            for (int i = 0; i < region.count; ++i)
                test(p.bones[region.bones[i]], radius, isHead ? g_HitModel.headRadius : kRegionHitRadius[r]);
        }
    }
    return m_TriggerHitCount > 0;
}

struct FireState
{
    bool  movementOk = false;
    float speed = 0.f;
    bool  onGround = false;
    bool  accuracyOk = false;
    float inaccuracy = 0.f;
    float penalty = -1.f, turning = -1.f, lastUpdate = -1.f;
};

static ScatterReads::ReadOnlyScatter& TriggerScatter()
{
    thread_local ScatterReads::ReadOnlyScatter read;
    return read;
}

static bool ReadServerHits(uint64_t pawn, int& hits)
{
    auto valid = [](uint64_t p) { return p >= 0x10000 && p <= 0x7FFFFFFFFFFF; };
    if (!valid(pawn)) return false;
    auto& read = TriggerScatter();
    uint64_t services = 0;
    if (!read.Read(pawn + off::m_pBulletServices, &services, sizeof(services)) || !valid(services)) return false;
    int32_t value = 0;
    if (!read.Read(services + off::m_totalHitsOnServer, &value, sizeof(value)) || value < 0) return false;
    hits = value;
    return true;
}

static FireState ReadFireState(uint64_t pawn, uint64_t weapon, bool wantMovement, bool wantAccuracy,
                               const uint64_t* enemyPawns = nullptr, int enemyCount = 0,
                               Vector3* enemyVel = nullptr, bool* enemyOk = nullptr)
{
    auto& read = TriggerScatter();
    FireState out;
    auto valid = [](uint64_t p) { return p >= 0x10000 && p <= 0x7FFFFFFFFFFF; };
    wantMovement = wantMovement && valid(pawn);
    wantAccuracy = wantAccuracy && valid(weapon);
    enemyCount = enemyPawns && enemyVel && enemyOk ? std::clamp(enemyCount, 0, 4) : 0;
    if (!wantMovement && !wantAccuracy && enemyCount == 0) return out;

    Vector3 velocity{};
    uint32_t flags = 0;
    float penalty = -1.f, turning = -1.f, lastUpdate = -1.f;
    ScatterReads::Request reqs[9];
    size_t n = 0;
    const size_t moveAt = n;
    if (wantMovement)
    {
        reqs[n++] = { pawn + off::m_vecAbsVelocity, &velocity, sizeof(velocity) };
        reqs[n++] = { pawn + off::m_fFlags, &flags, sizeof(flags) };
    }
    const size_t accAt = n;
    if (wantAccuracy)
    {
        reqs[n++] = { weapon + off::m_fAccuracyPenalty, &penalty, sizeof(penalty) };
        reqs[n++] = { weapon + off::m_flTurningInaccuracy, &turning, sizeof(turning) };
        reqs[n++] = { weapon + off::m_flLastAccuracyUpdateTime, &lastUpdate, sizeof(lastUpdate) };
    }
    int enemyReq[4] = { -1, -1, -1, -1 };
    for (int e = 0; e < enemyCount; ++e)
    {
        enemyOk[e] = false;
        enemyVel[e] = Vector3{};
        if (!valid(enemyPawns[e])) continue;
        enemyReq[e] = static_cast<int>(n);
        reqs[n++] = { enemyPawns[e] + off::m_vecAbsVelocity, &enemyVel[e], sizeof(Vector3) };
    }
    if (n == 0) return out;
    read.Batch(std::span<ScatterReads::Request>(reqs, n));
    for (int e = 0; e < enemyCount; ++e)
        enemyOk[e] = enemyReq[e] >= 0 && reqs[enemyReq[e]].success &&
                     std::isfinite(enemyVel[e].x) && std::isfinite(enemyVel[e].y) && std::isfinite(enemyVel[e].z);

    if (wantMovement && reqs[moveAt].success && reqs[moveAt + 1].success &&
        std::isfinite(velocity.x) && std::isfinite(velocity.y))
    {
        out.movementOk = true;
        out.speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y);
        out.onGround = (flags & 1u) != 0;
    }
    if (wantAccuracy && reqs[accAt].success && std::isfinite(penalty) && penalty >= 0.f && penalty <= 1.f)
    {
        float total = penalty;
        if (reqs[accAt + 1].success && std::isfinite(turning) && turning >= 0.f && turning <= 1.f)
            total += turning;
        out.accuracyOk = true;
        out.inaccuracy = total;
        out.penalty = penalty;
        out.turning = reqs[accAt + 1].success && std::isfinite(turning) ? turning : -1.f;
        out.lastUpdate = reqs[accAt + 2].success && std::isfinite(lastUpdate) ? lastUpdate : -1.f;
    }
    return out;
}

static uint64_t NowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Aimbot::TriggerUpdate(const std::shared_ptr<const SdkFrame>& frame,
                           const Matrix& viewMatrix)
{
    const auto& aimCfg = config.Aim.For(frame->localWeaponDef);
    if (!aimCfg.Trigger || !KmboxOutput::IsConnected())
    {
        m_TriggerState = TriggerState::Off;
        Globals::TriggerActive = false;
        return;
    }

    if (!IsTriggerKeyActive())
    {
        m_TriggerOnTarget = false;
        m_TriggerFired = false;
        m_TriggerState = TriggerState::KeyUp;
        Globals::TriggerActive = false;
        return;
    }
    Globals::TriggerActive = true;

    const bool onTarget = CrosshairOnEnemy(frame, viewMatrix);
    const uint64_t now = NowUs();

    if (!onTarget)
    {
        if (m_TriggerOnTarget)
            TLOG("LEAVE after {:.1f}ms fired={}", (now - m_TriggerOnTargetSinceUs) / 1000.0, m_TriggerFired ? 1 : 0);
        m_TriggerOnTarget = false;
        m_TriggerFired = false;
        m_TriggerState = m_TriggerSawUnchecked ? TriggerState::NotChecked : TriggerState::NoTarget;
        return;
    }
    m_TriggerState = TriggerState::Waiting;

    int logPending = 0;
    struct LogAtExit
    {
        Aimbot* self; int& kind; uint64_t now;
        ~LogAtExit() { Flush(); }
        void Flush()
        {
            if (kind == 0) return;
            const float inacc = self->m_DiagPenalty.load() + std::max(self->m_DiagTurning.load(), 0.f);
            if (kind == 1)
                TLOG("LAND delay={:.1f}ms chance={:.0f}% | {}", self->m_TriggerDelayUs / 1000.0,
                     self->m_DiagChance.load() * 100.f, self->HitsText(inacc));
            else
                TLOG("ON {:.1f}ms state={} chance={:.0f}% | {}", (now - self->m_TriggerOnTargetSinceUs) / 1000.0,
                     static_cast<int>(self->m_TriggerState.load()), self->m_DiagChance.load() * 100.f, self->HitsText(inacc));
            kind = 0;
        }
    } logAtExit{ this, logPending, now };

    if (m_TriggerHitCount > 0)
    {
        const float pen = m_DiagPenalty.load(), turn = m_DiagTurning.load();
        if (pen >= 0.f)
        {
            const float inacc = pen + std::max(turn, 0.f);
            float best = 0.f, dist = 0.f;
            for (int i = 0; i < m_TriggerHitCount; ++i)
            {
                const auto& c = m_TriggerHits[i];
                const float p = HitChance(c.miss, c.radius, ConeAt(inacc, c.depth));
                if (p >= best) { best = p; dist = c.depth; }
            }
            m_DiagChance = best;
            m_DiagDistance = dist;
        }
    }

    if (!m_TriggerOnTarget)
    {
        m_TriggerOnTarget = true;
        m_TriggerOnTargetSinceUs = now;
        const int lo = std::clamp(aimCfg.TriggerDelayMin, 0, Structs::kTriggerDelayMaxMs);
        const int hi = std::clamp(aimCfg.TriggerDelayMax, lo, Structs::kTriggerDelayMaxMs);
        m_TriggerDelayUs = std::uniform_int_distribution<uint64_t>(
            static_cast<uint64_t>(lo) * 1000, static_cast<uint64_t>(hi) * 1000)(m_TriggerRng);
        m_LogBlocked = false;
        m_LogOnTargetMs = GetTickCount64();
        m_AutoEligibleUs = 0;
        m_AutoReason = "instant";
        m_AutoRel = m_AutoAbs = -1.f;
        m_AutoWaitedMs = 0.f;
        logPending = 1;
    }
    else if (!m_TriggerFired && GetTickCount64() - m_LogOnTargetMs >= 50)
    {
        m_LogOnTargetMs = GetTickCount64();
        logPending = 2;
    }

    if (m_TriggerFired) return;

    const uint64_t cooldownUs = static_cast<uint64_t>(std::clamp(aimCfg.TriggerCooldownMs, 0, Structs::kTriggerCooldownMaxMs)) * 1000;
    if (cooldownUs > 0 && now - m_TriggerLastFireUs < cooldownUs) return;

    if (now - m_TriggerOnTargetSinceUs < m_TriggerDelayUs) return;

    const bool havePath = m_TriggerHitCount > 0;
    {
        FireState fs;
        if (frame->localMoveOk)
        {
            fs.movementOk = true;
            fs.speed = std::sqrt(frame->localVelocity.x * frame->localVelocity.x + frame->localVelocity.y * frame->localVelocity.y);
            fs.onGround = (frame->localFlags & 1u) != 0;
        }
        if (frame->localAccuracyOk)
        {
            fs.accuracyOk = true;
            fs.penalty = frame->localPenalty;
            fs.turning = frame->localTurning;
            fs.inaccuracy = frame->localPenalty + frame->localTurning;
        }
        for (int i = 0; i < m_TriggerHitCount; ++i)
        {
            auto& c = m_TriggerHits[i];
            c.lateral = 0.f;
            if (c.player < 0 || c.player >= static_cast<int>(frame->players.size())) continue;
            const Vector3& v = frame->players[c.player].velocity;
            const float along = v.x * m_TriggerDir[0] + v.y * m_TriggerDir[1] + v.z * m_TriggerDir[2];
            const float lx = v.x - m_TriggerDir[0] * along, ly = v.y - m_TriggerDir[1] * along, lz = v.z - m_TriggerDir[2] * along;
            c.lateral = std::min(std::sqrt(lx * lx + ly * ly + lz * lz), 400.f);
        }

        if (aimCfg.TriggerStillOnly)
        {
            const float maxSpeed = std::clamp(aimCfg.TriggerMaxSpeed, 0.f, 250.f);
            if (!fs.movementOk || !fs.onGround || fs.speed > maxSpeed)
            {
                if (m_TriggerState.load() != TriggerState::Moving)
                    TLOG("HOLD moving speed={:.1f} ground={} max={:.0f}", fs.movementOk ? fs.speed : -1.f,
                         fs.movementOk ? (fs.onGround ? 1 : 0) : -1, maxSpeed);
                m_TriggerState = TriggerState::Moving;
                return;
            }
        }

        const char* failed = nullptr;
        if (aimCfg.TriggerAirCheck && !(frame->localFlags & 1u)) failed = "air";
        else if (aimCfg.TriggerFlashCheck && frame->localFlashed) failed = "flash";
        else if (aimCfg.TriggerScopeCheck && IsSniper(frame->localWeaponDef) && !frame->localScoped) failed = "scope";
        if (failed)
        {
            if (m_TriggerState.load() != TriggerState::Blocked)
                TLOG("HOLD check={} flash={:.2f} scoped={}", failed, frame->localFlashShare, frame->localScoped ? 1 : 0);
            m_TriggerState = TriggerState::Blocked;
            return;
        }

        if (havePath && fs.accuracyOk)
        {
            float rel = 0.f, absC = 0.f;
            for (int i = 0; i < m_TriggerHitCount; ++i)
            {
                const auto& c = m_TriggerHits[i];
                const float cone = CandidateCone(c, fs.inaccuracy);
                rel = std::max(rel, RelativeChance(c.miss, c.radius, cone));
                absC = std::max(absC, HitChance(c.miss, c.radius, cone));
            }

            if (m_AutoEligibleUs == 0) { m_AutoEligibleUs = now; m_AutoBestRel = rel; m_AutoLastRel = rel; m_AutoTrend = 0; }
            if (std::fabs(rel - m_AutoLastRel) > kAutoStep)
            {
                m_AutoTrend = rel > m_AutoLastRel ? 1 : -1;
                m_AutoLastRel = rel;
            }
            m_AutoBestRel = std::max(m_AutoBestRel, rel);
            const float waitedMs = (now - m_AutoEligibleUs) / 1000.f;

            const char* why = nullptr;
            if (absC >= kAutoCertain)                          why = "certain";
            else if (rel >= kAutoGood)                         why = "centered";
            else if (m_AutoTrend < 0)                          why = "leaving";
            else if (m_AutoTrend == 0 && waitedMs >= kAutoTrendMs) why = "steady";
            else if (m_AutoTrend > 0 && waitedMs >= kAutoMaxWaitMs) why = "max-wait";

            if (!why)
            {
                if (!m_LogBlocked)
                {
                    m_LogBlocked = true;
                    TLOG("WAIT rel={:.0f}% abs={:.0f}% best={:.0f}% trend={} | {}", rel * 100.f, absC * 100.f,
                         m_AutoBestRel * 100.f, m_AutoTrend, HitsText(fs.inaccuracy));
                }
                m_TriggerState = TriggerState::LowChance;
                return;
            }
            m_AutoReason = why;
            m_AutoRel = rel;
            m_AutoAbs = absC;
            m_AutoWaitedMs = waitedMs;
        }
    }

    constexpr int clickMs = 15;

    m_TriggerFired = true;
    m_TriggerLastFireUs = now;
    m_TriggerState = TriggerState::Fired;
    ++m_TriggerShots;
    KmboxOutput::MouseLeft(true);
    std::thread([clickMs]{
        std::this_thread::sleep_for(std::chrono::milliseconds(clickMs));
        KmboxOutput::MouseLeft(false);
    }).detach();
    logAtExit.Flush();
    TLOG("FIRE #{} weapon={} after {:.1f}ms auto={} rel={:.0f}% abs={:.0f}% waited={:.0f}ms | {}", m_TriggerShots.load(), frame->localWeaponDef,
         (now - m_TriggerOnTargetSinceUs) / 1000.0, m_AutoReason, m_AutoRel * 100.f, m_AutoAbs * 100.f, m_AutoWaitedMs,
         HitsText(m_DiagPenalty.load() + std::max(m_DiagTurning.load(), 0.f)));

}

void Aimbot::LogShotContext(const std::shared_ptr<const SdkFrame>& frame, uint64_t targetPawn)
{
    auto valid = [](uint64_t p) { return p >= 0x10000 && p <= 0x7FFFFFFFFFFF; };
    Vector3 myVel{}, enVel{};
    uint32_t myFlags = 0, enFlags = 0;
    int32_t shots = -1;
    float recoilIndex = -1.f;
    ScatterReads::Request reqs[6];
    size_t n = 0;
    int iMyVel = -1, iMyFlags = -1, iShots = -1, iRecoil = -1, iEnVel = -1, iEnFlags = -1;
    if (valid(frame->localPawn))
    {
        iMyVel = static_cast<int>(n);   reqs[n++] = { frame->localPawn + off::m_vecAbsVelocity, &myVel, sizeof(myVel) };
        iMyFlags = static_cast<int>(n); reqs[n++] = { frame->localPawn + off::m_fFlags, &myFlags, sizeof(myFlags) };
        iShots = static_cast<int>(n);   reqs[n++] = { frame->localPawn + off::m_iShotsFired, &shots, sizeof(shots) };
    }
    if (valid(frame->localWeapon))
    {
        iRecoil = static_cast<int>(n);  reqs[n++] = { frame->localWeapon + off::m_flRecoilIndex, &recoilIndex, sizeof(recoilIndex) };
    }
    if (valid(targetPawn))
    {
        iEnVel = static_cast<int>(n);   reqs[n++] = { targetPawn + off::m_vecAbsVelocity, &enVel, sizeof(enVel) };
        iEnFlags = static_cast<int>(n); reqs[n++] = { targetPawn + off::m_fFlags, &enFlags, sizeof(enFlags) };
    }
    if (n) TriggerScatter().Batch(std::span<ScatterReads::Request>(reqs, n));
    auto ok = [&](int i) { return i >= 0 && reqs[i].success; };

    m_Pending.shotsAfterClick = ok(iShots) ? shots : -1;

    float enSpeed = -1.f, enLateral = -1.f;
    if (ok(iEnVel) && std::isfinite(enVel.x) && std::isfinite(enVel.y) && std::isfinite(enVel.z))
    {
        enSpeed = std::sqrt(enVel.x * enVel.x + enVel.y * enVel.y + enVel.z * enVel.z);
        float d[3] = { m_AngPrevDir[0], m_AngPrevDir[1], m_AngPrevDir[2] };
        const float along = enVel.x * d[0] + enVel.y * d[1] + enVel.z * d[2];
        const float lx = enVel.x - d[0] * along, ly = enVel.y - d[1] * along, lz = enVel.z - d[2] * along;
        enLateral = std::sqrt(lx * lx + ly * ly + lz * lz);
    }
    const float mySpeed = ok(iMyVel) ? std::sqrt(myVel.x * myVel.x + myVel.y * myVel.y) : -1.f;

    const uint64_t nowMs = GetTickCount64();
    const auto fast = sdk.LatestBones();
    const uint64_t vmMs = sdk.LatestViewMatrixMs();
    const uint64_t steadyMs = SDK::SteadyMs();
    TLOG("CTX #{} me: speed={:.1f} ground={} duck={} shotsFired={} recoilIdx={:.2f} aimMove={:.0f}deg/s | "
         "target: speed={:.1f} lateral={:.1f} ground={} duck={} hp={} armor={} helmet={} | "
         "data age: frame={}ms bones={}ms camera={}ms | map={}",
         m_Pending.no, mySpeed, ok(iMyFlags) ? int(myFlags & 1u) : -1, ok(iMyFlags) ? int((myFlags >> 1) & 1u) : -1,
         m_Pending.shotsAfterClick, ok(iRecoil) ? recoilIndex : -1.f, m_AngVelDegS,
         enSpeed, enLateral, ok(iEnFlags) ? int(enFlags & 1u) : -1, ok(iEnFlags) ? int((enFlags >> 1) & 1u) : -1,
         m_Pending.hpBefore, m_Pending.armor, m_Pending.helmet ? 1 : 0,
         nowMs - frame->capturedMs, fast ? static_cast<long long>(nowMs - fast->capturedMs) : -1LL,
         vmMs ? static_cast<long long>(steadyMs) - static_cast<long long>(vmMs) : -1LL, frame->mapName);
}

bool Aimbot::TargetHeadMiss(const std::shared_ptr<const SdkFrame>& frame, int targetIndex,
                            float& miss, float& rawMiss, float& dz, float& depth, uint64_t& matrixAgeMs)
{
    const auto recheck = frame->recheck;
    if (!recheck) return false;
    const auto vm = sdk.LatestViewMatrix();
    const Matrix& m = vm ? *vm : frame->viewMatrix;
    const uint64_t nowMs = GetTickCount64();
    const uint64_t vmMs = sdk.LatestViewMatrixMs();
    const uint64_t steadyMs = SDK::SteadyMs();
    matrixAgeMs = vmMs && steadyMs >= vmMs ? steadyMs - vmMs : 0;
    VisibilityCheck::Vec dir{ m[3][0], m[3][1], m[3][2] };
    const float len = TrajectoryPhysics::Length(dir);
    if (!std::isfinite(len) || len < 1e-6f) return false;
    dir = dir * (1.f / len);
    const auto fast = sdk.LatestBones();
    for (const auto& slow : frame->players)
    {
        if (slow.index != targetIndex) continue;
        PlayerData p = slow;
        SDK::ApplyFastBones(fast.get(), p, nowMs);
        const Vector3& b = p.bones[(int)BoneID::Head];
        if (b.Zero()) return false;
        const VisibilityCheck::Vec bone{ b.x, b.y, b.z };
        depth = TrajectoryPhysics::Dot(bone - recheck->eye, dir);
        if (!(depth > 1.f)) return false;
        const VisibilityCheck::Vec onPath = recheck->eye + dir * depth;
        dz = onPath.z - b.z;
        rawMiss = TrajectoryPhysics::Length(onPath - bone);
        const VisibilityCheck::Vec center{ b.x, b.y, b.z + g_HitModel.headOffsetZ };
        const float d2 = TrajectoryPhysics::Dot(center - recheck->eye, dir);
        miss = TrajectoryPhysics::Length(recheck->eye + dir * d2 - center);
        return true;
    }
    return false;
}

void Aimbot::PollShotRegistration(const std::shared_ptr<const SdkFrame>& frame)
{
    if (!m_Pending.active || m_Pending.regDone) return;
    const uint64_t nowUs = NowUs();
    const float sinceMs = (nowUs - m_Pending.clickUs) / 1000.f;
    if (sinceMs > 200.f || m_Pending.shotsAfterClick < 0)
    {
        m_Pending.regDone = true;
        TLOG("REG #{} not seen (shotsFired {} after click, {:.0f}ms)", m_Pending.no, m_Pending.shotsAfterClick, sinceMs);
        return;
    }
    float miss = -1.f, raw = -1.f, dz = 0.f, depth = 0.f;
    uint64_t camAge = 0;
    const bool sampled = TargetHeadMiss(frame, m_Pending.target, miss, raw, dz, depth, camAge);
    int32_t shots = -1;
    if (!TriggerScatter().Read(frame->localPawn + off::m_iShotsFired, &shots, sizeof(shots))) return;
    if (shots <= m_Pending.shotsAfterClick)
    {
        if (shots >= 0 && shots < m_Pending.shotsAfterClick) m_Pending.shotsAfterClick = shots;
        if (sampled) { m_Pending.regMiss = miss; m_Pending.regRaw = raw; m_Pending.regDz = dz; m_RegDepth = depth; m_RegCamAge = camAge; }
        return;
    }
    m_Pending.regDone = true;
    m_Pending.regLatencyMs = (NowUs() - m_Pending.clickUs) / 1000.f;
    if (m_Pending.regMiss < 0.f && sampled)
    {
        m_Pending.regMiss = miss; m_Pending.regRaw = raw; m_Pending.regDz = dz; m_RegDepth = depth; m_RegCamAge = camAge;
    }
    TLOG("REG #{} shot fired by the game {:.1f}ms after click (shotsFired {}) | aim just before the shot: miss={:.2f}/{:.2f} raw={:.2f} dz={:+.2f} dist={:.1f}m camera age={}ms | at decision: miss={:.2f} raw={:.2f} dz={:+.2f}",
         m_Pending.no, m_Pending.regLatencyMs, shots, m_Pending.regMiss, g_HitModel.headRadius, m_Pending.regRaw,
         m_Pending.regDz, m_RegDepth * 0.0254f, m_RegCamAge, m_Pending.decMiss, m_Pending.decRaw, m_Pending.decDz);
}

void Aimbot::ResolvePendingShot(const std::shared_ptr<const SdkFrame>& frame)
{
    const PendingShot s = m_Pending;
    m_Pending.active = false;

    int hpAfter = -1;
    for (const auto& p : frame->radarPlayers)
        if (p.index == s.target) { hpAfter = std::max(p.health, 0); break; }
    if (hpAfter < 0 && std::find(frame->deadPlayerIndices.begin(), frame->deadPlayerIndices.end(), s.target) != frame->deadPlayerIndices.end())
        hpAfter = 0;

    int hitsNow = -1;
    if (ReadServerHits(frame->localPawn, hitsNow)) m_LastServerHits = hitsNow;
    const int serverHits = hitsNow >= 0 && s.hitsBefore >= 0 && hitsNow >= s.hitsBefore ? hitsNow - s.hitsBefore : -1;
    const int damage = s.hpBefore > 0 && hpAfter >= 0 ? s.hpBefore - hpAfter : -1;

    const char* verdict = "?";
    if (damage >= 90) verdict = "HEAD";
    else if (damage > 0) verdict = hpAfter == 0 ? "KILL(low hp)" : "BODY";
    else if (damage == 0 && serverHits > 0) verdict = "HIT(other enemy?)";
    else if (damage == 0 && serverHits == 0) verdict = "MISS";
    else if (damage == 0) verdict = "MISS?";

    TLOG("RESULT #{} weapon={} {} | dmg={} hp {}->{} armor={} helmet={} serverHits+={} target={} after {}ms | "
         "regLatency={:.1f}ms miss decision={:.2f} shot={:.2f}",
         s.no, s.weaponDef, verdict, damage, s.hpBefore, hpAfter, s.armor, s.helmet ? 1 : 0, serverHits, s.target,
         GetTickCount64() - s.firedMs, s.regLatencyMs, s.decMiss, s.regMiss);
}

void Aimbot::TriggerDiag(const std::shared_ptr<const SdkFrame>& frame)
{
    const auto& aimCfg = config.Aim.For(frame->localWeaponDef);
    PollShotRegistration(frame);
    if (m_Pending.active && GetTickCount64() - m_Pending.firedMs >= 350)
        ResolvePendingShot(frame);
    if (!aimCfg.Trigger) return;
    if (const uint64_t ms = GetTickCount64(); ms - m_DiagReadMs >= 100)
    {
        m_DiagReadMs = ms;
        if (!m_Pending.active)
            if (int h = -1; ReadServerHits(frame->localPawn, h)) m_LastServerHits = h;
        const FireState d = ReadFireState(frame->localPawn, frame->localWeapon, true, true);
        m_DiagPenalty = d.accuracyOk ? d.penalty : -1.f;
        m_DiagTurning = d.accuracyOk ? d.turning : -1.f;
        m_DiagAge = d.accuracyOk && d.lastUpdate >= 0.f && frame->curTime > 0.f ? frame->curTime - d.lastUpdate : -1.f;

        TLOG("ACC weapon={} pen={:.3f}mrad turn={:.3f}mrad lastUpd={:.3f} curTime={:.3f} age={:.3f}s | speed={:.1f} ground={} | state={} shots={}",
             frame->localWeaponDef, m_DiagPenalty.load() * 1000.f, m_DiagTurning.load() * 1000.f,
             d.lastUpdate, frame->curTime, m_DiagAge.load(),
             d.movementOk ? d.speed : -1.f, d.movementOk ? (d.onGround ? 1 : 0) : -1,
             static_cast<int>(m_TriggerState.load()), m_TriggerShots.load());

        char settings[512];
        std::snprintf(settings, sizeof(settings),
                      "SETTINGS weapon=%d delay=%d-%dms cooldown=%dms mask=0x%X hitchance=auto%d still=%d maxspeed=%.0f | model head=%.2f cone=x%.2f+%.1fmrad offset=%+.2f | map=%s",
                      frame->localWeaponDef, aimCfg.TriggerDelayMin, aimCfg.TriggerDelayMax, aimCfg.TriggerCooldownMs,
                      aimCfg.TriggerBoneMask, -1, aimCfg.TriggerStillOnly ? 1 : 0, aimCfg.TriggerMaxSpeed,
                      HitModelFor(frame->localWeaponDef).headRadius, HitModelFor(frame->localWeaponDef).coneScale,
                      HitModelFor(frame->localWeaponDef).extraSpread * 1000.f, HitModelFor(frame->localWeaponDef).headOffsetZ,
                      frame->mapName.c_str());
        if (m_LogSettings != settings)
        {
            m_LogSettings = settings;
            TLOG("{}", settings);
        }

    }

}

std::string Aimbot::HitsText(float inaccuracy) const
{
    std::string s;
    char buf[160];
    for (int i = 0; i < m_TriggerHitCount; ++i)
    {
        const auto& c = m_TriggerHits[i];
        std::snprintf(buf, sizeof(buf), "%s[%s p%d miss=%.2f/%.2f raw=%.2f dz=%+.2f dist=%.1fm cone=%.2f lat=%.0f abs=%.0f%% rel=%.0f%%]",
                      i ? " " : "", kRegionNames[std::clamp(c.region, 0, 6)], c.player, c.miss, c.radius, c.rawMiss, c.dz,
                      c.depth * 0.0254f, ConeAt(inaccuracy, c.depth), c.lateral,
                      inaccuracy >= 0.f ? HitChance(c.miss, c.radius, CandidateCone(c, inaccuracy)) * 100.f : -1.f,
                      inaccuracy >= 0.f ? RelativeChance(c.miss, c.radius, CandidateCone(c, inaccuracy)) * 100.f : -1.f);
        s += buf;
    }
    if (m_TriggerHitCount == 0) s = "(no path data)";
    return s;
}
