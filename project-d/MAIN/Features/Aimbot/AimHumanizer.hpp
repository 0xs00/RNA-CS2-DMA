#pragma once
#include <algorithm>
#include <cmath>
#include <random>

namespace AimHumanizer
{
    inline constexpr float kMaxCurveDeg = 40.f;
    inline constexpr float kTickSeconds = 0.004f;

    struct Lock
    {
        float side = 1.f;
        float startDist = 0.f;
        uint64_t startMs = 0;
        bool reached = false;
    };

    template <class Rng>
    Lock NewLock(float startDist, uint64_t nowMs, Rng& rng)
    {
        std::uniform_int_distribution<int> coin(0, 1);
        Lock l;
        l.side = coin(rng) ? 1.f : -1.f;
        l.startDist = startDist;
        l.startMs = nowMs;
        return l;
    }

    inline float BezierY(float x, float x1, float y1, float x2, float y2)
    {
        x = std::clamp(x, 0.f, 1.f);
        x1 = std::clamp(x1, 0.f, 1.f); x2 = std::clamp(x2, 0.f, 1.f);
        auto bez = [](float t, float p1, float p2) {
            const float u = 1.f - t;
            return 3.f * u * u * t * p1 + 3.f * u * t * t * p2 + t * t * t;
        };
        float lo = 0.f, hi = 1.f, t = x;
        for (int i = 0; i < 24; ++i)
        {
            t = (lo + hi) * 0.5f;
            if (bez(t, x1, x2) < x) lo = t; else hi = t;
        }
        return bez(t, y1, y2);
    }

    inline float CurveFraction(float distPx, float fovPx, float minPct, float maxPct,
                               float x1, float y1, float x2, float y2)
    {
        const float x = fovPx > 1.f ? distPx / fovPx : 1.f;
        const float y = std::clamp(BezierY(x, x1, y1, x2, y2), 0.f, 1.f);
        const float lo = std::clamp(minPct, 0.f, 100.f), hi = std::clamp(maxPct, 0.f, 100.f);
        return (lo + (hi - lo) * y) / 100.f;
    }

    inline constexpr float kMaxDeadlineFraction = 0.18f;

    inline float DeadlineFraction(float maxAimTimeS, float elapsedS)
    {
        if (maxAimTimeS <= 0.f) return 0.f;
        const float left = maxAimTimeS - elapsedS;
        if (left <= kTickSeconds) return kMaxDeadlineFraction;
        const float ticks = left / kTickSeconds;
        return std::min(kMaxDeadlineFraction, 1.f - std::pow(0.05f, 1.f / ticks));
    }

    inline void Bend(float& mx, float& my, float dist, float curvePct, const Lock& l)
    {
        if (curvePct <= 0.f || l.startDist <= 1.f)
            return;
        const float t = std::clamp(dist / l.startDist, 0.f, 1.f);
        const float angle = std::clamp(curvePct, 0.f, 100.f) / 100.f * kMaxCurveDeg * 0.0174532925f * l.side * t;
        const float c = std::cos(angle), s = std::sin(angle);
        const float x = mx * c - my * s, y = mx * s + my * c;
        mx = x; my = y;
    }
}
