#pragma once

class SpectatorList
{
public:
    void Update(ImDrawList* drawList);

    static SpectatorList& Get()
    {
        static SpectatorList instance;
        return instance;
    }

    bool dragging = false;
    ImVec2 dragDelta{};
};

inline SpectatorList& spectatorList = SpectatorList::Get();
