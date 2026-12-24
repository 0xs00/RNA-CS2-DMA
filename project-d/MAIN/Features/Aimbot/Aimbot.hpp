#pragma once
#include "AimHumanizer.hpp"
#include <Pch.hpp>
#include "AimbotCurves.hpp"

class Aimbot
{
public:
    void Init();
    void Update();
    void TriggerTick();

    bool CurvesReady() const { return m_Curves.IsReady(); }

    enum class TriggerState : int { Off, KeyUp, NoTarget, NotChecked, Waiting, Fired, Moving, LowChance, Blocked };
    TriggerState LastTriggerState() const { return m_TriggerState.load(); }
    uint32_t TriggerShots() const { return m_TriggerShots.load(); }

    struct AccuracyDiag
    {
        float penalty = -1.f;
        float turning = -1.f;
        float ageS = -1.f;
        float chance = -1.f;
        float distance = 0.f;
    };
    AccuracyDiag LastAccuracy() const
    {
        return { m_DiagPenalty.load(), m_DiagTurning.load(), m_DiagAge.load(), m_DiagChance.load(), m_DiagDistance.load() };
    }

    static Aimbot& Get()
    {
        static Aimbot instance;
        return instance;
    }

private:
    struct Target
    {
        int index = -1;
        Vector2 screenPos{};
        float distance = 0.f;
    };

    Target FindTarget(const std::shared_ptr<const struct SdkFrame>& frame, const Matrix& viewMatrix);
    bool IsKeyActive();

    void TriggerUpdate(const std::shared_ptr<const struct SdkFrame>& frame, const Matrix& viewMatrix);
    bool IsTriggerKeyActive();
    bool CrosshairOnEnemy(const std::shared_ptr<const struct SdkFrame>& frame, const Matrix& viewMatrix);
    bool SpottedCrosshairHit(const std::shared_ptr<const struct SdkFrame>& frame, const Matrix& viewMatrix, int mask);

    AimbotCurves m_Curves;
    bool m_WasActive = false;
    int  m_LastTargetIndex = -1;
    uint64_t m_LastTargetMs = 0;
    int  m_LockTarget = -1;
    AimHumanizer::Lock m_Lock{};
    uint64_t m_EventSeed = 0;
    std::mt19937_64 m_Rng{ std::random_device{}() };

    bool  m_TriggerOnTarget = false;
    uint64_t m_TriggerOnTargetSinceUs = 0;
    uint64_t m_TriggerDelayUs = 0;
    std::mt19937_64 m_TriggerRng{ std::random_device{}() };
    uint64_t m_TriggerLastFireUs = 0;
    bool  m_TriggerFired = false;
    bool  m_TriggerSawUnchecked = false;
    struct HitCandidate { float miss; float depth; float radius; int region; int player; float dz; float rawMiss; float lateral; };
    std::array<HitCandidate, 16> m_TriggerHits{};
    int   m_TriggerHitCount = 0;
    float m_TriggerDir[3] = {};
    uint64_t m_AutoEligibleUs = 0;
    float m_AutoBestRel = 0.f, m_AutoLastRel = 0.f;
    int   m_AutoTrend = 0;
    const char* m_AutoReason = "instant";
    float m_AutoRel = -1.f, m_AutoAbs = -1.f, m_AutoWaitedMs = 0.f;
    uint64_t m_DiagReadMs = 0;
    uint64_t m_LogOnTargetMs = 0;
    uint64_t m_LogFlushMs = 0;
    bool     m_LogBlocked = false;
    std::string m_LogSettings;
    struct PendingShot
    {
        bool     active = false;
        uint32_t no = 0;
        int      target = -1;
        int      hpBefore = -1;
        int      armor = -1;
        bool     helmet = false;
        int      hitsBefore = -1;
        uint64_t firedMs = 0;
        uint64_t clickUs = 0;
        int      weaponDef = 0;
        float    decMiss = -1.f, decRaw = -1.f, decDz = 0.f;
        int      shotsAfterClick = -1;
        bool     regDone = false;
        float    regLatencyMs = -1.f;
        float    regMiss = -1.f, regRaw = -1.f, regDz = 0.f;
    };
    PendingShot m_Pending;
    int m_LastServerHits = -1;
    void ResolvePendingShot(const std::shared_ptr<const struct SdkFrame>& frame);
    void LogShotContext(const std::shared_ptr<const struct SdkFrame>& frame, uint64_t targetPawn);
    void PollShotRegistration(const std::shared_ptr<const struct SdkFrame>& frame);
    bool TargetHeadMiss(const std::shared_ptr<const struct SdkFrame>& frame, int targetIndex,
                        float& miss, float& rawMiss, float& dz, float& depth, uint64_t& matrixAgeMs);
    float    m_RegDepth = 0.f;
    uint64_t m_RegCamAge = 0;
    float    m_AngVelDegS = 0.f;
    float    m_AngPrevDir[3] = {};
    uint64_t m_AngPrevMs = 0;
    std::string HitsText(float inaccuracy) const;
    void TriggerDiag(const std::shared_ptr<const struct SdkFrame>& frame);
    std::atomic<float> m_DiagPenalty{ -1.f }, m_DiagTurning{ -1.f }, m_DiagAge{ -1.f };
    std::atomic<float> m_DiagChance{ -1.f }, m_DiagDistance{ 0.f };
    std::atomic<TriggerState> m_TriggerState{ TriggerState::Off };
    std::atomic<uint32_t> m_TriggerShots{ 0 };
};

inline Aimbot& aim = Aimbot::Get();
