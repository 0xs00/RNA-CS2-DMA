#pragma once
#include <string>

namespace Overviews
{
    struct Overview
    {
        const char* name;
        float pos_x;
        float pos_y;
        float scale;
        float lower_below;
    };

    inline const Overview* Find(const std::string& map)
    {
        static const Overview kOverviews[] = {
            { "ar_baggage", -1316.0f, 1288.0f, 2.539062f, -5.0f },
            { "ar_shoots", -1368.0f, 1952.0f, 2.6875f, 0.0f },
            { "cs_italy", -2647.0f, 2592.0f, 4.6f, 0.0f },
            { "cs_office", -1838.0f, 1858.0f, 4.1f, 0.0f },
            { "de_ancient", -2953.0f, 2164.0f, 5.0f, 0.0f },
            { "de_anubis", -2796.0f, 3328.0f, 5.22f, 0.0f },
            { "de_cache", -2000.0f, 3250.0f, 5.5f, 0.0f },
            { "de_cbble", -3615.0f, 2712.0f, 4.724792f, 0.0f },
            { "de_dust2", -2476.0f, 3239.0f, 4.4f, 0.0f },
            { "de_dust", -2850.0f, 4073.0f, 6.0f, 0.0f },
            { "de_inferno", -2087.0f, 3870.0f, 4.9f, 0.0f },
            { "de_mirage", -3230.0f, 1713.0f, 5.0f, 0.0f },
            { "de_nuke", -3453.0f, 2887.0f, 7.0f, -495.0f },
            { "de_overpass", -4831.0f, 1781.0f, 5.2f, 0.0f },
            { "de_train", -2308.0f, 2078.0f, 4.082077f, -50.0f },
            { "de_vertigo", -3168.0f, 1762.0f, 4.0f, 11700.0f },
            { "rush_001", 1744.0f, 7836.0f, 2.484375f, 0.0f },
            { "workshop_preview", -2071.0f, 711.0f, 1.699219f, 0.0f },
        };
        for (const Overview& o : kOverviews)
            if (map.rfind(o.name, 0) == 0)
                return &o;
        return nullptr;
    }

    inline float Scale(const std::string& map)
    {
        const Overview* o = Find(map);
        return o ? o->scale : 5.0f;
    }
}
