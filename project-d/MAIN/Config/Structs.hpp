#pragma once
#include <array>
#include "LegitWeapons.hpp"

namespace Structs
{
    struct KmboxConfig
    {
        bool Enabled;
        int Backend;
        int ComPort;
        std::string Ip;
        unsigned short Port;
        std::string Uuid;
    };

    struct FuserConfig
    {
        bool Enabled = false;
    };

    inline constexpr int kTriggerDelayMaxMs = 300;
    inline constexpr int kTriggerCooldownMaxMs = 1000;
    inline constexpr int kAimSwitchDelayMaxMs = 1000;

    struct LegitSettings
    {
        bool  Aimbot = false;
        bool  AimVisible = false;
        bool  AimFriendly = false;
        bool  DrawFov = false;
        float AimbotFov = 120.f;
        float AimbotSmoothX = 10.f;
        float AimbotSmoothY = 10.f;
        int   AimbotBoneMask = 1;
        int   AimbotPriority = 0;
        int   AimbotSwitchDelayMs = 0;
        bool  HumanEnabled = true;
        bool  Deadzone = false;
        float DeadzonePx = 3.f;
        float MaxAimTime = 0.f;
        int   AimPath = 0;
        float PathCurve = 50.f;
        int   SmoothType = 0;
        float MinSpeed = 2.f;
        float MaxSpeed = 6.5f;
        float BezierX1 = 0.4f, BezierY1 = 0.f, BezierX2 = 0.2f, BezierY2 = 1.f;

        bool  Trigger = false;
        int   TriggerDelayMin = 0;
        int   TriggerDelayMax = 0;
        int   TriggerCooldownMs = 0;
        int   TriggerBoneMask = 1;
        bool  TriggerStillOnly = false;
        float TriggerMaxSpeed = 10.f;

        bool  AimSmokeCheck = false;
        bool  AimAirCheck = false;
        bool  AimFlashCheck = false;
        bool  AimScopeCheck = false;
        bool  TriggerAirCheck = false;
        bool  TriggerFlashCheck = false;
        bool  TriggerScopeCheck = false;

        bool  Rcs = false;
        bool  RcsReturn = false;
        int   RcsBulletStart = 2;
        int   RcsBulletEnd = 30;
        float RcsX = 1.f;
        float RcsY = 1.f;

        bool operator==(const LegitSettings&) const = default;
    };

    struct StatusIndicator
    {
        bool  Enabled = false;
        float Pos[2] = { 20.f, 400.f };
        float OnColor[4] = { 0.30f, 0.90f, 0.45f, 1.f };
        float OffColor[4] = { 0.90f, 0.32f, 0.32f, 1.f };
    };

    struct LegitWeaponConfig
    {
        bool Override = false;
        LegitSettings Settings;
    };

    struct AimConfig
    {
        LegitSettings General;
        std::array<LegitWeaponConfig, LegitWeapons::kCount> Weapons{};

        int TriggerKey = 0;
        int TriggerKeyMode = 0;
        int AimbotKey = 0;
        int AimbotKeyMode = 0;
        ImVec4 AimbotFovColor{ 1.f, 1.f, 1.f, 1.f };
        bool TriggerNoMapFallback = false;
        StatusIndicator AimIndicator{};
        StatusIndicator TriggerIndicator{ false, { 20.f, 424.f } };

        const LegitSettings& For(int weaponDef) const
        {
            const int i = LegitWeapons::IndexOf(weaponDef);
            return i >= 0 && Weapons[i].Override ? Weapons[i].Settings : General;
        }
    };
    static constexpr int kAimBoneRegionCount = 7;
    static constexpr int kAimBoneMaskAll = (1 << kAimBoneRegionCount) - 1;

    struct EspGroup
    {
        bool Enabled = true;
        bool Box = true;
        bool Skeleton = true;
        bool Health = true;
        bool Name = false;
        bool Weapon = false;
        int  HealthSide = 3;
        int  NameSide = 0;
        int  WeaponSide = 1;
        float BoxColor[4] = { 1.f, 1.f, 1.f, 1.f };
        bool  SkeletonVisCheck = true;
        float SkeletonColor[4] = { 0.20f, 0.95f, 0.35f, 1.f };
        float SkeletonHiddenColor[4] = { 0.95f, 0.22f, 0.22f, 1.f };
        float NameColor[4] = { 1.f, 1.f, 1.f, 1.f };
        bool Head = false;
        float HeadSize = 6.f;
        bool WeaponIcon = false;
        float HealthGap = 2.f;
    };

    struct BombTimerConfig
    {
        bool Enabled = false;
        float Pos[2] = { 1200.f, 32.f };
        bool WorldMarker = true;
    };

    struct SpectatorListConfig
    {
        bool Enabled = false;
        float Pos[2] = { 1200.f, 180.f };
    };

    struct GrenadeLineupsConfig
    {
        bool Enabled = false;
        float Range = 2000.f;
    };

    struct TrajectoryConfig
    {
        bool Enabled = false;
        float Color[4] = { 0.557f, 0.525f, 0.964f, 1.f };
    };

    struct RadarConfig
    {
        bool  Enabled = false;
        bool  ShowTeam = true;
        bool  ShowDead = false;
    };

    struct WebRadarConfig
    {
        bool Enabled = false;
        bool AllowLan = false;
        bool Public = false;
        int  MapStyle = 0;
    };

    struct UtilityTimersConfig
    {
        bool Smoke = true;
        bool Molotov = true;
        bool MolotovRadius = true;
        bool GrenadeEsp = true;
    };

    struct MiscConfig
    {
        BombTimerConfig Bomb;
        UtilityTimersConfig UtilityTimers;
        SpectatorListConfig Spectators;
        GrenadeLineupsConfig Lineups;
        TrajectoryConfig Trajectory;
        RadarConfig Radar;
        WebRadarConfig WebRadar;
    };

    struct VisualsConfig
    {
        bool Enabled = true;
        bool VSync = false;
        bool Background = false;
        bool AutoHideCursor = false;

        bool VisibleOnly = false;
        bool ShowDormant = false;
        bool TeamCheck = true;
        bool VisConfirmSpotted = false;
        float MaxDistance = 200.f;

        EspGroup T  = { true, true, true, true, true, true, 3, 0, 1,
                        { 1.00f, 0.00f, 0.00f, 1.f }, true,
                        { 0.20f, 0.95f, 0.35f, 1.f }, { 0.95f, 0.22f, 0.22f, 1.f }, { 1.f, 1.f, 1.f, 1.f },
                        false, 6.f, true, 2.944444f };
        EspGroup CT = { true, true, true, true, true, true, 3, 0, 1,
                        { 0.36f, 0.62f, 1.00f, 1.f }, true,
                        { 0.20f, 0.95f, 0.35f, 1.f }, { 0.95f, 0.22f, 0.22f, 1.f }, { 1.f, 1.f, 1.f, 1.f },
                        false, 6.f, true, 2.944444f };

        int   BoxType = 1;
        float BoxThickness = 1.5f;
        bool  BoxOutline = true;
        bool  BoxFilled = false;
        float BoxRounding = 0.f;

        int   SkeletonType = 0;
        float SkeletonThickness = 1.5f;

        float MenuAccent[4] = { 0.557f, 0.525f, 0.964f, 1.f };

        EspGroup& GroupFor(int team) { return team == 2 ? T : CT; }
    };
}
