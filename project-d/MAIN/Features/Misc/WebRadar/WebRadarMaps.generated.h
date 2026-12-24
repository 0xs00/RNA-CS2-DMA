#pragma once
#include <cstdint>

namespace WebRadarMaps
{
    struct Entry { const char* name; uint16_t id; };
    inline constexpr Entry kMaps[] = {
        { "ar_baggage", 200 },
        { "ar_baggage_lower", 201 },
        { "ar_shoots", 202 },
        { "ar_shoots_night", 203 },
        { "cs_italy", 204 },
        { "cs_office", 205 },
        { "de_ancient", 206 },
        { "de_ancient_night", 207 },
        { "de_ancient_v1", 208 },
        { "de_anubis", 209 },
        { "de_cache", 210 },
        { "de_dust2", 211 },
        { "de_inferno", 212 },
        { "de_mirage", 213 },
        { "de_nuke", 214 },
        { "de_nuke_lower", 215 },
        { "de_overpass", 216 },
        { "de_train", 217 },
        { "de_train_lower", 218 },
        { "de_vertigo", 219 },
        { "de_vertigo_lower", 220 },
        { "rush_001", 221 },
        { "workshop_preview", 222 },
        { "de_cbble", 223 },
    };
}
