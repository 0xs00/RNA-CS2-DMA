#pragma once
#include "../Features/Misc/TrajectoryPhysics.hpp"
#include "../Dma/ScatterRead.hpp"
#include "Offsets.hpp"
#include <span>
#include <atomic>
#include <memory>

namespace SmokeVisibility {
    using Vec=TrajectoryPhysics::Vec;
    constexpr size_t CellCount=32768, CellStride=16, HeaderSize=0x104;
    constexpr uint64_t NativeOffset=0x13B8, DataOffset=0x3008;
    struct Source {uint64_t entity=0;Vec position{};float age=0;int startTick=0;};
    struct Grid {
        Vec center{};
        float opacity=0;
        std::array<uint64_t,512> solid{};
        std::vector<float> density;
    };
    struct Snapshot {
        uint64_t capturedMs=0,globals=0;
        int tick=0;
        bool complete=false;
        std::vector<Grid> grids;
        bool collectionValid=false;
        std::vector<Source> sources;
    };
    inline std::atomic<std::shared_ptr<const Snapshot>> latest;
    inline void Publish(std::shared_ptr<const Snapshot> snapshot) {latest.store(std::move(snapshot));}
    inline std::shared_ptr<const Snapshot> Latest() {return latest.load();}
    inline bool Pointer(uint64_t p) {return p>=0x10000&&p<0x7FFFFFFF0000ULL&&!(p&7);}
    template<class T> T Field(std::span<const uint8_t> data,size_t offset) {
        T result{};if(offset<=data.size()&&sizeof(T)<=data.size()-offset)std::memcpy(&result,data.data()+offset,sizeof(T));return result;
    }
    inline float Smooth(float a,float b,float age) {
        const float t=std::clamp((age-a)/(b-a),0.f,1.f);return t*t*(3.f-2.f*t);
    }
    inline float Opacity(float age) {
        return std::isfinite(age)&&age>=0?Smooth(.1f,1.5f,age)*Smooth(22.f,17.f,age):0.f;
    }
    inline bool Fresh(const Snapshot& s,uint64_t now,uint64_t globals,int tick) {
        return s.complete&&s.globals==globals&&s.capturedMs<=now&&now-s.capturedMs<=300&&
            s.tick>0&&tick>=s.tick&&int64_t(tick)-s.tick<=20;
    }
    inline bool CameraBlocked(bool valid,float alpha) {
        return valid&&std::isfinite(alpha)&&alpha>=.8f&&alpha<=1.f;
    }
    inline bool SameSources(const Snapshot& a,const Snapshot& b) {
        if(a.sources.size()!=b.sources.size())return false;
        for(const auto& source:a.sources) {
            const auto match=std::find_if(b.sources.begin(),b.sources.end(),[&](const Source& other) {
                return source.entity==other.entity&&source.startTick==other.startTick&&
                    source.position.x==other.position.x&&source.position.y==other.position.y&&source.position.z==other.position.z;
            });
            if(match==b.sources.end())return false;
        }
        return true;
    }
    class CaptureCache {
        std::shared_ptr<const Snapshot> good;
    public:
        void Clear() {good.reset();}
        std::shared_ptr<const Snapshot> Update(std::shared_ptr<const Snapshot> candidate,uint64_t now) {
            if(candidate&&candidate->complete) {good=candidate;return candidate;}
            if(good&&now>=good->capturedMs&&now-good->capturedMs<=300&&
               (!candidate||(candidate->collectionValid&&Fresh(*good,now,candidate->globals,candidate->tick)&&SameSources(*good,*candidate))))return good;
            good.reset();return candidate;
        }
    };
    inline uint32_t Morton(unsigned x,unsigned y,unsigned z) {
        uint32_t result=0;
        for(unsigned bit=0;bit<5;++bit)result|=((x>>bit)&1)<<(3*bit)|((y>>bit)&1)<<(3*bit+1)|((z>>bit)&1)<<(3*bit+2);
        return result;
    }
    inline float RayDensity(const Grid& grid,Vec from,Vec to) {
        if(grid.density.size()!=CellCount||!TrajectoryPhysics::Valid(grid.center))return 0;
        const Vec low=grid.center-Vec{320,320,320},delta=to-from;
        float enter=0,leave=1;
        for(int axis=0;axis<3;++axis) {
            const float p=from.Axis(axis)-low.Axis(axis),d=delta.Axis(axis);
            if(std::fabs(d)<1e-8f) {if(p<0||p>=640)return 0;continue;}
            float a=-p/d,b=(640-p)/d;if(a>b)std::swap(a,b);
            enter=std::max(enter,a);leave=std::min(leave,b);if(enter>=leave)return 0;
        }
        int cell[3]{},step[3]{};float next[3]{},increment[3]{};
        for(int axis=0;axis<3;++axis) {
            const float d=delta.Axis(axis);
            const float p=(from.Axis(axis)+d*enter-low.Axis(axis))/20.f;
            cell[axis]=std::clamp(int(std::floor(p)),0,31);
            if(d<0&&p==std::floor(p)&&p>0&&p<32)--cell[axis];
            step[axis]=d>0?1:d<0?-1:0;
            next[axis]=step[axis]?(low.Axis(axis)+(cell[axis]+(step[axis]>0?1:0))*20.f-from.Axis(axis))/d:INFINITY;
            increment[axis]=step[axis]?20.f/std::fabs(d):INFINITY;
        }
        float density=0;
        for(int iterations=0;iterations<100;++iterations) {
            if(cell[0]<0||cell[0]>=32||cell[1]<0||cell[1]>=32||cell[2]<0||cell[2]>=32)break;
            const auto index=Morton(cell[0],cell[1],cell[2]);
            if((grid.solid[index/64]>>(index%64))&1)return 1;
            const float value=grid.density[index];
            if(value>=.8f)return 1;
            if(value>.1f) {density+=value;if(density>=.2f)return 1;}
            const float boundary=std::min({next[0],next[1],next[2]});
            if(boundary>=leave)break;
            for(int axis=0;axis<3;++axis)if(next[axis]<=boundary) {cell[axis]+=step[axis];next[axis]+=increment[axis];}
        }
        return density;
    }
    inline bool Blocked(Vec from,Vec to,std::span<const Grid> grids) {
        if(!TrajectoryPhysics::Valid(from)||!TrajectoryPhysics::Valid(to)||TrajectoryPhysics::Length(to-from)<.01f)return false;
        float total=0;
        for(const auto& grid:grids)if(std::isfinite(grid.opacity)&&grid.opacity>0) {
            total+=RayDensity(grid,from,to)*grid.opacity;if(total>=.2f)return true;
        }
        return false;
    }
    template<class Reader>
    Snapshot Capture(Reader& read,uint64_t client,uint64_t globals,int tick,uint64_t head,
                     std::span<const Source> sources,uint64_t now) {
        Snapshot out;out.capturedMs=now;out.globals=globals;out.tick=tick;
        if(!Pointer(client)||!Pointer(globals)||tick<=0||sources.size()>32)return out;
        out.sources.assign(sources.begin(),sources.end());
        struct State {
            std::array<uint8_t,HeaderSize> header{},check{};
            std::array<uint64_t,512> solid{},solidCheck{};
            std::array<uint8_t,12> effectCheck{};
            std::vector<uint8_t> cells;
            uint64_t data=0;int buffer=0;Vec center{};bool valid=false;
        };
        std::vector<State> states(sources.size());std::vector<ScatterReads::Request> requests;
        for(size_t i=0;i<sources.size();++i) {
            if(!Pointer(sources[i].entity)||!TrajectoryPhysics::Valid(sources[i].position)||!std::isfinite(sources[i].age))return out;
            requests.push_back({sources[i].entity+NativeOffset,states[i].header.data(),HeaderSize});
        }
        read.Batch(requests);
        bool complete=true;
        for(size_t i=0;i<states.size();++i) {
            auto& s=states[i];s.data=Field<uint64_t>(s.header,0x70);s.buffer=Field<int>(s.header,0x100);s.center=Field<Vec>(s.header,0xE8);
            s.valid=requests[i].success&&Pointer(s.data)&&s.buffer>=0&&s.buffer<=1&&TrajectoryPhysics::Valid(s.center)&&
                TrajectoryPhysics::Length(s.center-sources[i].position)<640;
            if(!s.valid)complete=false;
        }
        requests.clear();
        for(auto& s:states)if(s.valid) {
            s.cells.resize(CellCount*CellStride);
            requests.push_back({s.data+8,s.solid.data(),sizeof(s.solid)});
            requests.push_back({s.data+DataOffset+uint64_t(s.buffer)*CellCount*CellStride,s.cells.data(),s.cells.size()});
        }
        read.Batch(requests);
        size_t requestIndex=0;
        for(auto& s:states)if(s.valid) {s.valid=requests[requestIndex].success&&requests[requestIndex+1].success;requestIndex+=2;if(!s.valid)complete=false;}
        requests.clear();
        uint64_t endGlobals=0,endHead=0;int endTick=0;
        requests.push_back({client+off::dwGlobalVars,&endGlobals,sizeof(endGlobals)});
        requests.push_back({globals+off::gv_tickcount,&endTick,sizeof(endTick)});
        requests.push_back({client+off::dwSmokeGrenades,&endHead,sizeof(endHead)});
        for(size_t i=0;i<states.size();++i)if(states[i].valid) {
            auto& s=states[i];
            requests.push_back({sources[i].entity+NativeOffset,s.check.data(),HeaderSize});
            requests.push_back({s.data+8,s.solidCheck.data(),sizeof(s.solidCheck)});
            requests.push_back({sources[i].entity+off::m_nSmokeEffectTickBegin,s.effectCheck.data(),s.effectCheck.size()});
        }
        read.Batch(requests);
        if(!requests[0].success||!requests[1].success||!requests[2].success||endGlobals!=globals||endHead!=head||endTick<tick||int64_t(endTick)-tick>20)return out;
        out.collectionValid=true;
        requestIndex=3;
        for(size_t i=0;i<states.size();++i)if(states[i].valid) {
            const auto& s=states[i];
            if(!requests[requestIndex+2].success||Field<int>(s.effectCheck,0)!=sources[i].startTick||s.effectCheck[4]!=1)out.collectionValid=false;
            const bool stable=requests[requestIndex].success&&requests[requestIndex+1].success&&requests[requestIndex+2].success&&
                Field<uint64_t>(s.check,0x70)==s.data&&Field<int>(s.check,0x100)==s.buffer&&
                std::memcmp(s.header.data()+0xE8,s.check.data()+0xE8,sizeof(Vec))==0&&s.solid==s.solidCheck&&
                Field<int>(s.effectCheck,0)==sources[i].startTick&&s.effectCheck[4]==1;
            requestIndex+=3;
            if(!stable) {complete=false;continue;}
            Grid grid;grid.center=s.center;grid.opacity=Opacity(sources[i].age);grid.solid=s.solid;grid.density.resize(CellCount);
            bool valid=true;
            for(size_t cell=0;cell<CellCount;++cell) {
                const float value=Field<float>(s.cells,cell*CellStride);
                if(!std::isfinite(value)||std::fabs(value)>1e6f) {valid=false;break;}
                grid.density[cell]=std::clamp(value/50.f,0.f,1.f);
            }
            if(valid)out.grids.push_back(std::move(grid));else complete=false;
        }
        out.complete=complete;return out;
    }
}
