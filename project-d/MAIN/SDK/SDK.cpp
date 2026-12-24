#include <Pch.hpp>
#include <SDK.hpp>
#include <Dma/ReadOnlyScatter.hpp>
#include "VisibilityCheck.hpp"

namespace {
    const std::filesystem::path& VisibilityCollisionFolder() {
        static const auto folder=[] {
            wchar_t path[32768]{};
            const DWORD n=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
            return n && n<std::size(path)?std::filesystem::path(path).parent_path()/"collision"/"visibility":std::filesystem::path{};
        }();
        return folder;
    }

    struct BoneMapEntry { std::shared_ptr<const BoneMap> map; uint64_t retryMs = 0; int good = 0, bad = 0; bool rejected = false; };
    thread_local std::unordered_map<uint64_t, BoneMapEntry> boneMapCache;

    void ReportBoneMap(uint64_t handle, bool plausible)
    {
        auto it = boneMapCache.find(handle);
        if (it == boneMapCache.end() || !it->second.map->byName || it->second.rejected) return;
        auto& e = it->second;
        (plausible ? e.good : e.bad)++;
        if (e.bad >= 10 && e.bad > e.good)
        {
            LOG_WARN("Bone map by name rejected for a model ({} broken poses): using fixed bone numbers", e.bad);
            e.map = BoneMaps::Default();
            e.rejected = true;
        }
    }

    std::shared_ptr<const BoneMap> ResolveBoneMap(ScatterReads::ReadOnlyScatter& read, uint64_t handle, uint64_t nowMs)
    {
        auto& cache = boneMapCache;
        if (!BoneMaps::ValidPtr(handle)) return BoneMaps::Default();
        if (auto it = cache.find(handle); it != cache.end() &&
            (it->second.rejected || it->second.map->byName || nowMs < it->second.retryMs))
            return it->second.map;
        if (cache.size() > 512) cache.clear();
        auto map = BoneMaps::ReadNames(read, handle);
        if (map)
        {
            const auto& s = map->slot;
            LOG_INFO("Bone map by name: head={} neck={} pelvis={} hips={}/{} knees={}/{} ankles={}/{}",
                     s[(int)BoneID::Head], s[(int)BoneID::Neck], s[(int)BoneID::Pelvis],
                     s[(int)BoneID::LeftHip], s[(int)BoneID::RightHip], s[(int)BoneID::LeftKnee], s[(int)BoneID::RightKnee],
                     s[(int)BoneID::LeftFootHeel], s[(int)BoneID::RightFootHeel]);
        }
        auto& entry = cache[handle];
        entry = {};
        entry.map = map ? map : BoneMaps::Default();
        entry.retryMs = nowMs + 5000;
        return entry.map;
    }

}

bool SDK::Init()
{
    Globals::Running = true;

    InitUpdateSdk();

    return true;
}

bool SDK::WorldToScreen(const Vector3& WorldPos, Vector2& ScreenPos, const Matrix& Matrix)
{
    float w = Matrix[3][0] * WorldPos.x + Matrix[3][1] * WorldPos.y + Matrix[3][2] * WorldPos.z + Matrix[3][3];

    if (w < 0.001f) {
        return false;
    }

    float inv_w = 1.0f / w;

    float ndc_x = (Matrix[0][0] * WorldPos.x + Matrix[0][1] * WorldPos.y + Matrix[0][2] * WorldPos.z + Matrix[0][3]) * inv_w;
    float ndc_y = (Matrix[1][0] * WorldPos.x + Matrix[1][1] * WorldPos.y + Matrix[1][2] * WorldPos.z + Matrix[1][3]) * inv_w;

    float halfW = ScreenCenter.x;
    float halfH = ScreenCenter.y;
    if (ImGui::GetCurrentContext())
    {
        const ImVec2 ds = ImGui::GetIO().DisplaySize;
        if (ds.x > 1.f && ds.y > 1.f)
        {
            halfW = ds.x * 0.5f;
            halfH = ds.y * 0.5f;
        }
    }

    ScreenPos.x = halfW + (ndc_x * halfW);
    ScreenPos.y = halfH - (ndc_y * halfH);
    return true;
}

