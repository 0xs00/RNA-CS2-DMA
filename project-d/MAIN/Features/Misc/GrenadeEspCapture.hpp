#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "../../SDK/Offsets.hpp"
#include "../../Dma/ScatterRead.hpp"

namespace GrenadeEspCapture
{
    struct Vec { float x = 0, y = 0, z = 0; };

    inline bool Pointer(uint64_t p) { return p >= 0x10000 && p < 0x00007FFFFFFF0000ULL && !(p & 7); }
    inline bool TextPointer(uint64_t p) { return p >= 0x10000 && p < 0x00007FFFFFFF0000ULL; }
    inline bool Finite(const Vec& v)
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
               std::fabs(v.x) < 100000.f && std::fabs(v.y) < 100000.f && std::fabs(v.z) < 100000.f;
    }

    inline int TypeFromDesigner(std::string_view name)
    {
        if (name == "hegrenade_projectile") return 44;
        if (name == "flashbang_projectile") return 43;
        if (name == "smokegrenade_projectile") return 45;
        if (name == "molotov_projectile") return 46;
        if (name == "decoy_projectile") return 47;
        return 0;
    }

    constexpr int kPerChunk = 512;
    constexpr int kMaxChunks = 64;
    constexpr int kNetworkedChunks = 32;
    constexpr size_t kChunkBytes = kPerChunk * off::IdentityStride;
    constexpr size_t kMaxProjectiles = 64;

    struct Projectile
    {
        int index = -1;
        uint64_t entity = 0, scene = 0;
        int type = 0;
    };

    struct ScanResult
    {
        bool ok = false;
        std::vector<uint64_t> entities;
        std::vector<Projectile> projectiles;
        int highest = 0, highestField = 0, chunks = 0, entityCount = 0, namedCount = 0, classesKnown = 0;
        std::vector<std::string> newClasses;
    };

    class Scanner
    {
        std::unordered_map<uint64_t, int> m_names;
        std::vector<uint8_t> m_blocks;
    public:
        template <class Reader>
        ScanResult Scan(Reader& read, uint64_t client)
        {
            ScanResult out;
            uint64_t system = 0;
            if (!Pointer(client) || !read.Read(client + off::dwEntityList, &system, sizeof(system)) || !Pointer(system))
                return out;
            int32_t highestField = 0;
            read.Read(system + off::dwGameEntitySystem_highestEntityIndex, &highestField, sizeof(highestField));
            out.highestField = highestField;
            constexpr int chunks = kNetworkedChunks;
            const int highest = chunks * kPerChunk - 1;
            out.highest = highest;

            std::array<uint64_t, kMaxChunks> chunkPtr{};
            if (!read.Read(system + off::EntityChunks, chunkPtr.data(), sizeof(uint64_t) * chunks))
                return out;

            m_blocks.assign(static_cast<size_t>(chunks) * kChunkBytes, 0);
            std::array<bool, kMaxChunks> chunkRead{};
            const int wanted = highestField > 0 && highestField < kPerChunk * kMaxChunks ? highestField + 64 : INT32_MAX;
            int seen = 0;
            for (int first = 0; first < chunks && seen < wanted; first += 4)
            {
                std::vector<ScatterReads::Request> requests;
                const int last = std::min(chunks, first + 4);
                for (int c = first; c < last; ++c)
                {
                    if (!Pointer(chunkPtr[c])) continue;
                    chunkRead[c] = true;
                    ++out.chunks;
                    for (size_t at = 0; at < kChunkBytes;)
                    {
                        const uint64_t address = chunkPtr[c] + at;
                        const size_t len = std::min(kChunkBytes - at, static_cast<size_t>(0x1000 - (address & 0xFFF)));
                        requests.push_back({ address, m_blocks.data() + c * kChunkBytes + at, len });
                        at += len;
                    }
                }
                if (requests.empty()) continue;
                read.Batch(requests);
                for (int c = first; c < last; ++c)
                    if (chunkRead[c])
                        for (int j = 0; j < kPerChunk; ++j)
                        {
                            uint64_t entity = 0;
                            std::memcpy(&entity, m_blocks.data() + c * kChunkBytes + j * off::IdentityStride, sizeof(entity));
                            seen += Pointer(entity) ? 1 : 0;
                        }
            }
            if (!out.chunks)
                return out;

            out.entities.assign(static_cast<size_t>(highest) + 1, 0);
            std::vector<uint64_t> nameOf(static_cast<size_t>(highest) + 1, 0);
            std::vector<uint64_t> unknown;
            for (int c = 0; c < chunks; ++c)
            {
                if (!chunkRead[c]) continue;
                const uint8_t* block = m_blocks.data() + c * kChunkBytes;
                for (int j = 0; j < kPerChunk; ++j)
                {
                    const int index = c * kPerChunk + j;
                    if (index > highest) break;
                    uint64_t entity = 0, name = 0;
                    std::memcpy(&entity, block + j * off::IdentityStride, sizeof(entity));
                    std::memcpy(&name, block + j * off::IdentityStride + off::m_designerName, sizeof(name));
                    if (!Pointer(entity)) continue;
                    out.entities[index] = entity;
                    ++out.entityCount;
                    if (!TextPointer(name)) continue;
                    nameOf[index] = name;
                    ++out.namedCount;
                    if (!m_names.count(name) && std::find(unknown.begin(), unknown.end(), name) == unknown.end() && unknown.size() < 512)
                        unknown.push_back(name);
                }
            }

            if (!unknown.empty())
            {
                if (m_names.size() > 8192) m_names.clear();
                std::vector<std::array<char, 32>> text(unknown.size());
                std::vector<ScatterReads::Request> nameReads;
                for (size_t i = 0; i < unknown.size(); ++i)
                    nameReads.push_back({ unknown[i], text[i].data(), text[i].size() });
                read.Batch(nameReads);
                for (size_t i = 0; i < unknown.size(); ++i)
                {
                    if (!nameReads[i].success) continue;
                    text[i].back() = 0;
                    m_names[unknown[i]] = TypeFromDesigner(text[i].data());
                    if (out.newClasses.size() < 64) out.newClasses.emplace_back(text[i].data());
                }
            }

            for (int index = 0; index <= highest && out.projectiles.size() < kMaxProjectiles; ++index)
            {
                const auto it = nameOf[index] ? m_names.find(nameOf[index]) : m_names.end();
                if (it != m_names.end() && it->second > 0)
                    out.projectiles.push_back({ index, out.entities[index], 0, it->second });
            }
            if (!out.projectiles.empty())
            {
                std::vector<ScatterReads::Request> sceneReads;
                for (auto& p : out.projectiles)
                    sceneReads.push_back({ p.entity + off::m_pGameSceneNode, &p.scene, sizeof(p.scene) });
                read.Batch(sceneReads);
                std::erase_if(out.projectiles, [](const Projectile& p) { return !Pointer(p.scene); });
            }
            out.classesKnown = static_cast<int>(m_names.size());
            out.ok = true;
            return out;
        }
    };

    struct Sample
    {
        bool ok = false;
        Vec position{};
        uint32_t thrower = 0xFFFFFFFF;
        bool exploded = false;
        bool smoked = false;
        bool incendiary = false;
    };

    template <class Reader>
    std::vector<Sample> Track(Reader& read, std::span<const Projectile> list)
    {
        std::vector<Sample> out(list.size());
        if (list.empty()) return out;
        struct Raw { Vec pos; uint32_t thrower = 0xFFFFFFFF; uint8_t exploded = 0, smoked = 0, inc = 0; };
        std::vector<Raw> raw(list.size());
        std::vector<ScatterReads::Request> requests;
        requests.reserve(list.size() * 4);
        std::vector<size_t> posRequest(list.size());
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto& p = list[i];
            posRequest[i] = requests.size();
            requests.push_back({ p.scene + off::m_vecAbsOrigin, &raw[i].pos, sizeof(raw[i].pos) });
            requests.push_back({ p.entity + off::m_hThrower, &raw[i].thrower, sizeof(raw[i].thrower) });
            requests.push_back({ p.entity + off::m_bExplodeEffectBegan, &raw[i].exploded, sizeof(raw[i].exploded) });
            if (p.type == 45) requests.push_back({ p.entity + off::m_bDidSmokeEffect, &raw[i].smoked, sizeof(raw[i].smoked) });
            if (p.type == 46) requests.push_back({ p.entity + off::m_bIsIncGrenade, &raw[i].inc, sizeof(raw[i].inc) });
        }
        read.Batch(requests);
        for (size_t i = 0; i < list.size(); ++i)
        {
            auto& s = out[i];
            s.ok = requests[posRequest[i]].success && Finite(raw[i].pos) &&
                   !(raw[i].pos.x == 0.f && raw[i].pos.y == 0.f && raw[i].pos.z == 0.f);
            s.position = raw[i].pos;
            s.thrower = raw[i].thrower;
            s.exploded = raw[i].exploded != 0;
            s.smoked = raw[i].smoked != 0;
            s.incendiary = raw[i].inc != 0;
        }
        return out;
    }
}
