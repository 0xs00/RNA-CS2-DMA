#pragma once

#include <string>
#include <vector>

class GrenadeLineups
{
public:
    struct View
    {
        uint32_t id = 0;
        std::string map;
        std::string name;
        int type = 0;
        float strength = 1.f;
        bool jump = false;
        bool crouch = false;
        bool enabled = true;
        std::string note;
    };

    bool Init();
    void Update(ImDrawList* drawList);

    std::string CurrentMap();
    std::string CurrentLineupMap();
    std::vector<View> ListForMap(const std::string& map);
    void Remove(uint32_t id);
    void Rename(uint32_t id, const std::string& name);
    bool Edit(uint32_t id, const View& changes, std::string& error);
    void SetEnabled(uint32_t id, bool enabled);
    static const char* TypeName(int type);
    static std::string ThrowName(const View& l);

    static GrenadeLineups& Get()
    {
        static GrenadeLineups instance;
        return instance;
    }
};

inline GrenadeLineups& grenadeLineups = GrenadeLineups::Get();
