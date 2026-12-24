#pragma once

class BombTimer
{
public:
    void Update(ImDrawList* drawList);

    static BombTimer& Get()
    {
        static BombTimer instance;
        return instance;
    }

    bool dragging = false;
    ImVec2 dragDelta{};
};

inline BombTimer& bombTimer = BombTimer::Get();
