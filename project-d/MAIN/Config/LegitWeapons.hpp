#pragma once

namespace LegitWeapons
{
    enum Group { Pistol, Smg, Shotgun, Rifle, Lmg, Sniper, GroupCount };

    struct Info
    {
        int def;
        const char* key;
        const char* name;
        int group;
    };

    inline constexpr Info kList[] = {
        { 4,  "glock",          "Glock-18",      Pistol },
        { 32, "hkp2000",        "P2000",         Pistol },
        { 61, "usp_silencer",   "USP-S",         Pistol },
        { 2,  "elite",          "Dual Berettas", Pistol },
        { 36, "p250",           "P250",          Pistol },
        { 3,  "fiveseven",      "Five-SeveN",    Pistol },
        { 30, "tec9",           "Tec-9",         Pistol },
        { 63, "cz75a",          "CZ75-Auto",     Pistol },
        { 1,  "deagle",         "Desert Eagle",  Pistol },
        { 64, "revolver",       "R8 Revolver",   Pistol },

        { 17, "mac10",          "MAC-10",        Smg },
        { 34, "mp9",            "MP9",           Smg },
        { 33, "mp7",            "MP7",           Smg },
        { 23, "mp5sd",          "MP5-SD",        Smg },
        { 24, "ump45",          "UMP-45",        Smg },
        { 19, "p90",            "P90",           Smg },
        { 26, "bizon",          "PP-Bizon",      Smg },

        { 35, "nova",           "Nova",          Shotgun },
        { 25, "xm1014",         "XM1014",        Shotgun },
        { 29, "sawedoff",       "Sawed-Off",     Shotgun },
        { 27, "mag7",           "MAG-7",         Shotgun },

        { 13, "galilar",        "Galil AR",      Rifle },
        { 10, "famas",          "FAMAS",         Rifle },
        { 7,  "ak47",           "AK-47",         Rifle },
        { 16, "m4a1",           "M4A4",          Rifle },
        { 60, "m4a1_silencer",  "M4A1-S",        Rifle },
        { 39, "sg556",          "SG 553",        Rifle },
        { 8,  "aug",            "AUG",           Rifle },

        { 14, "m249",           "M249",          Lmg },
        { 28, "negev",          "Negev",         Lmg },

        { 40, "ssg08",          "SSG 08",        Sniper },
        { 9,  "awp",            "AWP",           Sniper },
        { 11, "g3sg1",          "G3SG1",         Sniper },
        { 38, "scar20",         "SCAR-20",       Sniper },
    };
    inline constexpr int kCount = static_cast<int>(sizeof(kList) / sizeof(kList[0]));
    inline constexpr int kIconResourceBase = 310;

    inline constexpr const char* kGroupNames[GroupCount] = {
        "Pistols", "SMGs", "Shotguns", "Rifles", "Machine guns", "Snipers"
    };
    inline constexpr int kGroupIcon[GroupCount] = { 8 , 10 , 17 , 23 , 28 , 31 };

    inline int IndexOf(int def)
    {
        for (int i = 0; i < kCount; ++i)
            if (kList[i].def == def)
                return i;
        return -1;
    }
}
