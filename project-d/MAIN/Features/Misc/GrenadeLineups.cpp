#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "GrenadeLineups.hpp"
#include "LineupAim.hpp"
#include "UtilityTrajectory.hpp"
#include "lineups/default_lineups.h"
#include <Menu/Theme.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace
{
    constexpr uint64_t kStaleMs = 500;
    constexpr const char* kDefaultsMarker = "# defaults v";
    constexpr const char* kLineupsPath = "configs/lineups.txt";

    enum GrenadeDef : int { kFlash = 43, kHe = 44, kSmoke = 45, kMolotov = 46, kDecoy = 47, kIncendiary = 48 };
    inline bool IsGrenade(int d) { return d >= kFlash && d <= kIncendiary; }

    struct Lineup
    {
        uint32_t id = 0;
        std::string map;
        std::string name;
        int type = 0;
        Vector3 pos{};
        float pitch = 0.f;
        float yaw = 0.f;
        float strength = 1.f;
        bool jump = false;
        bool crouch = false;
        float eyeHeight = 64.f;
        bool enabled = true;
        std::string note;
    };

    struct State
    {
        uint64_t capturedMs = 0;
        std::string map;
        bool alive = false;
        bool crouch = false;
        bool exactAim = false;
        Vector3 origin{};
        Vector3 eye{};
        float pitch = 0.f;
        float yaw = 0.f;
        int held = 0;
        TrajectoryPhysics::Vec velocity{};
        TrajectoryPhysics::Vec center{};
        bool stashUsed = false;
        float throwStrength = 1.f;
        bool throwing = false;
        bool trajectoryValid = false;
        UtilityTrajectory::Sample diagnostics;
    };

    std::mutex g_stateMutex;
    std::shared_ptr<const State> g_state;

    std::mutex g_lineupsMutex;
    std::vector<Lineup> g_lineups;
    bool g_loaded = false;
    uint32_t g_nextId = 1;

    std::mutex g_toastMutex;
    char g_toast[96] = "";
    uint64_t g_toastMs = 0;

    thread_local int g_cachedMapOff = -1;

    float AngleDiff(float a, float b)
    {
        float d = std::fmod(a - b + 540.f, 360.f) - 180.f;
        return std::fabs(d);
    }

    void Toast(const char* text)
    {
        std::lock_guard lock(g_toastMutex);
        std::snprintf(g_toast, sizeof(g_toast), "%s", text);
        g_toastMs = GetTickCount64();
    }

    std::string LineupMap(const std::string& map)
    {
        static const std::pair<const char*, const char*> kAliases[] = {
            { "mirage_utility",   "de_mirage"   },
            { "vertigo_utility",  "de_vertigo"  },
            { "inferno_utility",  "de_inferno"  },
            { "nuke_utility",     "de_nuke"     },
            { "ancient_utility",  "de_ancient"  },
            { "dust2_utility",    "de_dust2"    },
            { "anubis_utility",   "de_anubis"   },
            { "utility_overpass", "de_overpass" },
            { "utility_train",    "de_train"    },
        };
        for (const auto& [workshop, official] : kAliases)
            if (map == workshop) return official;
        return map;
    }

    bool ParseLineup(const char* text, Lineup& l)
    {
        std::string fields[14];
        int count = 0;
        for (const char* p = text; *p && *p != '\r' && *p != '\n'; ++p)
        {
            if (*p == '|' && count < 13)
                ++count;
            else
                fields[count] += *p;
        }
        ++count;
        if (count < 11 || fields[0].empty() || fields[0][0] == '#')
            return false;
        l.map = LineupMap(fields[0]);
        l.name = fields[1];
        l.type = std::atoi(fields[2].c_str());
        l.pos = { (float)std::atof(fields[3].c_str()), (float)std::atof(fields[4].c_str()), (float)std::atof(fields[5].c_str()) };
        l.pitch = (float)std::atof(fields[6].c_str());
        l.yaw = (float)std::atof(fields[7].c_str());
        l.strength = (float)std::atof(fields[8].c_str());
        l.jump = std::atoi(fields[9].c_str()) != 0;
        l.crouch = std::atoi(fields[10].c_str()) != 0;
        l.eyeHeight = l.crouch ? 46.f : 64.f;
        if (count >= 14)
        {
            const float saved = std::strtof(fields[13].c_str(), nullptr);
            if (std::isfinite(saved) && saved >= 20.f && saved <= 80.f) l.eyeHeight = saved;
        }
        l.enabled = count < 12 || std::atoi(fields[11].c_str()) != 0;
        l.note = count >= 13 ? fields[12] : std::string();
        return true;
    }

    bool SaveLineupsLocked()
    {
        std::error_code ec;
        std::filesystem::create_directories("configs", ec);
        if (ec) return false;
        constexpr const char* temporary = "configs/lineups.txt.tmp";
        FILE* file = nullptr;
        if (fopen_s(&file, temporary, "wb") != 0 || !file)
            return false;
        std::fputs("# RNA grenade lineups: map|name|type|x|y|z|pitch|yaw|strength|jump|crouch|enabled|note|eyeHeight\n", file);
        for (const Lineup& l : g_lineups)
            std::fprintf(file, "%s|%s|%d|%.3f|%.3f|%.3f|%.3f|%.3f|%.2f|%d|%d|%d|%s|%.3f\n",
                         l.map.c_str(), l.name.c_str(), l.type, l.pos.x, l.pos.y, l.pos.z,
                         l.pitch, l.yaw, l.strength, l.jump ? 1 : 0, l.crouch ? 1 : 0, l.enabled ? 1 : 0, l.note.c_str(), l.eyeHeight);
        const bool written = std::ferror(file) == 0;
        const bool closed = std::fclose(file) == 0;
        if (written && closed && MoveFileExA(temporary, kLineupsPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileA(temporary);
        return false;
    }

    void LoadLineupsLocked()
    {
        if (g_loaded)
            return;
        g_loaded = true;
        bool legacyDefaults = false;
        FILE* file = nullptr;
        if (fopen_s(&file, kLineupsPath, "rb") == 0 && file)
        {
            char line[1024];
            const size_t prefix = std::strlen(kDefaultsMarker);
            while (std::fgets(line, sizeof(line), file))
            {
                if (std::strncmp(line, kDefaultsMarker, prefix) == 0)
                    legacyDefaults = true;
                Lineup l;
                if (!ParseLineup(line, l))
                    continue;
                l.id = g_nextId++;
                g_lineups.push_back(l);
            }
            std::fclose(file);
        }
        if (legacyDefaults)
        {
            const auto before = g_lineups.size();
            for (const char* line : DefaultLineups::kLines)
            {
                Lineup d;
                if (!ParseLineup(line, d)) continue;
                std::erase_if(g_lineups, [&](const Lineup& l) {
                    return l.map == d.map && l.name == d.name && l.type == d.type &&
                        l.pos.x == d.pos.x && l.pos.y == d.pos.y && l.pos.z == d.pos.z &&
                        l.pitch == d.pitch && l.yaw == d.yaw && l.strength == d.strength &&
                        l.jump == d.jump && l.crouch == d.crouch && l.note == d.note;
                });
            }
            LOG_INFO("Skipped {} legacy built-in lineups; {} custom lineups loaded",
                     before - g_lineups.size(), g_lineups.size());
        }
    }

    inline bool ValidPtr(uint64_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFull; }

    std::string ReadMap(uint64_t client, ScatterReads::ReadOnlyScatter& read)
    {
        const uint64_t globals = read.Read<uint64_t>(client + off::dwGlobalVars);
        if (!ValidPtr(globals))
            return {};

        auto validateName = [](const char* buf) -> std::string
        {
            if (!buf) return {};
            std::string s = buf;
            if (s.size() < 3 || s.size() > 60) return {};
            for (char ch : s)
            {
                if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
                      ch == '_' || ch == '/' || ch == '\\' || ch == '.' || ch == '-'))
                    return {};
            }
            const size_t slash = s.find_last_of("/\\");
            if (slash != std::string::npos) s = s.substr(slash + 1);
            const size_t dot = s.find('.');
            if (dot != std::string::npos) s = s.substr(0, dot);
            return s;
        };

        auto tryOff = [&](uint64_t fieldOff) -> std::string
        {
            char buf[128] = {};
            uint64_t ptr = 0;
            read.Read(globals + fieldOff, &ptr, sizeof(ptr));
            if (ValidPtr(ptr))
            {
                read.Read(ptr, buf, sizeof(buf));
                std::string s = validateName(buf);
                if (!s.empty()) return s;
            }
            read.Read(globals + fieldOff, buf, sizeof(buf));
            return validateName(buf);
        };

        if (g_cachedMapOff >= 0)
        {
            std::string s = tryOff(static_cast<uint64_t>(g_cachedMapOff));
            if (!s.empty()) return s;
        }
        for (uint64_t candidate : off::gv_map_candidates)
        {
            std::string s = tryOff(candidate);
            if (!s.empty())
            {
                g_cachedMapOff = static_cast<int>(candidate);
                LOG_INFO("GrenadeLineups: map offset locked at 0x{:X} -> \"{}\"", candidate, s);
                return s;
            }
        }
        return {};
    }

    State CaptureState(VMMDLL_SCATTER_HANDLE h, bool atSave = false)
    {
        thread_local ScatterReads::ReadOnlyScatter read;
        State s;
        s.capturedMs = GetTickCount64();
        const uint64_t client = Globals::ClientBase;
        if (!client)
            return s;
        s.diagnostics.captureStage = "local_controller";

        uint64_t localController = 0;
        float angles[3] = { 0, 0, 0 };
        mem.AddScatterReadRequest(h, client + off::dwLocalPlayerController, &localController);
        mem.AddScatterReadRequest(h, client + off::dwViewAngles, angles, sizeof(angles));
        mem.ExecuteReadScatter(h);
        if (!ValidPtr(localController))
            return s;
        s.pitch = angles[0];
        s.yaw = angles[1];
        s.map = ReadMap(client, read);
        s.diagnostics.captureStage = "pawn_handle";

        uint32_t pawnH = 0;
        uint64_t entityList = 0;
        ScatterReads::Request pawnRequests[] = {
            {localController + off::m_hPlayerPawn, &pawnH, sizeof(pawnH)},
            {client + off::dwEntityList, &entityList, sizeof(entityList)}
        };
        read.Batch(pawnRequests);
        if (!pawnH || pawnH == 0xFFFFFFFF)
            return s;
        s.diagnostics.captureStage = "pawn_resolution";
        if (!ValidPtr(entityList))
            return s;
        const uint64_t chunk = read.Read<uint64_t>(entityList + off::EntityChunks + 8 * ((pawnH & 0x7FFF) >> 9));
        if (!ValidPtr(chunk))
            return s;
        const uint64_t pawn = read.Read<uint64_t>(chunk + off::IdentityStride * (pawnH & 0x1FF));
        if (!ValidPtr(pawn))
            return s;

        s.diagnostics.captureStage = "pawn_health_scene";
        int health = 0;
        uint64_t scene = 0;
        uint32_t flags = 0;
        Vector3 viewOffset{};
        uint64_t weaponSvc = 0;
        mem.AddScatterReadRequest(h, pawn + off::m_iHealth, &health);
        mem.AddScatterReadRequest(h, pawn + off::m_pGameSceneNode, &scene);
        mem.AddScatterReadRequest(h, pawn + off::m_fFlags, &flags);
        mem.AddScatterReadRequest(h, pawn + off::m_vecViewOffset, &viewOffset);
        mem.AddScatterReadRequest(h, pawn + off::m_pWeaponServices, &weaponSvc);
        mem.ExecuteReadScatter(h);
        s.diagnostics.health = health;
        if (health <= 0 || !ValidPtr(scene))
            return s;

        Vector3 origin{};
        s.diagnostics.captureStage = "pawn_origin";
        if (atSave) {
            Matrix camera{};
            DWORD originBytes = 0, cameraBytes = 0, flagBytes = 0, eyeBytes = 0;
            const bool prepared =
                VMMDLL_Scatter_PrepareEx(h, scene + off::m_vecAbsOrigin, sizeof(origin), reinterpret_cast<PBYTE>(&origin), &originBytes) &&
                VMMDLL_Scatter_PrepareEx(h, client + off::dwViewMatrix, sizeof(camera), reinterpret_cast<PBYTE>(&camera), &cameraBytes) &&
                VMMDLL_Scatter_PrepareEx(h, pawn + off::m_fFlags, sizeof(flags), reinterpret_cast<PBYTE>(&flags), &flagBytes) &&
                VMMDLL_Scatter_PrepareEx(h, pawn + off::m_vecViewOffset, sizeof(viewOffset), reinterpret_cast<PBYTE>(&viewOffset), &eyeBytes);
            mem.ExecuteReadScatter(h);
            if (!prepared || originBytes != sizeof(origin) || cameraBytes != sizeof(camera) || flagBytes != sizeof(flags) || eyeBytes != sizeof(viewOffset)) return s;
            s.exactAim = LineupAim::FromCamera(camera, s.pitch, s.yaw);
            if (!s.exactAim) return s;
        } else if (!read.Read(scene + off::m_vecAbsOrigin, &origin, sizeof(origin))) return s;
        if (origin.Zero() || !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z))
            return s;
        s.alive = true;
        s.origin = origin;
        const bool ducking = (flags & 2u) != 0;
        s.crouch = ducking;        if (!std::isfinite(viewOffset.x) || !std::isfinite(viewOffset.y) || !std::isfinite(viewOffset.z) ||
            viewOffset.z < 20.f || viewOffset.z > 80.f || std::fabs(viewOffset.x) > 5.f || std::fabs(viewOffset.y) > 5.f)
            viewOffset = { 0, 0, ducking ? 46.f : 64.f };
        s.eye = { origin.x + viewOffset.x, origin.y + viewOffset.y, origin.z + viewOffset.z };

        s.diagnostics.captureStage = "weapon_services";
        if (ValidPtr(weaponSvc))
        {
            s.diagnostics.captureStage = "weapon_handle";
            uint32_t weaponH = 0;
            read.Read(weaponSvc + off::m_hActiveWeapon, &weaponH, sizeof(weaponH));
            if (weaponH && weaponH != 0xFFFFFFFF)
            {
                s.diagnostics.captureStage = "weapon_resolution";
                const uint64_t wChunk = read.Read<uint64_t>(entityList + off::EntityChunks + 8 * ((weaponH & 0x7FFF) >> 9));
                if (ValidPtr(wChunk))
                {
                    const uint64_t weapon = read.Read<uint64_t>(wChunk + off::IdentityStride * (weaponH & 0x1FF));
                    if (ValidPtr(weapon))
                    {
                        s.diagnostics.captureStage = "weapon_definition";
                        uint16_t def = 0;
                        read.Read(weapon + off::m_AttributeManager + off::m_Item + off::m_iItemDefinitionIndex, &def, sizeof(def));
                        s.diagnostics.weaponDefinition = def;
                        if (IsGrenade(def)) {
                            s.held = def;
                            s.diagnostics.captureStage = "trajectory_disabled";
                            if (config.Misc.Trajectory.Enabled) {
                                bool pin = false; float strength = 1.f;
                                uint32_t left = 0, right = 0;
                                float stashTime = 0.f; bool stashed = false;
                                float stashAngles[3] = {};
                                TrajectoryPhysics::Vec stashEye{}, stashCenter{}, stashVelocity{};
                                uint64_t globals = 0;
                                ScatterReads::Request requests[] = {
                                    {pawn + off::m_vecAbsVelocity, &s.velocity, sizeof(s.velocity)},
                                    {weapon + off::m_bPinPulled, &pin, sizeof(pin)},
                                    {weapon + off::m_flThrowStrength, &strength, sizeof(strength)},
                                    {client + off::dwAttack, &left, sizeof(left)},
                                    {client + off::dwAttack2, &right, sizeof(right)},
                                    {pawn + off::m_grenadeParameterStashTime, &stashTime, sizeof(stashTime)},
                                    {pawn + off::m_bGrenadeParametersStashed, &stashed, sizeof(stashed)},
                                    {pawn + off::m_angStashedShootAngles, stashAngles, sizeof(stashAngles)},
                                    {pawn + off::m_vecStashedGrenadeThrowPosition, &stashEye, sizeof(stashEye)},
                                    {pawn + off::m_vecStashedGrenadeThrowPawnCenter, &stashCenter, sizeof(stashCenter)},
                                    {pawn + off::m_vecStashedVelocity, &stashVelocity, sizeof(stashVelocity)},
                                    {client + off::dwGlobalVars, &globals, sizeof(globals)}
                                };
                                read.Batch(requests);
                                s.center = { origin.x, origin.y, origin.z + (ducking ? 27.f : 36.f) };
                                bool stashOk = true;
                                for (size_t i = 5; i < std::size(requests); ++i) stashOk = stashOk && requests[i].success;
                                float curTime = 0.f;
                                if (!atSave && stashOk && stashed && ValidPtr(globals) &&
                                    read.Read(globals + off::gv_curtime, &curTime, sizeof(curTime)))
                                {
                                    const float age = curTime - stashTime;
                                    if (std::isfinite(age) && age > 0.f && age <= 0.2f &&
                                        TrajectoryPhysics::Valid(stashEye) && TrajectoryPhysics::Valid(stashVelocity) &&
                                        TrajectoryPhysics::Length(stashEye - TrajectoryPhysics::Vec{ s.eye.x, s.eye.y, s.eye.z }) < 256.f &&
                                        std::isfinite(stashAngles[0]) && std::isfinite(stashAngles[1]))
                                    {
                                        s.stashUsed = true;
                                        s.eye = { stashEye.x, stashEye.y, stashEye.z };
                                        s.velocity = stashVelocity;
                                        s.center = stashCenter;
                                        s.pitch = stashAngles[0];
                                        s.yaw = stashAngles[1];
                                    }
                                }
                                const bool velocityOk = requests[0].success, pinOk = requests[1].success,
                                    strengthOk = requests[2].success, leftOk = requests[3].success, rightOk = requests[4].success;
                                s.diagnostics.readsAttempted = 31;
                                s.diagnostics.readsSucceeded = (velocityOk?1u:0u)|(pinOk?2u:0u)|
                                    (strengthOk?4u:0u)|(leftOk?8u:0u)|(rightOk?16u:0u);
                                s.diagnostics.pinPulled = pin;
                                s.diagnostics.networkStrength = strength;
                                s.diagnostics.leftButton = left;
                                s.diagnostics.rightButton = right;
                                const bool l = (left & 1u) != 0, r = (right & 1u) != 0;
                                s.throwStrength = l || r ? (l && r ? .5f : l ? 1.f : 0.f) : strength;
                                s.throwing = pin || l || r;
                                s.trajectoryValid = velocityOk && pinOk && strengthOk && leftOk && rightOk &&
                                    std::isfinite(s.throwStrength) && s.throwStrength >= 0 && s.throwStrength <= 1;
                                s.diagnostics.captureStage = s.trajectoryValid ? "complete" : "grenade_read_invalid";
                            }
                        } else s.diagnostics.captureStage = "not_a_grenade";
                    }
                }
            }
        }

        return s;
    }

    void SaveAtPress()
    {
        auto handle = mem.CreateScatterHandle();
        if (!handle) { Toast("Lineup not saved: could not read the game"); return; }
        const State s = CaptureState(handle, true);
        mem.CloseScatterHandle(handle);
        if (!s.alive || !s.exactAim || s.map.empty() || !IsGrenade(s.held)) {
            Toast("Lineup not saved: hold a grenade and wait for valid game data");
            return;
        }
        Lineup l;
        l.map = LineupMap(s.map); l.type = s.held; l.pos = s.origin;
        l.pitch = s.pitch; l.yaw = s.yaw; l.crouch = s.crouch;
        l.eyeHeight = s.eye.z - s.origin.z;
        {
            std::lock_guard lock(g_lineupsMutex);
            LoadLineupsLocked();
            int count = 1;
            for (const auto& other : g_lineups) if (other.map == l.map && other.type == l.type) ++count;
            l.name = std::string(GrenadeLineups::TypeName(l.type)) + " " + std::to_string(count);
            l.id = g_nextId++;
            g_lineups.push_back(l);
            if (!SaveLineupsLocked()) {
                g_lineups.pop_back();
                Toast("Lineup not saved: could not write configs/lineups.txt");
                return;
            }
        }
        char text[96];
        std::snprintf(text, sizeof(text), "Lineup saved: %s (%s)", l.name.c_str(), l.map.c_str());
        Toast(text);
        LOG_INFO("Lineup captured on F5: map={} pos=({:.3f},{:.3f},{:.3f}) camera pitch={:.5f} yaw={:.5f}",
                 l.map, l.pos.x, l.pos.y, l.pos.z, l.pitch, l.yaw);
    }

    std::atomic<bool> g_run{ false };

    void CaptureThread()
    {
        UtilityTrajectory::StartDiagnostics();
        VMMDLL_SCATTER_HANDLE h = mem.CreateScatterHandle();
        if (!h)
        {
            LOG_ERROR("GrenadeLineups: failed to create scatter handle");
            UtilityTrajectory::Sample failed;
            failed.captureStage = "scatter_init_failed";
            UtilityTrajectory::Process(failed, config.Misc.Trajectory.Enabled);
            return;
        }
        LOG_INFO("GrenadeLineups: capture thread started");
        uint64_t last_log = 0;
        while (g_run.load())
        {
            if (Globals::ClientBase)
            {
                State s = CaptureState(h);
                {
                    std::lock_guard lock(g_stateMutex);
                    g_state = std::make_shared<const State>(s);
                }
                UtilityTrajectory::Sample trajectory = s.diagnostics;
                trajectory.capturedMs = s.capturedMs; trajectory.map = s.map;
                trajectory.alive = s.alive; trajectory.valid = s.trajectoryValid; trajectory.throwing = s.throwing;
                trajectory.input = {{s.eye.x,s.eye.y,s.eye.z},s.velocity,s.pitch,s.yaw,s.throwStrength,s.held,s.center};                UtilityTrajectory::Process(trajectory, config.Misc.Trajectory.Enabled);


            }
            else {
                UtilityTrajectory::Sample waiting;
                waiting.captureStage = "client_unavailable";
                UtilityTrajectory::Process(waiting, config.Misc.Trajectory.Enabled);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(33));
        }
        mem.CloseScatterHandle(h);
    }

    ImU32 TypeColor(int type, float alpha)
    {
        ImU32 c;
        switch (type)
        {
        case kSmoke: c = IM_COL32(200, 200, 210, 255); break;
        case kFlash: c = IM_COL32(250, 240, 140, 255); break;
        case kHe: c = IM_COL32(255, 110, 90, 255); break;
        case kMolotov: case kIncendiary: c = IM_COL32(255, 160, 60, 255); break;
        default: c = IM_COL32(142, 134, 246, 255); break;
        }
        return Theme::WithAlpha(c, alpha);
    }

    const char* TypeName(int t)
    {
        switch (t) {
        case kFlash: return "Flash";
        case kHe: return "HE";
        case kSmoke: return "Smoke";
        case kMolotov: return "Molotov";
        case kDecoy: return "Decoy";
        case kIncendiary: return "Incendiary";
        default: return "Grenade";
        }
    }

    void WorldRing(ImDrawList* dl, const Matrix& view, const Vector3& center, float radius, ImU32 color, float thickness)
    {
        constexpr int kSegments = 40;
        ImVec2 points[kSegments];
        for (int i = 0; i < kSegments; ++i)
        {
            const float a = i * 6.2831853f / kSegments;
            const Vector3 w{ center.x + std::cos(a) * radius, center.y + std::sin(a) * radius, center.z };
            Vector2 p;
            if (!sdk.WorldToScreen(w, p, view))
                return;
            points[i] = ImVec2(p.x, p.y);
        }
        dl->AddPolyline(points, kSegments, IM_COL32(0, 0, 0, 160), ImDrawFlags_Closed, thickness + 2.f);
        dl->AddPolyline(points, kSegments, color, ImDrawFlags_Closed, thickness);
    }
}

