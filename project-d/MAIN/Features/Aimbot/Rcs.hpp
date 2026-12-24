#pragma once
#include <Pch.hpp>

class Rcs
{
public:
    void Tick();

    struct Live { int shots = -1; float pitch = 0.f, yaw = 0.f; };
    Live LastLive() const { return { m_LiveShots.load(), m_LivePitch.load(), m_LiveYaw.load() }; }

    static Rcs& Get()
    {
        static Rcs instance;
        return instance;
    }

private:
    void Reset();
    void Send(float pxPerDeg, float dPitch, float dYaw);

    int   m_LastWeaponDef = -1;
    bool  m_HasPrev = false;
    float m_PrevPitch = 0.f, m_PrevYaw = 0.f;
    float m_RemX = 0.f, m_RemY = 0.f;

    int   m_AccX = 0, m_AccY = 0;
    bool  m_Returning = false;
    int   m_RetStartX = 0, m_RetStartY = 0;
    float m_RetPunch = 0.f;
    uint64_t m_RetStartMs = 0;

    std::atomic<int>   m_LiveShots{ -1 };
    std::atomic<float> m_LivePitch{ 0.f }, m_LiveYaw{ 0.f };
};

inline Rcs& rcs = Rcs::Get();