void SDK::InitViewMatrixUpdate()
{
    std::thread([this]
    {
        ScatterReads::ReadOnlyScatter read;
        while (Globals::Running)
        {
            if (Globals::ClientBase)
            {
                auto next = std::make_shared<Matrix>();
                if (read.Read(Globals::ClientBase + off::dwViewMatrix, next.get(), sizeof(Matrix)))
                {
                    m_LatestViewMatrix.store(std::move(next));
                    m_LatestViewMatrixMs.store(SteadyMs());
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }).detach();
}

void SDK::InitBoneUpdate()
{
    std::thread([this]
    {
        struct Buffer
        {
            uint8_t bones[kMaxModelBones * off::BoneStride];
            Vector3 origin;
        };
        ScatterReads::ReadOnlyScatter read;
        std::vector<Buffer> buffers;
        std::vector<ScatterReads::Request> requests;
        std::vector<std::pair<size_t, size_t>> spans;
        while (Globals::Running)
        {
            const auto targets = m_BoneTargets.load();
            if (targets && !targets->empty())
            {
                buffers.resize(targets->size());
                requests.clear();
                spans.clear();
                for (size_t i = 0; i < targets->size(); ++i)
                {
                    const BoneTarget& t = (*targets)[i];
                    const BoneMap& map = t.map ? *t.map : *BoneMaps::Default();
                    const size_t first = requests.size();
                    for (const auto& run : map.runs)
                        requests.push_back({ t.boneArray + run.first * off::BoneStride,
                                             buffers[i].bones + run.first * off::BoneStride,
                                             static_cast<size_t>(run.count) * off::BoneStride });
                    requests.push_back({ t.scene + off::m_vecAbsOrigin, &buffers[i].origin, sizeof(Vector3) });
                    spans.push_back({ first, requests.size() - first });
                }
                read.Batch(requests);

                auto out = std::make_shared<FastBones>();
                out->capturedMs = GetTickCount64();
                out->players.reserve(targets->size());
                for (size_t i = 0; i < targets->size(); ++i)
                {
                    bool ok = true;
                    for (size_t r = spans[i].first; r < spans[i].first + spans[i].second; ++r)
                        ok = ok && requests[r].success;
                    if (!ok)
                        continue;
                    const BoneTarget& t = (*targets)[i];
                    FastBones::Entry e;
                    e.index = t.index;
                    e.origin = buffers[i].origin;
                    BoneMaps::CopyMapped(t.map ? *t.map : *BoneMaps::Default(), buffers[i].bones, off::BoneStride, e.bones);
                    out->players.push_back(e);
                }
                m_LatestBones.store(std::move(out));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }).detach();
}

void SDK::Publish(std::shared_ptr<SdkFrame> frame)
{
    Globals::ViewMatrix = frame->viewMatrix;

    const int state = !m_EntityList ? 0 : !frame->hasLocal ? 1 : 2;
    const int count = static_cast<int>(frame->players.size());
    if (state != m_LastState || (state == 2 && count != m_LastCount))
    {
        if (state == 0)      LOG_WARN("ESP: entity list not found (not in a match, or offsets outdated)");
        else if (state == 1) LOG_WARN("ESP: local player not found");
        else                 LOG_INFO("ESP: {} players", count);
        m_LastState = state;
        m_LastCount = count;
    }

    PublishSnapshot(std::move(frame));
}

static GameMode ResolveGameMode(uint64_t client, uint64_t rules, uint64_t nowMs)
{
    thread_local ScatterReads::ReadOnlyScatter read;
    thread_local uint64_t cachedRules = 0, checkedMs = 0;
    thread_local GameMode cached = GameMode::Unknown;
    if (!rules || !client)
        return GameMode::Unknown;
    if (rules == cachedRules && cached != GameMode::Unknown && nowMs - checkedMs < 2000)
        return cached;

    auto valid = [](uint64_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFF; };
    GameMode mode = GameMode::Unknown;
    const uint64_t vtable = read.Read<uint64_t>(rules);
    const uint64_t locator = valid(vtable) ? read.Read<uint64_t>(vtable - 8) : 0;
    if (valid(locator))
    {
        struct { uint32_t signature, offset, cdOffset, typeDescriptor; } col{};
        char name[72]{};
        if (read.Read(locator, &col, sizeof(col)) && col.signature == 1 && col.typeDescriptor &&
            read.Read(client + col.typeDescriptor + 0x10, name, sizeof(name) - 1))
        {
            name[sizeof(name) - 1] = 0;
            if (std::strstr(name, "CCSGameModeRules_Deathmatch")) mode = GameMode::Deathmatch;
            else if (std::strstr(name, "CCSGameModeRules_ArmsRace")) mode = GameMode::ArmsRace;
            else if (std::strstr(name, "CCSGameModeRules_Noop")) mode = GameMode::Classic;
        }
    }
    if (mode != cached || rules != cachedRules)
        LOG_INFO("Game mode: {}", GameModeName(mode));
    cachedRules = rules;
    cached = mode;
    checkedMs = nowMs;
    return mode;
}

static void ReadGameSettings(uint64_t client, uint64_t nowMs)
{
    thread_local ScatterReads::ReadOnlyScatter read;
    thread_local uint64_t nextMs = 0, engine = 0, nextEngineTry = 0;
    if (!client || nowMs < nextMs) return;
    nextMs = nowMs + 1000;
    if (!engine && nowMs >= nextEngineTry)
    {
        engine = mem.GetBaseDaddy("engine2.dll");
        nextEngineTry = nowMs + 5000;
    }

    uint64_t sensObject = 0;
    int32_t width = 0, height = 0;
    ScatterReads::Request reqs[3] = {
        { client + off::dwSensitivity, &sensObject, sizeof(sensObject) },
        { engine + off::dwWindowWidth, &width, sizeof(width) },
        { engine + off::dwWindowHeight, &height, sizeof(height) },
    };
    read.Batch(std::span<ScatterReads::Request>(reqs, engine ? 3 : 1));

    float sens = 0.f;
    const bool objectOk = reqs[0].success && sensObject > 0x10000 && sensObject < 0x7FFFFFFFFFFF;
    if (!objectOk || !read.Read(sensObject + off::dwSensitivity_sensitivity, &sens, sizeof(sens)) ||
        !std::isfinite(sens) || sens < 0.01f || sens > 20.f)
        sens = 0.f;
    const bool sizeOk = engine && reqs[1].success && reqs[2].success &&
                        width >= 320 && width <= 16384 && height >= 200 && height <= 16384;

    bool changed = false;
    if (sens > 0.f && std::fabs(Globals::GameSensitivity.exchange(sens) - sens) > 1e-4f) changed = true;
    if (sizeOk)
    {
        if (Globals::GameWidth.exchange(width) != width) changed = true;
        if (Globals::GameHeight.exchange(height) != height) changed = true;
    }
    if (changed)
        LOG_INFO("Game settings: sensitivity {} | window {}x{}", Globals::GameSensitivity.load(),
                 Globals::GameWidth.load(), Globals::GameHeight.load());
}

void SDK::UpdateFrame(VMMDLL_SCATTER_HANDLE handle)
{
    constexpr int kMaxPlayers = 64;
    const uint64_t client = Globals::ClientBase;

    auto frame = std::make_shared<SdkFrame>();
    frame->capturedMs = GetTickCount64();

    auto valid = [](uint64_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFF; };

    if (!m_EntityList || !m_Chunks[0] || frame->capturedMs - m_LastListRefresh > 1000)
    {
        thread_local ScatterReads::ReadOnlyScatter read;
        m_EntityList = read.Read<uint64_t>(client + off::dwEntityList);
        memset(m_Chunks, 0, sizeof(m_Chunks));
        if (valid(m_EntityList))
            read.Read(m_EntityList + off::EntityChunks, m_Chunks, sizeof(m_Chunks));
        m_LastListRefresh = frame->capturedMs;
    }

    if (!valid(m_EntityList) || !valid(m_Chunks[0]))
    {
        m_EntityList = 0;
        Publish(frame);
        return;
    }

    uint64_t localController = 0;
    uint64_t gameRulesPtr = 0;
    uint64_t plantedC4Ptr = 0;
    uint64_t globalVarsPtr = 0;
    static uint8_t identities[(kMaxPlayers + 1) * off::IdentityStride];
    memset(identities, 0, sizeof(identities));
    float viewAngles[3] = { 0, 0, 0 };
    mem.AddScatterReadRequest(handle, client + off::dwLocalPlayerController, &localController);
    mem.AddScatterReadRequest(handle, client + off::dwGameRules, &gameRulesPtr);
    if constexpr (off::dwPlantedC4 != 0)
        mem.AddScatterReadRequest(handle, client + off::dwPlantedC4, &plantedC4Ptr);
    mem.AddScatterReadRequest(handle, client + off::dwGlobalVars, &globalVarsPtr);
    mem.AddScatterReadRequest(handle, client + off::dwViewAngles, viewAngles, sizeof(viewAngles));
    mem.AddScatterReadRequest(handle, m_Chunks[0], identities, sizeof(identities));
    mem.ExecuteReadScatter(handle);
    frame->localPitch = viewAngles[0];
    frame->localYaw = viewAngles[1];

    uint64_t controllers[kMaxPlayers + 1]{};
    for (int i = 1; i <= kMaxPlayers; ++i)
        controllers[i] = *reinterpret_cast<uint64_t*>(identities + i * off::IdentityStride);

    uint64_t moneyServices[kMaxPlayers + 1]{};
    uint32_t pawnHandles[kMaxPlayers + 1]{};
    uint32_t observerPawnHandles[kMaxPlayers + 1]{};
    uint8_t pawnAlive[kMaxPlayers + 1]{};
    static char names[kMaxPlayers + 1][128];
    memset(names, 0, sizeof(names));
    bool any = false;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (!valid(controllers[i]))
            continue;
        mem.AddScatterReadRequest(handle, controllers[i] + off::m_pInGameMoneyServices, &moneyServices[i]);
        mem.AddScatterReadRequest(handle, controllers[i] + off::m_hPlayerPawn, &pawnHandles[i]);
        mem.AddScatterReadRequest(handle, controllers[i] + off::m_hObserverPawn, &observerPawnHandles[i]);
        mem.AddScatterReadRequest(handle, controllers[i] + off::m_bPawnIsAlive, &pawnAlive[i]);
        mem.AddScatterReadRequest(handle, controllers[i] + off::m_iszPlayerName, names[i], sizeof(names[i]));
        any = true;
    }
    if (!any)
    {
        Publish(frame);
        return;
    }
    mem.ExecuteReadScatter(handle);

    uint64_t pawns[kMaxPlayers + 1]{};
    uint64_t observerPawns[kMaxPlayers + 1]{};
    uint8_t bombPlanted = 0;
    uint64_t modeRulesPtr = 0;
    any = false;
    auto resolveHandle = [&](uint32_t h) -> uint64_t
    {
        if (!h || h == 0xFFFFFFFF)
            return 0;
        const uint64_t chunk = m_Chunks[(h & 0x7FFF) >> 9];
        if (!valid(chunk))
            return 0;
        return chunk + off::IdentityStride * (h & 0x1FF);
    };
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (uint64_t addr = resolveHandle(pawnHandles[i])) {
            mem.AddScatterReadRequest(handle, addr, &pawns[i]);
            any = true;
        }
        if (uint64_t addr = resolveHandle(observerPawnHandles[i])) {
            mem.AddScatterReadRequest(handle, addr, &observerPawns[i]);
            any = true;
        }
    }
    if (valid(gameRulesPtr))
    {
        mem.AddScatterReadRequest(handle, gameRulesPtr + off::m_bBombPlanted, &bombPlanted);
        mem.AddScatterReadRequest(handle, gameRulesPtr + off::m_pGameModeRules, &modeRulesPtr);
    }
    if (any || valid(gameRulesPtr))
        mem.ExecuteReadScatter(handle);
    frame->gameMode = ResolveGameMode(client, valid(modeRulesPtr) ? modeRulesPtr : 0, frame->capturedMs);
    frame->teammatesAreEnemies = frame->gameMode == GameMode::Deathmatch;
    ReadGameSettings(client, frame->capturedMs);
    if (!any)
    {
        Publish(frame);
        return;
    }

    struct Raw
    {
        int armor = 0, money = 0;
        float eyeAngles[3]{};
        uint64_t itemServices = 0;
        uint8_t helmet = 0, defuser = 0;
        int health = 0;
        uint8_t team = 0;
        uint64_t scene = 0;
        Vector3 origin{};
        uint8_t dormant = 0;
        uint64_t boneArray = 0;
        uint64_t modelHandle = 0;
        uint64_t observerSvc = 0;
        uint64_t weaponSvc = 0;
        uint32_t weaponHandle = 0;
        uint64_t weaponPtr = 0;
        Vector3 velocity{};
        uint32_t flags = 0;
        float flashAlpha = 0.f, flashEnd = 0.f;
        uint8_t scoped = 0;
    };
    Raw raw[kMaxPlayers + 1]{};
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (valid(pawns[i]))
        {
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_ArmorValue, &raw[i].armor);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_angEyeAngles, raw[i].eyeAngles, sizeof(raw[i].eyeAngles));
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_pItemServices, &raw[i].itemServices);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_iHealth, &raw[i].health);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_iTeamNum, &raw[i].team);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_pGameSceneNode, &raw[i].scene);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_pWeaponServices, &raw[i].weaponSvc);
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_vecAbsVelocity, &raw[i].velocity, sizeof(raw[i].velocity));
            mem.AddScatterReadRequest(handle, pawns[i] + off::m_fFlags, &raw[i].flags);
            if (controllers[i] && controllers[i] == localController)
            {
                mem.AddScatterReadRequest(handle, pawns[i] + off::m_flFlashOverlayAlpha, &raw[i].flashAlpha);
                mem.AddScatterReadRequest(handle, pawns[i] + off::m_flFlashBangTime, &raw[i].flashEnd);
                mem.AddScatterReadRequest(handle, pawns[i] + off::m_bIsScoped, &raw[i].scoped);
            }
        }
        const uint64_t specPawn = valid(observerPawns[i]) ? observerPawns[i] : pawns[i];
        if (valid(specPawn))
            mem.AddScatterReadRequest(handle, specPawn + off::m_pObserverServices, &raw[i].observerSvc);
    }
    mem.ExecuteReadScatter(handle);

    uint8_t observerMode[kMaxPlayers + 1]{};
    uint32_t observerTarget[kMaxPlayers + 1]{};
    uint64_t c4Scene = 0;
    int localIndex = -1;
    any = false;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (controllers[i] && controllers[i] == localController)
            localIndex = i;
        if (valid(moneyServices[i]))
        {
            mem.AddScatterReadRequest(handle, moneyServices[i] + off::m_iAccount, &raw[i].money);
            any = true;
        }
        if (valid(raw[i].itemServices))
        {
            mem.AddScatterReadRequest(handle, raw[i].itemServices + off::m_bHasHelmet, &raw[i].helmet);
            mem.AddScatterReadRequest(handle, raw[i].itemServices + off::m_bHasDefuser, &raw[i].defuser);
            any = true;
        }
        if (valid(raw[i].scene))
        {
            mem.AddScatterReadRequest(handle, raw[i].scene + off::m_vecAbsOrigin, &raw[i].origin);
            mem.AddScatterReadRequest(handle, raw[i].scene + off::m_bDormant, &raw[i].dormant);
            mem.AddScatterReadRequest(handle, raw[i].scene + off::m_modelState + off::BoneArray, &raw[i].boneArray);
            mem.AddScatterReadRequest(handle, raw[i].scene + off::m_modelState + off::m_hModel, &raw[i].modelHandle);
            any = true;
        }
        if (valid(raw[i].observerSvc))
        {
            mem.AddScatterReadRequest(handle, raw[i].observerSvc + off::m_iObserverMode, &observerMode[i]);
            mem.AddScatterReadRequest(handle, raw[i].observerSvc + off::m_hObserverTarget, &observerTarget[i]);
            any = true;
        }
        if (valid(raw[i].weaponSvc))
        {
            mem.AddScatterReadRequest(handle, raw[i].weaponSvc + off::m_hActiveWeapon, &raw[i].weaponHandle);
            any = true;
        }
    }
    if (bombPlanted && valid(plantedC4Ptr))
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_pGameSceneNode, &c4Scene);
    if (any || (bombPlanted && valid(plantedC4Ptr)))
        mem.ExecuteReadScatter(handle);

    any = false;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        const uint32_t h = raw[i].weaponHandle;
        if (!h || h == 0xFFFFFFFF) continue;
        const uint64_t chunk = m_Chunks[(h & 0x7FFF) >> 9];
        if (!valid(chunk)) continue;
        mem.AddScatterReadRequest(handle, chunk + off::IdentityStride * (h & 0x1FF), &raw[i].weaponPtr);
        any = true;
    }
    if (any) mem.ExecuteReadScatter(handle);

    uint16_t weaponDef[kMaxPlayers + 1]{};
    float localPenalty = -1.f, localTurning = -1.f;
    any = false;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (!valid(raw[i].weaponPtr)) continue;
        mem.AddScatterReadRequest(handle, raw[i].weaponPtr + off::m_AttributeManager + off::m_Item + off::m_iItemDefinitionIndex, &weaponDef[i]);
        if (i == localIndex)
        {
            mem.AddScatterReadRequest(handle, raw[i].weaponPtr + off::m_fAccuracyPenalty, &localPenalty);
            mem.AddScatterReadRequest(handle, raw[i].weaponPtr + off::m_flTurningInaccuracy, &localTurning);
        }
        any = true;
    }
    if (any) mem.ExecuteReadScatter(handle);

    frame->localIndex = localIndex;
    if (localIndex > 0)
    {
        frame->hasLocal = true;
        frame->localTeam = raw[localIndex].team;
        frame->localOrigin = raw[localIndex].origin;
        frame->localPawn = pawns[localIndex];
        frame->localWeaponDef = weaponDef[localIndex];
        frame->localWeapon = valid(raw[localIndex].weaponPtr) ? raw[localIndex].weaponPtr : 0;
        const Vector3& v = raw[localIndex].velocity;
        frame->localMoveOk = std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
                             std::fabs(v.x) < 5000.f && std::fabs(v.y) < 5000.f;
        frame->localVelocity = v;
        frame->localFlags = raw[localIndex].flags;
        frame->localScoped = raw[localIndex].scoped != 0;
        frame->localAccuracyOk = frame->localWeapon && std::isfinite(localPenalty) && localPenalty > 0.f && localPenalty <= 1.f;
        frame->localPenalty = frame->localAccuracyOk ? localPenalty : 0.f;
        frame->localTurning = frame->localAccuracyOk && std::isfinite(localTurning) && localTurning >= 0.f && localTurning <= 1.f ? localTurning : 0.f;
    }

    static uint8_t boneRaw[kMaxPlayers + 1][kMaxModelBones * off::BoneStride];
    bool boneRead[kMaxPlayers + 1]{};
    std::shared_ptr<const BoneMap> boneMaps[kMaxPlayers + 1];
    std::vector<ScatterReads::Request> boneRequests;
    std::vector<int> boneIndices;
    std::vector<std::pair<size_t, size_t>> boneSpans;
    const bool wantBones = config.Visuals.Enabled;
    frame->visibilityWanted=wantBones&&frame->hasLocal;
    auto boneTargets = std::make_shared<std::vector<BoneTarget>>();
    thread_local ScatterReads::ReadOnlyScatter boneMapRead;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (i == localIndex || raw[i].health <= 0 || raw[i].health > 1000 || !valid(raw[i].boneArray))
            continue;
        if (wantBones)
        {
            boneMaps[i] = ResolveBoneMap(boneMapRead, raw[i].modelHandle, frame->capturedMs);
            boneIndices.push_back(i);
            const size_t first = boneRequests.size();
            for (const auto& run : boneMaps[i]->runs)
                boneRequests.push_back({ raw[i].boneArray + run.first * off::BoneStride,
                                         boneRaw[i] + run.first * off::BoneStride,
                                         static_cast<size_t>(run.count) * off::BoneStride });
            boneSpans.push_back({ first, boneRequests.size() - first });
            if (valid(raw[i].scene) && !raw[i].dormant)
                boneTargets->push_back({ i, raw[i].boneArray, raw[i].scene, boneMaps[i] });
        }
    }
    m_BoneTargets.store(std::move(boneTargets));
    boneRequests.push_back({client+off::dwViewMatrix,&frame->viewMatrix,sizeof(frame->viewMatrix)});

    uint8_t bombTicking = 0, bombExploded = 0, bombBeingDefused = 0, bombDefusedFlag = 0;
    int bombSite = -1;
    float bombBlow = 0.f, bombTimer = 0.f, bombDefuse = 0.f, curTime = 0.f;
    Vector3 c4Origin{};
    if (bombPlanted && valid(plantedC4Ptr))
    {
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_bBombTicking, &bombTicking);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_nBombSite, &bombSite);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_flC4Blow, &bombBlow);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_bHasExploded, &bombExploded);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_flTimerLength, &bombTimer);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_bBeingDefused, &bombBeingDefused);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_flDefuseCountDown, &bombDefuse);
        mem.AddScatterReadRequest(handle, plantedC4Ptr + off::m_bBombDefused, &bombDefusedFlag);
        if (valid(c4Scene))
            mem.AddScatterReadRequest(handle, c4Scene + off::m_vecAbsOrigin, &c4Origin);
    }
    if (valid(globalVarsPtr))
        mem.AddScatterReadRequest(handle, globalVarsPtr + off::gv_curtime, &curTime);
    mem.ExecuteReadScatter(handle);
    frame->curTime = std::isfinite(curTime) ? curTime : 0.f;
    if (frame->hasLocal && localIndex > 0)
    {
        const float overlay = raw[localIndex].flashAlpha, end = raw[localIndex].flashEnd;
        frame->localFlashShare = std::isfinite(overlay) ? std::clamp(overlay, 0.f, 1.f) : 0.f;
        frame->localFlashed = frame->localFlashShare > 0.5f && std::isfinite(end) && frame->curTime > 0.f && end > frame->curTime;
    }

    thread_local ScatterReads::ReadOnlyScatter visibilityRead;
    const auto visibilityFrame=VisibilityCheck::CaptureFrame(visibilityRead,std::span<const uint64_t>(pawns),
        localIndex>0?pawns[localIndex]:0,localIndex>0?raw[localIndex].scene:0,boneRequests,globalVarsPtr);
    const auto& visibility=visibilityFrame.player;
    const auto& smoke=visibilityFrame.smoke;
    for(size_t j=0;j<boneIndices.size();++j) {
        bool ok=boneSpans[j].second>0;
        for(size_t r=boneSpans[j].first;r<boneSpans[j].first+boneSpans[j].second;++r) ok=ok&&boneRequests[r].success;
        boneRead[boneIndices[j]]=ok;
    }
    thread_local VisibilityCheck::MapCache visibilityMaps;
    thread_local std::string visibilityMap;
    thread_local uint64_t nextMapRead=0,lastGlobals=0,lastLocal=0;
    const bool checkGeometry=wantBones && localIndex>0 && raw[localIndex].health>0 && visibility.eyeValid;
    const uint64_t now=GetTickCount64();
    const bool smokeReady=smoke&&visibility.tickValid&&SmokeVisibility::Fresh(*smoke,now,globalVarsPtr,visibility.tick);
    const bool cameraClear=!SmokeVisibility::CameraBlocked(visibility.smokeOverlayValid,visibility.smokeOverlay);
    if(!wantBones || lastGlobals!=globalVarsPtr || lastLocal!=localController) {
        visibilityMap.clear();nextMapRead=0;
    }
    lastGlobals=globalVarsPtr;lastLocal=localController;
    if(wantBones && frame->hasLocal && valid(globalVarsPtr) && now>=nextMapRead) {
        const uint64_t checkedGlobals=visibilityRead.Read<uint64_t>(client+off::dwGlobalVars);
        visibilityMap=TrajectoryPhysics::CollisionMapFor(VisibilityCheck::ReadMap(visibilityRead,checkedGlobals));
        nextMapRead=now+500;
    }
    visibilityMaps.Update(VisibilityCollisionFolder().empty()?std::string{}:visibilityMap,VisibilityCollisionFolder(),now);
    thread_local std::string lastVisibilityStatus;
    const std::string visibilityStatus=!checkGeometry?"waiting for local player":
        !smokeReady?"waiting for current smoke data":
        visibilityMaps.Get()?"static rays + body surface + smoke voxels: "+visibilityMap:"local spotted + smoke voxels (collision unavailable/loading): "+visibilityMap;
    if(visibilityStatus!=lastVisibilityStatus) {
        LOG_INFO("Visibility: {}",visibilityStatus);lastVisibilityStatus=visibilityStatus;
        std::lock_guard statusLock(m_StatusMutex);
        m_VisStatus=visibilityStatus;
    }
    thread_local std::string fileMap;
    thread_local bool fileExists=false;
    thread_local uint64_t fileCheckedMs=0;
    if(visibilityMap!=fileMap || now-fileCheckedMs>2000) {
        fileMap=visibilityMap;fileCheckedMs=now;
        std::error_code ec;
        fileExists=!visibilityMap.empty() && !VisibilityCollisionFolder().empty() &&
            std::filesystem::exists(VisibilityCollisionFolder()/(visibilityMap+".dmcol"),ec);
    }
    frame->mapName=visibilityMap;
    frame->visMapMissing=checkGeometry && !visibilityMap.empty() && !visibilityMaps.Get() && !fileExists;
    if(checkGeometry && smokeReady && cameraClear && visibilityMaps.Get()) {
        auto recheck=std::make_shared<VisibilityCheck::Recheck>();
        recheck->eye=visibility.eye;
        recheck->mesh=visibilityMaps.Shared();
        recheck->smoke=smoke;
        frame->recheck=std::move(recheck);
    }

    frame->players.reserve(16);
    frame->deadPlayerIndices.reserve(16);
    const uint32_t localPawnHandle = localIndex > 0 ? pawnHandles[localIndex] : 0xFFFFFFFF;
    for (int i = 1; i <= kMaxPlayers; ++i)
    {
        if (i != localIndex && valid(controllers[i]) &&
            (!pawnAlive[i] || (valid(pawns[i]) && (raw[i].team == 2 || raw[i].team == 3) && raw[i].health <= 0)))
            frame->deadPlayerIndices.push_back(i);

        if (i != localIndex && !pawnAlive[i] && valid(controllers[i]) && localPawnHandle != 0xFFFFFFFF &&
            (observerMode[i] == 2 || observerMode[i] == 3) && observerTarget[i] == localPawnHandle)
        {
            SpectatorData s;
            names[i][sizeof(names[i]) - 1] = 0;
            s.name = names[i];
            s.mode = observerMode[i];
            if (!s.name.empty())
                frame->spectators.push_back(std::move(s));
        }

        if (raw[i].team != 2 && raw[i].team != 3)
            continue;
        if (raw[i].origin.Zero())
            continue;

        PlayerData p;
        p.index = i;
        p.pawn = pawns[i];
        if (std::isfinite(raw[i].velocity.x) && std::isfinite(raw[i].velocity.y) && std::isfinite(raw[i].velocity.z))
            p.velocity = raw[i].velocity;
        p.team = raw[i].team;
        p.health = raw[i].health;
        p.armor = raw[i].armor;
        p.money = raw[i].money;
        p.helmet = raw[i].helmet != 0;
        p.defuser = raw[i].defuser != 0;
        p.eyeYaw = i == localIndex ? frame->localYaw : raw[i].eyeAngles[1];
        p.weaponDef = weaponDef[i];
        p.enemy = !frame->hasLocal || (i != localIndex && (frame->teammatesAreEnemies || p.team != frame->localTeam));
        p.dormant = raw[i].dormant != 0;
        p.visible = visibility.maskValid[i] && VisibilityCheck::Spotted(visibility.masks[i],localIndex) && !p.dormant;
        p.spotted = p.visible;
        p.origin = raw[i].origin;
        names[i][sizeof(names[i]) - 1] = 0;
        p.name = names[i];
        if (valid(pawns[i]) && valid(raw[i].scene) && p.health >= 0 && p.health <= 1000)
            frame->radarPlayers.push_back(p);
        if (i == localIndex || (wantBones && !boneRead[i]))
            continue;
        if (boneRead[i])
        {
            BoneMaps::CopyMapped(boneMaps[i] ? *boneMaps[i] : *BoneMaps::Default(), boneRaw[i], off::BoneStride, p.bones);
            p.hasBones = !p.bones[(int)BoneID::Head].Zero();
            if (p.hasBones && !p.dormant && boneMaps[i] && boneMaps[i]->byName)
                ReportBoneMap(raw[i].modelHandle, BoneMaps::PlausiblePose(p.bones));
        }

        if(p.enemy && wantBones) {
            constexpr BoneID samples[]={BoneID::Head,BoneID::Neck,BoneID::Spine2,BoneID::Spine1,
                BoneID::Pelvis,BoneID::LeftShoulder,BoneID::RightShoulder,BoneID::LeftElbow,
                BoneID::RightElbow,BoneID::LeftHand,BoneID::RightHand,BoneID::LeftHip,
                BoneID::RightHip,BoneID::LeftKnee,BoneID::RightKnee,BoneID::LeftFootHeel,BoneID::RightFootHeel};
            std::array<VisibilityCheck::Vec,std::size(samples)> targets{};
            for(size_t j=0;j<std::size(samples);++j) {
                const auto& b=p.bones[static_cast<int>(samples[j])];targets[j]={b.x,b.y,b.z};
            }
            const auto point=[&](BoneID id) {const auto& b=p.bones[static_cast<int>(id)];return VisibilityCheck::Vec{b.x,b.y,b.z};};
            const std::array<VisibilityCheck::Limb,13> body{{
                {point(BoneID::Spine1),point(BoneID::Spine2),6.f},
                {point(BoneID::Pelvis),point(BoneID::Spine1),5.f},
                {point(BoneID::LeftShoulder),point(BoneID::RightShoulder),3.f},
                {point(BoneID::Neck),point(BoneID::Head),3.f},
                {point(BoneID::LeftShoulder),point(BoneID::LeftElbow),2.5f},
                {point(BoneID::RightShoulder),point(BoneID::RightElbow),2.5f},
                {point(BoneID::LeftElbow),point(BoneID::LeftHand),2.f},
                {point(BoneID::RightElbow),point(BoneID::RightHand),2.f},
                {point(BoneID::LeftHip),point(BoneID::RightHip),3.f},
                {point(BoneID::LeftHip),point(BoneID::LeftKnee),3.5f},
                {point(BoneID::RightHip),point(BoneID::RightKnee),3.5f},
                {point(BoneID::LeftKnee),point(BoneID::LeftFootHeel),2.5f},
                {point(BoneID::RightKnee),point(BoneID::RightFootHeel),2.5f}
            }};
            const bool rayCheckAvailable = checkGeometry && p.hasBones && smokeReady && cameraClear;
            if (rayCheckAvailable)
                p.visible = VisibilityCheck::Visible(p.visible, p.dormant,
                    visibility.eye, targets, visibilityMaps.Get(), body, smoke->grids);

            if (rayCheckAvailable && config.Visuals.VisConfirmSpotted)
                p.visible = p.visible && p.spotted;
            p.visible = p.visible && !p.dormant;

            std::memset(p.visibleBones, 0, sizeof(p.visibleBones));
            p.visibleRegions = 0;
            const auto* meshPtr = visibilityMaps.Get();
            p.visibilityChecked = rayCheckAvailable && meshPtr;
            if (p.visibilityChecked && p.visible)
            {
                const auto rayBone = [&](BoneID id) {
                    const int idx = (int)id;
                    if (idx < 0 || idx >= kBoneSlots) return false;
                    const auto& b = p.bones[idx];
                    if (b.Zero()) return false;
                    bool clear = VisibilityCheck::ClearRay(*meshPtr, visibility.eye,
                                                          VisibilityCheck::Vec{ b.x, b.y, b.z });
                    p.visibleBones[idx] = clear;
                    return clear;
                };

                rayBone(BoneID::Head);
                rayBone(BoneID::Neck);
                rayBone(BoneID::Chest);
                rayBone(BoneID::Spine2);
                rayBone(BoneID::Spine1);
                rayBone(BoneID::Pelvis);
                rayBone(BoneID::LeftClavicle);
                rayBone(BoneID::RightClavicle);
                rayBone(BoneID::LeftShoulder);
                rayBone(BoneID::LeftElbow);
                rayBone(BoneID::LeftHand);
                rayBone(BoneID::RightShoulder);
                rayBone(BoneID::RightElbow);
                rayBone(BoneID::RightHand);
                rayBone(BoneID::LeftHip);
                rayBone(BoneID::LeftKnee);
                rayBone(BoneID::LeftFootHeel);
                rayBone(BoneID::RightHip);
                rayBone(BoneID::RightKnee);
                rayBone(BoneID::RightFootHeel);
                rayBone(BoneID::LeftFootToesT);
                rayBone(BoneID::RightFootToesT);
                rayBone(BoneID::LeftFootToesCT);
                rayBone(BoneID::RightFootToesCT);

                const auto vb = [&](BoneID id) { return p.visibleBones[(int)id]; };

                if (vb(BoneID::Head))                                    p.visibleRegions |= 1 << 0;
                if (vb(BoneID::Neck))                                    p.visibleRegions |= 1 << 1;
                if (vb(BoneID::Chest) || vb(BoneID::Spine2))             p.visibleRegions |= 1 << 2;
                if (vb(BoneID::Pelvis) || vb(BoneID::Spine1))            p.visibleRegions |= 1 << 3;
                if (vb(BoneID::LeftElbow)  || vb(BoneID::LeftHand) ||
                    vb(BoneID::RightElbow) || vb(BoneID::RightHand))     p.visibleRegions |= 1 << 4;
                if (vb(BoneID::LeftKnee)   || vb(BoneID::RightKnee))     p.visibleRegions |= 1 << 5;
                if (vb(BoneID::LeftFootHeel) || vb(BoneID::RightFootHeel))
                                                                         p.visibleRegions |= 1 << 6;
            }
            else
            {
                p.visibleRegions = p.visible ? 0xFF : 0;
                if (p.visible)
                    for (int i = 0; i < kBoneSlots; ++i) p.visibleBones[i] = true;
            }
        }

        frame->players.push_back(p);
    }

    if (bombPlanted && valid(plantedC4Ptr))
    {
        frame->bomb.planted = true;
        frame->bomb.ticking = bombTicking != 0;
        frame->bomb.defused = bombDefusedFlag != 0;
        frame->bomb.exploded = bombExploded != 0;
        frame->bomb.beingDefused = bombBeingDefused != 0;
        frame->bomb.site = bombSite;
        frame->bomb.timerLength = bombTimer;
        frame->bomb.timeToExplode = bombBlow - curTime;
        frame->bomb.defuseTimeLeft = (bombBeingDefused && bombDefuse > 0.f) ? (bombDefuse - curTime) : 0.f;
        frame->bomb.position = c4Origin;
    }

    Publish(frame);
}