bool GrenadeLineups::Init()
{
    g_run = true;
    std::thread(CaptureThread).detach();
    return true;
}

std::string GrenadeLineups::CurrentMap()
{
    std::lock_guard lock(g_stateMutex);
    return g_state ? g_state->map : std::string();
}

std::string GrenadeLineups::CurrentLineupMap()
{
    return LineupMap(CurrentMap());
}

std::vector<GrenadeLineups::View> GrenadeLineups::ListForMap(const std::string& map)
{
    std::vector<View> out;
    std::lock_guard lock(g_lineupsMutex);
    LoadLineupsLocked();
    const std::string wanted = LineupMap(map);
    for (const Lineup& l : g_lineups)
    {
        if (l.map != wanted) continue;
        View v;
        v.id = l.id;
        v.map = l.map;
        v.name = l.name;
        v.type = l.type;
        v.strength = l.strength;
        v.jump = l.jump;
        v.crouch = l.crouch;
        v.enabled = l.enabled;
        v.note = l.note;
        out.push_back(std::move(v));
    }
    return out;
}

void GrenadeLineups::Remove(uint32_t id)
{
    std::lock_guard lock(g_lineupsMutex);
    LoadLineupsLocked();
    const auto before = g_lineups.size();
    g_lineups.erase(std::remove_if(g_lineups.begin(), g_lineups.end(),
                                   [id](const Lineup& l) { return l.id == id; }),
                    g_lineups.end());
    if (g_lineups.size() != before)
    {
        SaveLineupsLocked();
        LOG_INFO("lineup removed: id={}", id);
    }
}

