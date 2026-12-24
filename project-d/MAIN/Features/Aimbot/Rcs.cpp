#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "Rcs.hpp"
#include "Kmbox/Serial.hpp"

namespace
{
    constexpr float kMouseDegPerCount = 0.022f;
    constexpr uint64_t kReturnTimeoutMs = 1500;

    uint64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    struct PunchCache { int32_t count; int32_t pad; uint64_t data; };
    static_assert(sizeof(PunchCache) == 0x10);

    bool ValidCache(const PunchCache& c)
    {
        return c.count > 0 && c.count <= 4096 && c.data > 0x10000 && c.data < 0x7FFFFFFFFFFF;
    }

    bool ReadAimPunch(ScatterReads::ReadOnlyScatter& read, uint64_t pawn, Vector3& punch, int32_t& shots, bool& alive)
    {
        alive = true;
        uint64_t svc = 0;
        ScatterReads::Request s1[] = {
            { pawn + off::m_pAimPunchServices, &svc,   sizeof(svc) },
            { pawn + off::m_iShotsFired,       &shots, sizeof(shots) },
        };
        read.Batch(s1);
        if (!s1[0].success || !s1[1].success)
            return false;
        if (!svc)
        {
            alive = false;
            return false;
        }

        PunchCache pred{}, unpred{};
        ScatterReads::Request s2[] = {
            { svc + off::AimPunchPredictableCache,   &pred,   sizeof(pred) },
            { svc + off::AimPunchUnpredictableCache, &unpred, sizeof(unpred) },
        };
        read.Batch(s2);
        if (!s2[0].success || !s2[1].success)
            return false;

        Vector3 a{}, b{};
        ScatterReads::Request s3[2];
        size_t n = 0;
        if (ValidCache(pred))
            s3[n++] = { pred.data + static_cast<uint64_t>(pred.count - 1) * 12, &a, 12 };
        if (ValidCache(unpred))
            s3[n++] = { unpred.data + static_cast<uint64_t>(unpred.count - 1) * 12, &b, 12 };
        if (n == 0)
        {
            punch = {};
            return true;
        }
        read.Batch(std::span<ScatterReads::Request>(s3, n));
        for (size_t i = 0; i < n; ++i)
            if (!s3[i].success)
                return false;

        punch = { a.x + b.x, a.y + b.y, 0.f };
        return std::isfinite(punch.x) && std::isfinite(punch.y) &&
               std::fabs(punch.x) < 45.f && std::fabs(punch.y) < 45.f;
    }
}

void Rcs::Reset()
{
    m_HasPrev = false;
    m_RemX = m_RemY = 0.f;
    m_AccX = m_AccY = 0;
    m_Returning = false;
}

void Rcs::Send(float pxPerDeg, float dPitch, float dYaw)
{
    m_RemX += -dYaw * pxPerDeg;
    m_RemY +=  dPitch * pxPerDeg;
    const int moveX = static_cast<int>(m_RemX);
    const int moveY = static_cast<int>(m_RemY);
    m_RemX -= static_cast<float>(moveX);
    m_RemY -= static_cast<float>(moveY);
    if (moveX == 0 && moveY == 0)
        return;
    KmboxOutput::MouseMove(moveX, moveY);
    m_AccX += moveX;
    m_AccY += moveY;
}

void Rcs::Tick()
{
    const auto frame = sdk.Latest();
    if (!frame || !frame->hasLocal || !frame->localPawn)
    {
        Reset();
        m_LiveShots = -1;
        return;
    }

    const auto& cfg = config.Aim.For(frame->localWeaponDef);
    if (frame->localWeaponDef != m_LastWeaponDef)
    {
        Reset();
        m_LastWeaponDef = frame->localWeaponDef;
    }
    if (!cfg.Rcs)
    {
        Reset();
        m_LiveShots = -1;
        return;
    }

    thread_local ScatterReads::ReadOnlyScatter read;
    Vector3 punch{};
    int32_t shots = 0;
    bool alive = true;
    if (!ReadAimPunch(read, frame->localPawn, punch, shots, alive))
    {
        if (!alive)
        {
            Reset();
            m_LiveShots = -1;
        }
        return;
    }
    m_LiveShots = shots;
    m_LivePitch = punch.x;
    m_LiveYaw = punch.y;

    if (!KmboxOutput::IsConnected())
    {
        Reset();
        return;
    }

    const float sens = Globals::GameSensitivity.load();
    if (!(sens > 0.f))
    {
        Reset();
        return;
    }
    const float pxPerDeg = 1.f / (sens * kMouseDegPerCount);
    const float pitch = punch.x * std::clamp(cfg.RcsY, 0.f, 2.f);
    const float yaw   = punch.y * std::clamp(cfg.RcsX, 0.f, 2.f);

    if (!m_HasPrev)
    {
        m_PrevPitch = pitch;
        m_PrevYaw = yaw;
        m_HasPrev = true;
    }
    const float dPitch = m_PrevPitch - pitch;
    const float dYaw   = m_PrevYaw - yaw;
    m_PrevPitch = pitch;
    m_PrevYaw = yaw;

    if (shots > 0)
    {
        if (m_Returning)
        {
            m_Returning = false;
            m_AccX = m_AccY = 0;
            m_RemX = m_RemY = 0.f;
        }
        const int start = std::clamp(cfg.RcsBulletStart, 1, 30);
        const int end   = std::clamp(cfg.RcsBulletEnd, start, 30);
        if (shots >= start && shots <= end)
            Send(pxPerDeg, dPitch, dYaw);
        return;
    }

    if (!cfg.RcsReturn || (m_AccX == 0 && m_AccY == 0))
    {
        m_AccX = m_AccY = 0;
        m_Returning = false;
        m_RemX = m_RemY = 0.f;
        return;
    }

    const float punchSize = std::hypot(pitch, yaw);
    const uint64_t now = NowMs();
    if (!m_Returning)
    {
        m_Returning = true;
        m_RetStartX = m_AccX;
        m_RetStartY = m_AccY;
        m_RetPunch = std::max(punchSize, 0.001f);
        m_RetStartMs = now;
    }

    float left = std::clamp(punchSize / m_RetPunch, 0.f, 1.f);
    if (left < 0.02f || now - m_RetStartMs > kReturnTimeoutMs)
        left = 0.f;
    const int moveX = static_cast<int>(std::lround(m_RetStartX * left)) - m_AccX;
    const int moveY = static_cast<int>(std::lround(m_RetStartY * left)) - m_AccY;
    if (moveX != 0 || moveY != 0)
    {
        KmboxOutput::MouseMove(moveX, moveY);
        m_AccX += moveX;
        m_AccY += moveY;
    }
    if (left == 0.f)
    {
        m_Returning = false;
        m_AccX = m_AccY = 0;
    }
}
