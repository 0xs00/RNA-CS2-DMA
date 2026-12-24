#pragma once

#include "ABCurves/include/abc_online.h"
#include <cstdint>
#include <cstring>
#include <cmath>
#include <random>
#include <vector>
#include <string>
#include <fstream>
#include <mutex>

class AimbotCurves
{
public:
    bool Init(const std::string& modelPath)
    {
        std::ifstream file(modelPath, std::ios::binary | std::ios::ate);
        if (!file.is_open())
            return false;

        auto size = file.tellg();
        if (size != ABC_ONLINE_BLOB_BYTES)
            return false;

        m_Blob.resize(static_cast<size_t>(size));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(m_Blob.data()), size);
        file.close();

        int status = abc_online_model_init(&m_Model, m_Blob.data(), m_Blob.size());
        if (status != ABC_FIXED_OK)
            return false;

        BuildSyntheticProfile();
        m_Initialized = true;
        return true;
    }

    bool IsReady() const { return m_Initialized && m_ProfileReady; }

    void BeginEvent(uint64_t seed)
    {
        std::lock_guard lock(m_Mutex);
        m_Event = m_Profile;
        abc_online_begin(&m_Event, seed);
        m_EventActive = true;
    }

    void EndEvent()
    {
        std::lock_guard lock(m_Mutex);
        m_EventActive = false;
    }

    bool IsEventActive() const { return m_EventActive; }

    bool Step(double smoothDx, double smoothDy, int16_t& outDx, int16_t& outDy)
    {
        std::lock_guard lock(m_Mutex);
        if (!m_EventActive)
            return false;

        int32_t sdx = static_cast<int32_t>(smoothDx * 65536.0);
        int32_t sdy = static_cast<int32_t>(smoothDy * 65536.0);

        abc_fixed_report_t report{};
        int status = abc_online_step(&m_Event, sdx, sdy, &report);
        if (status != ABC_FIXED_OK)
        {
            m_EventActive = false;
            return false;
        }

        outDx = report.dx;
        outDy = report.dy;
        return true;
    }

    void ObserveRealMouse(int16_t dx, int16_t dy)
    {
        std::lock_guard lock(m_Mutex);
        if (!m_Initialized || m_ProfileReady)
            return;

        if (m_ObserveCount == 0)
            abc_online_reset(&m_Profile, &m_Model);

        if (m_ObserveCount < 256)
        {
            abc_online_observe_raw(&m_Profile, dx, dy);
            m_ObserveCount++;
            if (m_ObserveCount == 256)
                m_ProfileReady = true;
        }
    }

private:
    void BuildSyntheticProfile()
    {
        abc_online_reset(&m_Profile, &m_Model);

        std::mt19937 rng(42);
        std::normal_distribution<double> noise(0.0, 1.5);
        std::uniform_real_distribution<double> burst(0.0, 1.0);

        double vx = 0.0, vy = 0.0;
        for (int i = 0; i < 256; i++)
        {
            if (burst(rng) < 0.08)
            {
                vx = noise(rng) * 3.0;
                vy = noise(rng) * 3.0;
            }

            vx = vx * 0.7 + noise(rng) * 0.3;
            vy = vy * 0.7 + noise(rng) * 0.3;

            int16_t dx = static_cast<int16_t>(std::clamp(std::round(vx), -127.0, 127.0));
            int16_t dy = static_cast<int16_t>(std::clamp(std::round(vy), -127.0, 127.0));

            abc_online_observe_raw(&m_Profile, dx, dy);
        }

        m_ProfileReady = true;
        m_ObserveCount = 256;
    }

    std::vector<uint8_t> m_Blob;
    abc_online_model_t m_Model{};
    abc_online_renderer_t m_Profile{};
    abc_online_renderer_t m_Event{};
    std::mutex m_Mutex;
    bool m_Initialized = false;
    bool m_ProfileReady = false;
    bool m_EventActive = false;
    int m_ObserveCount = 0;
};
