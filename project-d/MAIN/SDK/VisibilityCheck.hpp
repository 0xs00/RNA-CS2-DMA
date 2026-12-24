#pragma once
#include "../Features/Misc/TrajectoryPhysics.hpp"
#include "../Dma/ScatterRead.hpp"
#include "Offsets.hpp"
#include "SmokeVisibility.hpp"
#include <span>
#include <future>
#include <memory>

namespace VisibilityCheck {
    using Vec = TrajectoryPhysics::Vec;
    using Mesh = TrajectoryPhysics::Mesh;
    inline bool Pointer(uint64_t p) { return p>=0x10000 && p<0x7FFFFFFF0000ULL; }
    inline bool Spotted(uint64_t mask, int localIndex) {
        return localIndex>=1 && localIndex<=64 && (mask & (uint64_t{1} << (localIndex-1)))!=0;
    }
    struct Limb {Vec start,end;float radius=2.f;};
    inline bool ClearRay(const Mesh& mesh,Vec eye,Vec target) {
        if(!TrajectoryPhysics::Valid(target) || (target.x==0 && target.y==0 && target.z==0) ||
           TrajectoryPhysics::Length(target-eye)<.01f)return false;
        return !mesh.Occluded(eye,target);
    }
    inline bool Visible(bool spotted, bool dormant, Vec eye, std::span<const Vec> points, const Mesh* mesh,
                        std::span<const Limb> limbs={},std::span<const SmokeVisibility::Grid> smoke={}) {
        if (dormant || !TrajectoryPhysics::Valid(eye)) return false;
        const bool geometry=mesh&&mesh->Ready();
        if(!geometry&&!spotted)return false;
        const auto clear=[&](Vec target) {
            return TrajectoryPhysics::Valid(target)&&(target.x!=0||target.y!=0||target.z!=0)&&
                TrajectoryPhysics::Length(target-eye)>=.01f&&!SmokeVisibility::Blocked(eye,target,smoke)&&
                (!geometry||ClearRay(*mesh,eye,target));
        };
        for (Vec target:points) if(clear(target))return true;
        for(const auto& limb:limbs) {
            const auto zero=[](Vec v){return v.x==0 && v.y==0 && v.z==0;};
            if(!TrajectoryPhysics::Valid(limb.start)||!TrajectoryPhysics::Valid(limb.end)||zero(limb.start)||zero(limb.end)||
               !std::isfinite(limb.radius)||limb.radius<=0||limb.radius>8)continue;
            const Vec delta=limb.end-limb.start;
            const float length=TrajectoryPhysics::Length(delta);
            if(length<1 || length>80)continue;
            const Vec direction=delta*(1.f/length);
            Vec side=TrajectoryPhysics::Unit(TrajectoryPhysics::Cross(direction,eye-limb.start));
            if(TrajectoryPhysics::Length(side)<.5f)
                side=TrajectoryPhysics::Unit(TrajectoryPhysics::Cross(direction,std::fabs(direction.z)<.9f?Vec{0,0,1}:Vec{1,0,0}));
            const Vec up=TrajectoryPhysics::Unit(TrajectoryPhysics::Cross(direction,side));
            for(float t:{0.f,.25f,.5f,.75f,1.f}) {
                const Vec center=limb.start+delta*t;
                const auto connected=[&] {return !geometry || t==0.f || ClearRay(*mesh,limb.start,center);};
                if(clear(center)&&connected())return true;
                for(Vec offset:{side*limb.radius,side*-limb.radius,up*limb.radius,up*-limb.radius}) {
                    const Vec surface=center+offset;
                    const Vec clearance=surface+offset*(.02f/limb.radius);
                    if(clear(surface)&&(!geometry||ClearRay(*mesh,center,clearance))&&connected())return true;
                }
            }
        }
        return false;
    }
    struct Sample {
        std::array<uint64_t,65> masks{};
        std::array<bool,65> maskValid{};
        Vec eye{};
        bool eyeValid=false;
        float smokeOverlay=0;
        int tick=0;
        bool smokeOverlayValid=false,tickValid=false;
    };
    template<class Reader>
    Sample Capture(Reader& read, std::span<const uint64_t> pawns, uint64_t localPawn, uint64_t localScene,
                   std::span<ScatterReads::Request> extra={},uint64_t globals=0) {
        Sample out; Vec origin{},offset{};
        std::vector<ScatterReads::Request> requests;
        std::vector<size_t> indices;
        for (size_t i=1;i<pawns.size() && i<65;++i) if(Pointer(pawns[i])) {
            indices.push_back(i);
            requests.push_back({pawns[i]+off::m_entitySpottedState+off::m_bSpottedByMask,&out.masks[i],sizeof(uint64_t)});
        }
        const size_t eyeStart=requests.size();
        const bool haveEye=Pointer(localPawn)&&Pointer(localScene);
        if(haveEye) {
            requests.push_back({localScene+off::m_vecAbsOrigin,&origin,sizeof(origin)});
            requests.push_back({localPawn+off::m_vecViewOffset,&offset,sizeof(offset)});
        }
        const size_t overlayIndex=requests.size();
        if(Pointer(localPawn))requests.push_back({localPawn+off::m_flLastSmokeOverlayAlpha,&out.smokeOverlay,sizeof(out.smokeOverlay)});
        const size_t tickIndex=requests.size();
        if(Pointer(globals))requests.push_back({globals+off::gv_tickcount,&out.tick,sizeof(out.tick)});
        const size_t extraStart=requests.size();
        requests.insert(requests.end(),extra.begin(),extra.end());
        read.Batch(requests);
        for(size_t i=0;i<extra.size();++i)extra[i].success=requests[extraStart+i].success;
        for(size_t i=0;i<indices.size();++i) out.maskValid[indices[i]]=requests[i].success;
        out.smokeOverlayValid=Pointer(localPawn)&&requests[overlayIndex].success&&std::isfinite(out.smokeOverlay)&&out.smokeOverlay>=0&&out.smokeOverlay<=1;
        out.tickValid=Pointer(globals)&&requests[tickIndex].success&&out.tick>0;
        if(haveEye && requests[eyeStart].success && requests[eyeStart+1].success &&
           TrajectoryPhysics::Valid(origin) && TrajectoryPhysics::Valid(offset) && offset.z>0 && offset.z<100 &&
           std::fabs(offset.x)<32 && std::fabs(offset.y)<32) {
            out.eye=origin+offset;out.eyeValid=true;
        }
        return out;
    }
    struct FrameSample {
        std::shared_ptr<const SmokeVisibility::Snapshot> smoke;
        Sample player;
    };
    template<class Reader>
    FrameSample CaptureFrame(Reader& read,std::span<const uint64_t> pawns,uint64_t localPawn,uint64_t localScene,
                             std::span<ScatterReads::Request> extra={},uint64_t globals=0) {
        FrameSample frame;
        frame.smoke=SmokeVisibility::Latest();
        frame.player=Capture(read,pawns,localPawn,localScene,extra,globals);
        return frame;
    }
    inline std::string MapName(const char* data,size_t length) {
        const auto end=static_cast<const char*>(std::memchr(data,0,length));
        if(!end || end==data) return {};
        std::string name(data,end);
        for(unsigned char c:name) if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='/'||c=='\\'||c=='.'||c=='-')) return {};
        const auto slash=name.find_last_of("/\\");if(slash!=std::string::npos)name.erase(0,slash+1);
        const auto dot=name.find('.');if(dot!=std::string::npos)name.resize(dot);
        if(name.size()<3 || name.size()>60 || name=="..")return {};
        return name;
    }
    template<class Reader> std::string ReadMap(Reader& read,uint64_t globals) {
        if(!Pointer(globals))return {};
        constexpr size_t count=sizeof(off::gv_map_candidates)/sizeof(off::gv_map_candidates[0]);
        std::array<uint64_t,count> pointers{};
        std::array<ScatterReads::Request,count> requests{};
        for(size_t i=0;i<count;++i)requests[i]={globals+off::gv_map_candidates[i],&pointers[i],sizeof(uint64_t)};
        read.Batch(requests);
        std::array<std::array<char,128>,count> names{};
        for(size_t i=0;i<count;++i)requests[i]={requests[i].success&&Pointer(pointers[i])?pointers[i]:globals+off::gv_map_candidates[i],names[i].data(),names[i].size()};
        read.Batch(requests);
        for(size_t i=0;i<count;++i)if(requests[i].success) {
            auto name=MapName(names[i].data(),names[i].size());if(!name.empty())return name;
        }
        return {};
    }
    class MapCache {
        std::future<std::shared_ptr<Mesh>> pending;
        std::shared_ptr<Mesh> mesh;
        std::string requested,loading;
        uint64_t nextAttempt=0;
    public:
        void Update(const std::string& map,const std::filesystem::path& folder,uint64_t now) {
            if(map!=requested) {requested=map;mesh.reset();nextAttempt=0;}
            if(pending.valid() && pending.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                auto ready=pending.get();if(loading==requested)mesh=std::move(ready);
            }
            if(requested.empty() || mesh || pending.valid() || now<nextAttempt)return;
            loading=requested;nextAttempt=now+5000;
            pending=std::async(std::launch::async,[name=loading,folder] {
                try {auto result=std::make_shared<Mesh>();if(result->Load(folder/(name+".dmcol"),name))return result;}
                catch(...) {}
                return std::shared_ptr<Mesh>{};
            });
        }
        const Mesh* Get() const {return mesh.get();}
        std::shared_ptr<const Mesh> Shared() const {return mesh;}
    };
    struct Recheck {
        Vec eye{};
        std::shared_ptr<const Mesh> mesh;
        std::shared_ptr<const SmokeVisibility::Snapshot> smoke;
        bool Clear(Vec target) const {
            if(!mesh || !mesh->Ready() || !TrajectoryPhysics::Valid(target)) return false;
            if(smoke && SmokeVisibility::Blocked(eye,target,smoke->grids)) return false;
            return ClearRay(*mesh,eye,target);
        }
        bool BulletPathHits(Vec dir,Vec bone,float radius,float* missOut=nullptr,float* depthOut=nullptr) const {
            if(!TrajectoryPhysics::Valid(dir)||!TrajectoryPhysics::Valid(bone)||!(radius>0))return false;
            if(bone.x==0 && bone.y==0 && bone.z==0)return false;
            const float depth=TrajectoryPhysics::Dot(bone-eye,dir);
            if(!(depth>1.f))return false;
            const Vec onPath=eye+dir*depth;
            const float miss=TrajectoryPhysics::Length(onPath-bone);
            if(miss>radius)return false;
            if(!Clear(onPath))return false;
            if(missOut)*missOut=miss;
            if(depthOut)*depthOut=depth;
            return true;
        }
    };
}