void GrenadeLineups::Rename(uint32_t id, const std::string& name)
{
    std::string clean;
    for (char c : name)
        if (c != '|' && (unsigned char)c >= 0x20)
            clean += c;
    if (clean.empty()) return;
    std::lock_guard lock(g_lineupsMutex);
    LoadLineupsLocked();
    for (Lineup& l : g_lineups)
        if (l.id == id && l.name != clean)
        {
            l.name = clean;
            SaveLineupsLocked();
            LOG_INFO("lineup renamed: id={} -> {}", id, clean);
            return;
        }
}

void GrenadeLineups::SetEnabled(uint32_t id, bool enabled)
{
    std::lock_guard lock(g_lineupsMutex);
    LoadLineupsLocked();
    for (Lineup& l : g_lineups)
        if (l.id == id && l.enabled != enabled)
        {
            l.enabled = enabled;
            SaveLineupsLocked();
            return;
        }
}

bool GrenadeLineups::Edit(uint32_t id, const View& changes, std::string& error)
{
    error.clear();
    auto cleanText = [](const std::string& value) {
        std::string clean;
        for (unsigned char c : value)
            if (c >= 0x20 && c != 0x7f && c != '|') clean += static_cast<char>(c);
        const auto first = clean.find_first_not_of(' ');
        if (first == std::string::npos) return std::string();
        return clean.substr(first, clean.find_last_not_of(' ') - first + 1);
    };
    const auto name = cleanText(changes.name), note = cleanText(changes.note);
    if (name.empty() || name.size() > 95 || note.size() > 255) {
        error = name.empty() ? "Enter a name before saving." : "The name or description is too long.";
        return false;
    }
    std::lock_guard lock(g_lineupsMutex);
    LoadLineupsLocked();
    for (auto& lineup : g_lineups) if (lineup.id == id) {
        const Lineup previous = lineup;
        lineup.name = name; lineup.note = note;
        if (!SaveLineupsLocked()) {
            lineup = previous;
            error = "Could not save lineups. Check that the configs folder is writable.";
            return false;
        }
        return true;
    }
    error = "This lineup no longer exists.";
    return false;
}

