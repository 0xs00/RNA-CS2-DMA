#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include "../../SDK/Offsets.hpp"
#include "../../Dma/ScatterRead.hpp"
#include "InfernoRadius.hpp"
#include "InfernoFireData.hpp"
#include "../../SDK/SmokeVisibility.hpp"

namespace UtilityTimerCapture
{
    constexpr float kTickInterval = 1.f / 64.f;
    constexpr float kSmokeDuration = 22.f;
    constexpr size_t kMaxEffects = 128, kMaxTreeNodes = 512;
    enum class Kind { Smoke, Fire };
    using Vec=InfernoRadius::Vec;
    struct Effect { Kind kind; Vec position; float remaining, duration; };
    struct Snapshot {
        uint64_t capturedMs=0;
        std::vector<Effect> effects;
        std::vector<std::vector<InfernoRadius::Segment>> fireContours;
        size_t nativeFireCells=0,fallbackFireCells=0;
        uint64_t globals=0,smokeHead=0;
        int tick=0;
        bool smokeValid=false;
        bool fireValid=false;
        std::vector<SmokeVisibility::Source> smokeSources;
    };
    inline bool Pointer(uint64_t p) { return p >= 0x10000 && p < 0x00007FFFFFFF0000ULL && !(p & 7); }
    inline bool Position(Vec p) {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
            std::fabs(p.x)<1000000.f && std::fabs(p.y)<1000000.f && std::fabs(p.z)<1000000.f;
    }
    inline float Remaining(int currentTick, int startTick, float duration) {
        if (startTick<=0 || currentTick<startTick || !std::isfinite(duration) || duration<=0 || duration>60) return 0;
        return std::max(0.f, duration - static_cast<float>(int64_t(currentTick)-startTick)*kTickInterval);
    }
    template<class T, size_t N> T Field(const std::array<uint8_t,N>& bytes, size_t offset) {
        T value{};
        if (offset<=N && sizeof(T)<=N-offset) std::memcpy(&value, bytes.data()+offset, sizeof(T));
        return value;
    }
    template<class Reader>
    Snapshot Capture(Reader&& read, uint64_t client, bool smoke, bool fire, uint64_t now,bool radius=false)
    {
        Snapshot out{now,{}};
        if ((!smoke && !fire && !radius) || !Pointer(client)) return out;
        auto get=[&](uint64_t address, auto& value) { return read(address,&value,sizeof(value)); };
        uint64_t globals=0;
        int tick=0;
        if (!get(client+off::dwGlobalVars,globals) || !Pointer(globals) ||
            !get(globals+off::gv_tickcount,tick) || tick<=0) return out;
        out.globals=globals;out.tick=tick;

        if (smoke && off::dwSmokeGrenades) {
            uint64_t entity=0, head=0;
            std::vector<uint64_t> visited;
            bool valid=get(client+off::dwSmokeGrenades,head);
            entity=head;
            while (valid && entity) {
                if (!Pointer(entity) || visited.size()>=kMaxEffects ||
                    std::find(visited.begin(),visited.end(),entity)!=visited.end()) {valid=false;break;}
                visited.push_back(entity);
                std::array<uint8_t,off::m_vSmokeDetonationPos+sizeof(Vec)-off::SmokeNext> state{};
                if (!read(entity+off::SmokeNext,state.data(),state.size())) {valid=false;break;}
                const int start=Field<int>(state,off::m_nSmokeEffectTickBegin-off::SmokeNext);
                const auto active=Field<uint8_t>(state,off::m_bDidSmokeEffect-off::SmokeNext);
                const Vec pos=Field<Vec>(state,off::m_vSmokeDetonationPos-off::SmokeNext);
                const float left=Remaining(tick,start,kSmokeDuration);
                if (active==1 && left>0 && Position(pos)) {
                    out.effects.push_back({Kind::Smoke,pos,left,kSmokeDuration});
                    out.smokeSources.push_back({entity,{pos.x,pos.y,pos.z},kSmokeDuration-left,start});
                }
                if(active>1 || (active==1&&left>0&&!Position(pos))) {valid=false;break;}
                entity=Field<uint64_t>(state,0);
            }
            uint64_t check=0;
            const bool reread = get(client+off::dwSmokeGrenades,check);
            out.smokeValid = valid && reread;
            out.smokeHead = head;
            if (!out.smokeValid) {out.effects.clear();out.smokeSources.clear();}
        }

        if ((fire || radius) && off::dwInfernos) {
            struct Tree { uint32_t grow, capacity; uint64_t nodes; int32_t root; uint32_t count; };
            struct Node { int32_t left, right, parent, tag; uint64_t entity; };
            static_assert(sizeof(Tree)==24 && sizeof(Node)==24);
            Tree tree{};
            const size_t before=out.effects.size();
            bool valid=get(client+off::dwInfernos,tree);
            const uint32_t capacity=tree.capacity & 0x7FFFFFFF;
            if (valid && tree.root!=-1) {
                valid=Pointer(tree.nodes) && capacity>0 && capacity<=kMaxTreeNodes &&
                    tree.root>=0 && uint32_t(tree.root)<capacity;
                if (valid) {
                    std::vector<Node> nodes(capacity);
                    valid=read(tree.nodes,nodes.data(),nodes.size()*sizeof(Node));
                    std::vector<int> pending{tree.root};
                    std::array<bool,kMaxTreeNodes> visited{};
                    std::vector<uint64_t> entities;
                    while (valid && !pending.empty()) {
                        const int index=pending.back();pending.pop_back();
                        if (index==-1) continue;
                        if (index<0 || uint32_t(index)>=capacity || visited[index] || entities.size()>=kMaxEffects) {valid=false;break;}
                        visited[index]=true;
                        const auto& node=nodes[index];
                        if (!Pointer(node.entity) || std::find(entities.begin(),entities.end(),node.entity)!=entities.end()) {valid=false;break;}
                        entities.push_back(node.entity);
                        pending.push_back(node.left);pending.push_back(node.right);
                    }
                    struct FireState {
                        std::array<uint8_t,off::m_nFireEffectTickBegin+4-off::m_fireCount> bytes{};
                        std::array<uint8_t,64> burning{};
                        std::array<Vec,64> firePositions{};
                        int drawableCount=0,drawableCheck=0;
                        std::vector<InfernoFireData::Cell> drawableCells;
                        bool drawableValid=false;
                        uint64_t scene=0;
                        Vec position{};
                        float left=0, duration=0;
                    };
                    std::vector<FireState> states(valid?entities.size():0);
                    std::vector<ScatterReads::Request> requests;
                    Tree check{};
                    const size_t stride=radius?5:3;
                    if (valid) {
                        requests.push_back({client+off::dwInfernos,&check,sizeof(check)});
                        for(size_t i=0;i<entities.size();++i) {
                            auto& s=states[i];const uint64_t entity=entities[i];
                            requests.push_back({entity+off::m_fireCount,s.bytes.data(),s.bytes.size()});
                            requests.push_back({entity+off::m_bFireIsBurning,s.burning.data(),s.burning.size()});
                            requests.push_back({entity+off::m_pGameSceneNode,&s.scene,sizeof(s.scene)});
                            if(radius) {
                                requests.push_back({entity+off::m_firePositions,s.firePositions.data(),sizeof(s.firePositions)});
                                requests.push_back({entity+off::m_drawableCount,&s.drawableCount,sizeof(s.drawableCount)});
                            }
                        }
                        read.Batch(requests);
                        if (!requests[0].success || std::memcmp(&tree,&check,sizeof(tree))) valid=false;
                    }
                    if(valid&&radius) {
                        std::vector<ScatterReads::Request> nativeRequests;
                        std::vector<size_t> owners;
                        for(size_t i=0;i<states.size();++i) {
                            auto& s=states[i];
                            if(!requests[1+stride*i].success||!requests[2+stride*i].success||
                               !requests[4+stride*i].success||!requests[5+stride*i].success||
                               s.drawableCount<=0||s.drawableCount>64)continue;
                            const int count=Field<int>(s.bytes,0);
                            if(count<=0||count>64||Field<uint8_t>(s.bytes,off::m_bInPostEffectTime-off::m_fireCount)!=0)continue;
                            if(std::find(s.burning.begin(),s.burning.begin()+count,uint8_t(1))==s.burning.begin()+count||
                               Remaining(tick,Field<int>(s.bytes,off::m_nFireEffectTickBegin-off::m_fireCount),
                                   Field<float>(s.bytes,off::m_nFireLifetime-off::m_fireCount))<=0)continue;
                            s.drawableCells.resize(size_t(s.drawableCount));
                            owners.push_back(i);
                            nativeRequests.push_back({entities[i]+InfernoFireData::kCellsOffset,s.drawableCells.data(),
                                s.drawableCells.size()*sizeof(InfernoFireData::Cell)});
                            nativeRequests.push_back({entities[i]+off::m_drawableCount,&s.drawableCheck,sizeof(s.drawableCheck)});
                        }
                        read.Batch(nativeRequests);
                        for(size_t i=0;i<owners.size();++i) {
                            auto& s=states[owners[i]];
                            s.drawableValid=nativeRequests[i*2].success&&nativeRequests[i*2+1].success&&s.drawableCheck==s.drawableCount;
                        }
                    }
                    std::vector<ScatterReads::Request> positions;
                    if (valid) for (size_t i=0;i<states.size();++i) {
                        auto& s=states[i];const auto& state=s.bytes;
                        if (!requests[1+stride*i].success || !requests[2+stride*i].success) continue;
                        const int count=Field<int>(state,0);
                        const float duration=Field<float>(state,off::m_nFireLifetime-off::m_fireCount);
                        const auto post=Field<uint8_t>(state,off::m_bInPostEffectTime-off::m_fireCount);
                        const int start=Field<int>(state,off::m_nFireEffectTickBegin-off::m_fireCount);
                        const float left=Remaining(tick,start,duration);
                        if (count<=0 || count>64 || post!=0 || left<=0) continue;
                        if (std::find(s.burning.begin(),s.burning.begin()+count,uint8_t(1))==s.burning.begin()+count) continue;
                        if(radius && requests[4+stride*i].success) {
                            const auto footprints=s.drawableValid?InfernoFireData::Decode(s.drawableCells,s.firePositions,s.burning,count):
                                std::vector<InfernoRadius::Footprint>{};
                            for(int k=0;k<count;++k)if(s.burning[k]) {
                                if(InfernoRadius::Match(s.firePositions[k],footprints))++out.nativeFireCells;
                                else ++out.fallbackFireCells;
                            }
                            auto outline=InfernoRadius::Build(s.firePositions,s.burning,count,footprints);
                            if(!outline.empty())out.fireContours.push_back(std::move(outline));
                        }
                        if(!fire || !requests[3+stride*i].success || !Pointer(s.scene))continue;
                        s.left=left;s.duration=duration;
                        positions.push_back({s.scene+off::m_vecAbsOrigin,&s.position,sizeof(s.position)});
                    }
                    read.Batch(positions);
                    size_t positionIndex=0;
                    for (const auto& s:states) if(s.left>0) {
                        if (positions[positionIndex++].success && Position(s.position)) out.effects.push_back({Kind::Fire,s.position,s.left,s.duration});
                    }
                }
            }
            if (!valid) out.effects.resize(before);
            else out.fireValid = true;
        }
        int endTick=0;uint64_t endGlobals=0;
        ScatterReads::Request clockRequests[] = {
            {client+off::dwGlobalVars,&endGlobals,sizeof(endGlobals)},
            {globals+off::gv_tickcount,&endTick,sizeof(endTick)}
        };
        read.Batch(clockRequests);
        if (!clockRequests[0].success || endGlobals!=globals || !clockRequests[1].success ||
            endTick<tick || int64_t(endTick)-tick>64) {
            out.effects.clear();out.fireContours.clear();out.nativeFireCells=out.fallbackFireCells=0;
            out.smokeSources.clear();out.smokeValid=false;out.fireValid=false;
        }
        return out;
    }
}
