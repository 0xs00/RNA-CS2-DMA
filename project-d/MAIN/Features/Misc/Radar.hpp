#pragma once

class Radar
{
public:
    void Update(ImDrawList* drawList);
    static const char* Status();
    static void Shutdown();

    static Radar& Get()
    {
        static Radar instance;
        return instance;
    }

};

inline Radar& radar = Radar::Get();