const char* GrenadeLineups::TypeName(int t)
{
    switch (t) {
    case kFlash: return "Flash";
    case kHe: return "HE";
    case kSmoke: return "Smoke";
    case kMolotov: return "Molotov";
    case kDecoy: return "Decoy";
    case kIncendiary: return "Incendiary";
    default: return "Grenade";
    }
}

std::string GrenadeLineups::ThrowName(const View& l)
{
    return l.note;
}

static void DrawMarkerTag(ImDrawList* dl, ImVec2 dot, ImU32 dotColor, const char* title, const char* sub, float alpha)
{
    ImFont* bold = Theme::TitleFont();
    ImFont* medium = Theme::TextFont();
    const int a = static_cast<int>(255.f * std::clamp(alpha, 0.f, 1.f));
    dot = ImVec2(std::floor(dot.x) + 0.5f, std::floor(dot.y) + 0.5f);

    constexpr float titleSize = 11.5f, subSize = 10.5f;
    constexpr float dotR = 4.5f, gapBox = 7.f, lineGap = 1.f;
    const ImVec2 t = bold->CalcTextSizeA(titleSize, FLT_MAX, 0.f, title);
    const bool hasSub = sub && sub[0];
    const ImVec2 s = hasSub ? medium->CalcTextSizeA(subSize, FLT_MAX, 0.f, sub) : ImVec2(0.f, 0.f);
    const float textH = t.y + (hasSub ? s.y + lineGap : 0.f);

    const bool fuser = Globals::FuserMode;
    dl->AddCircleFilled(dot, dotR, fuser ? (dotColor | IM_COL32_A_MASK) : Theme::WithAlpha(dotColor, alpha), 20);

    const int ta = fuser ? 255 : a;
    const ImU32 outline = fuser ? IM_COL32(24, 24, 26, 255) : IM_COL32(0, 0, 0, a * 85 / 100);
    auto outlined = [&](ImFont* font, float size, ImVec2 pos, ImU32 color, const char* text) {
        for (const ImVec2 o : { ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1) })
            dl->AddText(font, size, ImVec2(pos.x + o.x, pos.y + o.y), outline, text);
        dl->AddText(font, size, pos, color, text);
    };
    const float textX = std::floor(dot.x + dotR + gapBox);
    const float textY = std::floor(dot.y - textH * 0.5f);
    outlined(bold, titleSize, ImVec2(textX, textY), IM_COL32(240, 240, 242, ta), title);
    if (hasSub)
        outlined(medium, subSize, ImVec2(textX, textY + t.y + lineGap), IM_COL32(205, 205, 210, ta), sub);
}

void GrenadeLineups::Update(ImDrawList* dl)
{
    const auto& cfg = config.Misc.Lineups;
    if (!cfg.Enabled)
        return;

    static bool savePrev = false;
    const bool saveNow = Input::Down(VK_F5);
    if (saveNow && !savePrev)
        SaveAtPress();
    savePrev = saveNow;

    std::shared_ptr<const State> s;
    {
        std::lock_guard lock(g_stateMutex);
        s = g_state;
    }

    if (!s || !s->alive || s->map.empty() || GetTickCount64() - s->capturedMs > kStaleMs)
    {
        goto drawToast;
    }

    {
        const auto frame = sdk.Latest();
        const Matrix& view = frame ? frame->viewMatrix : Globals::ViewMatrix;

        std::vector<Lineup> lineups;
        {
            std::lock_guard lock(g_lineupsMutex);
            LoadLineupsLocked();
            const std::string wanted = LineupMap(s->map);
            for (const Lineup& l : g_lineups)
                if (l.map == wanted)
                    lineups.push_back(l);
        }

        auto family =[](int t) { return t == kIncendiary ? kMolotov : t; };
        const ImGuiIO& io = ImGui::GetIO();

        for (const Lineup& l : lineups)
        {
            if (!l.enabled) continue;
            if (!s->held || (l.type && family(l.type) != family(s->held)))
                continue;
            const float dx = l.pos.x - s->origin.x, dy = l.pos.y - s->origin.y, dz = l.pos.z - s->origin.z;
            const float dist = std::sqrt(dx*dx + dy*dy + dz*dz);
            if (dist > cfg.Range)
                continue;
            const float dist2d = std::sqrt(dx*dx + dy*dy);
            const float fade = std::clamp(1.f - (dist - cfg.Range * 0.7f) / (cfg.Range * 0.3f), 0.25f, 1.f);
            const bool standing = dist2d < 4.f && std::fabs(dz) < 16.f;
            const bool stanceMatches = s->crouch == l.crouch;
            const ImU32 color = standing && stanceMatches ? IM_COL32(96, 214, 120, (int)(255 * fade)) : TypeColor(l.type, fade);

            WorldRing(dl, view, { l.pos.x, l.pos.y, l.pos.z + 1.f }, 10.f, color, 1.8f);

            Vector2 head;
            if (sdk.WorldToScreen({ l.pos.x, l.pos.y, l.pos.z + 18.f }, head, view))
            {
                char sub[80];
                std::snprintf(sub, sizeof(sub), "%s  %.0fm", TypeName(l.type), dist * 0.0254f);
                DrawMarkerTag(dl, ImVec2(head.x, head.y), color, l.name.c_str(), sub, fade);
            }

            if (dist2d > 48.f)
                continue;
            Vector2 aim;
            if (!LineupAim::ProjectAnchored(l.pitch, l.yaw, l.pos.x, l.pos.y, l.pos.z, l.eyeHeight,
                                           view, io.DisplaySize.x, io.DisplaySize.y, aim.x, aim.y))
                continue;
            float currentPitch = 0.f, currentYaw = 0.f;
            const bool aligned = LineupAim::FromCamera(view, currentPitch, currentYaw) &&
                AngleDiff(currentPitch, l.pitch) < 0.35f && AngleDiff(currentYaw, l.yaw) < 0.35f;
            const ImU32 aimColor = aligned && standing && stanceMatches ? IM_COL32(52, 214, 110, 255) : IM_COL32(232, 52, 62, 255);
            const char* howTo = !l.note.empty() ? l.note.c_str() : (l.crouch ? "Crouch" : "Stand");
            DrawMarkerTag(dl, ImVec2(aim.x, aim.y), aimColor, l.name.c_str(), howTo, 1.f);
        }
    }

drawToast:
    {
        char toast[96];
        uint64_t toastMs = 0;
        {
            std::lock_guard lock(g_toastMutex);
            std::snprintf(toast, sizeof(toast), "%s", g_toast);
            toastMs = g_toastMs;
        }
        if (toast[0] && toastMs)
        {
            const uint64_t age = GetTickCount64() - toastMs;
            if (age < 2500)
            {
                const ImGuiIO& io = ImGui::GetIO();
                const float alpha = age > 2000 ? 1.f - (age - 2000) / 500.f : 1.f;
                ImFont* bold = Theme::TitleFont();
                const ImVec2 size = bold->CalcTextSizeA(13.f, FLT_MAX, 0.f, toast);
                const ImVec2 min(std::floor((io.DisplaySize.x - size.x) * 0.5f) - 14.f, std::floor(io.DisplaySize.y * 0.18f));
                const ImVec2 max(min.x + size.x + 28.f, min.y + 30.f);
                const int a = (int)(255.f * alpha);
                dl->AddRectFilled(ImVec2(min.x + 3.f, min.y + 4.f), ImVec2(max.x + 3.f, max.y + 4.f), IM_COL32(0, 0, 0, a / 2), 3.f);
                dl->AddRectFilled(min, max, IM_COL32(14, 14, 14, a), 3.f);
                dl->AddRect(min, max, IM_COL32(27, 27, 29, a), 3.f);
                dl->AddRectFilled(ImVec2(min.x, min.y + 8.f), ImVec2(min.x + 2.f, max.y - 8.f), Theme::WithAlpha(IM_COL32(142, 134, 246, 255), alpha), 1.f);
                dl->AddText(bold, 13.f, ImVec2(min.x + 14.f, min.y + (30.f - size.y) * 0.5f), Theme::WithAlpha(IM_COL32(235, 235, 235, 255), alpha), toast);
            }
        }
    }
}
