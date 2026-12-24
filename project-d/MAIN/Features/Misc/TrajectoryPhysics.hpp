#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace TrajectoryPhysics
{
    inline std::string CollisionMapFor(const std::string& map) {
        if(map=="utility_overpass") return "de_overpass";
        if(map=="utility_train") return "de_train";
        return map;
    }

    struct Vec {
        float x=0,y=0,z=0;
        Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
        Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
        Vec operator*(float s) const { return {x*s,y*s,z*s}; }
        float Axis(int i) const { return i==0?x:(i==1?y:z); }
    };
    inline float Dot(Vec a,Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    inline Vec Cross(Vec a,Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
    inline float Length(Vec a) { return std::sqrt(Dot(a,a)); }
    inline bool Valid(Vec v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&std::fabs(v.x)<1e6f&&std::fabs(v.y)<1e6f&&std::fabs(v.z)<1e6f; }
    inline Vec Unit(Vec v) { const float n=Length(v); return n>1e-8f?v*(1.f/n):Vec{}; }
    struct Triangle { Vec a,b,c; };
    struct Hit { float fraction=1.f; Vec end{},normal{}; };
    struct Bounds {
        Vec low{1e30f,1e30f,1e30f}, high{-1e30f,-1e30f,-1e30f};
        void Add(Vec p) { low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)}; }
        bool Intersects(Vec start,Vec delta,float limit) const {
            float entryTime=0,exitTime=limit;
            for(int i=0;i<3;++i) {
                const float p=start.Axis(i),d=delta.Axis(i),lo=low.Axis(i)-.001f,hi=high.Axis(i)+.001f;
                if(std::fabs(d)<1e-8f) { if(p<lo||p>hi) return false; continue; }
                float a=(lo-p)/d,b=(hi-p)/d; if(a>b) std::swap(a,b);
                entryTime=std::max(entryTime,a); exitTime=std::min(exitTime,b); if(entryTime>exitTime) return false;
            }
            return true;
        }
    };
    class Mesh {
        struct Node { Bounds box; uint32_t first=0,count=0,left=0,right=0; };
        std::vector<Triangle> triangles;
        std::vector<Node> nodes;
        static float IntersectionFraction(Vec start,Vec delta,const Triangle& t) {
            const Vec e1=t.b-t.a,e2=t.c-t.a;
            const Vec p=Cross(delta,e2);const float det=Dot(e1,p);
            if(std::fabs(det)<1e-8f)return 1.f;
            const float inv=1.f/det;const Vec s=start-t.a;
            const float u=Dot(s,p)*inv;if(u<-.00001f||u>1.00001f)return 1.f;
            const Vec q=Cross(s,e1);const float v=Dot(delta,q)*inv;
            if(v<-.00001f||u+v>1.00001f)return 1.f;
            const float f=Dot(e2,q)*inv;return f>=0&&f<1.f?f:1.f;
        }
        uint32_t BuildNode(uint32_t first,uint32_t count) {
            const auto index=static_cast<uint32_t>(nodes.size()); nodes.emplace_back();
            Bounds box,centers;
            for(uint32_t i=first;i<first+count;++i) {
                const auto& t=triangles[i]; box.Add(t.a);box.Add(t.b);box.Add(t.c);
                centers.Add((t.a+t.b+t.c)*(1.f/3.f));
            }
            nodes[index].box=box;
            if(count<=8) { nodes[index].first=first;nodes[index].count=count;return index; }
            const Vec extent=centers.high-centers.low;
            const int axis=extent.x>extent.y?(extent.x>extent.z?0:2):(extent.y>extent.z?1:2);
            const uint32_t half=count/2;
            std::nth_element(triangles.begin()+first,triangles.begin()+first+half,triangles.begin()+first+count,
                [axis](const Triangle& a,const Triangle& b){return (a.a+a.b+a.c).Axis(axis)<(b.a+b.b+b.c).Axis(axis);});
            const uint32_t left=BuildNode(first,half),right=BuildNode(first+half,count-half);
            nodes[index].left=left;nodes[index].right=right;return index;
        }
    public:
        bool Build(std::vector<Triangle> input) {
            triangles.clear();nodes.clear();
            if(input.empty()||input.size()>4000000) return false;
            for(const auto& t:input) if(!Valid(t.a)||!Valid(t.b)||!Valid(t.c)) return false;
            triangles=std::move(input); nodes.reserve(triangles.size()/2+1);
            BuildNode(0,static_cast<uint32_t>(triangles.size()));return true;
        }
        bool Load(const std::filesystem::path& file,const std::string& map) {
            triangles.clear();nodes.clear();
            std::ifstream stream(file,std::ios::binary); if(!stream) return false;
            char magic[8]{},name[64]{};uint32_t version=0,count=0;
            stream.read(magic,8);stream.read(reinterpret_cast<char*>(&version),4);
            stream.read(reinterpret_cast<char*>(&count),4);stream.read(name,64);
            if(!stream||std::memcmp(magic,"DMTJCOL1",8)||version!=1||!count||count>4000000||
                !std::memchr(name,0,64)||std::string(name)!=map) return false;
            static_assert(sizeof(Triangle)==36);
            const auto length=static_cast<uint64_t>(count)*sizeof(Triangle);
            if(std::filesystem::file_size(file)!=80+length) return false;
            std::vector<Triangle> input(count);
            stream.read(reinterpret_cast<char*>(input.data()),static_cast<std::streamsize>(length));
            return stream.good()&&Build(std::move(input));
        }
        bool Ready() const { return !nodes.empty(); }
        size_t Count() const { return triangles.size(); }
        bool Occluded(Vec start,Vec end) const {
            if(!Ready()||!Valid(start)||!Valid(end))return false;
            const Vec delta=end-start;
            std::array<uint32_t,64> stack{};int top=1;
            while(top) {
                const auto& node=nodes[stack[--top]];
                if(!node.box.Intersects(start,delta,1.f))continue;
                if(!node.count) {stack[top++]=node.right;stack[top++]=node.left;continue;}
                for(uint32_t i=node.first;i<node.first+node.count;++i)
                    if(IntersectionFraction(start,delta,triangles[i])<1.f)return true;
            }
            return false;
        }
        Hit Trace(Vec start,Vec end) const {
            Hit hit;hit.end=end;
            if(!Ready()||!Valid(start)||!Valid(end)) return hit;
            const Vec delta=end-start;
            std::array<uint32_t,64> stack{};int top=1;
            while(top) {
                const auto& node=nodes[stack[--top]];
                if(!node.box.Intersects(start,delta,hit.fraction)) continue;
                if(!node.count) { stack[top++]=node.right;stack[top++]=node.left;continue; }
                for(uint32_t i=node.first;i<node.first+node.count;++i) {
                    const auto& t=triangles[i];
                    const float f=IntersectionFraction(start,delta,t);if(f>=hit.fraction)continue;
                    hit.fraction=f;hit.end=start+delta*f;hit.normal=Unit(Cross(t.b-t.a,t.c-t.a));
                    if(Dot(hit.normal,delta)>0)hit.normal=hit.normal*-1.f;
                }
            }
            return hit;
        }
    };
    struct Input { Vec eye{},velocity{};float pitch=0,yaw=0,strength=1;int type=0;Vec center{}; };
    struct Result { std::vector<Vec> path,bounces;bool ended=false; };    inline Result Simulate(const Mesh& mesh,const Input& in)
    {
        Result result;
        if(!mesh.Ready()||!Valid(in.eye)||!Valid(in.velocity)||Length(in.velocity)>5000||
            !std::isfinite(in.pitch)||!std::isfinite(in.yaw)||!std::isfinite(in.strength)||
            std::fabs(in.pitch)>180||std::fabs(in.yaw)>36000||in.type<43||in.type>48) return result;
        constexpr float tick=1.f/64.f,gravity=320.f,elasticity=.45f,pi=3.14159265358979323846f,hull=2.02f;
        float pitch=in.pitch;if(pitch>90)pitch-=360;else if(pitch< -90)pitch+=360;
        pitch-=(90.f-std::fabs(pitch))*10.f/90.f;
        float strength=std::clamp(in.strength,0.f,1.f);
        if(std::fabs(strength-.5f)<=.1f)strength=.5f;
        const float p=pitch*pi/180.f,y=in.yaw*pi/180.f;
        const Vec dir{std::cos(p)*std::cos(y),std::cos(p)*std::sin(y),-std::sin(p)};
        Vec start=in.eye;start.z+=strength*12.f-12.f;
        const Vec target=start+dir*16.f;
        const bool haveCenter=Valid(in.center)&&Length(in.center)>1.f&&Length(in.center-in.eye)<128.f;
        const Vec from=haveCenter?in.center:start;
        const Hit launch=mesh.Trace(from,target);
        Vec pos=launch.fraction<1.f?launch.end-Unit(target-from)*hull:target;
        Vec velocity=dir*(675.f*(.7f*strength+.3f))+in.velocity*1.25f;
        result.path.reserve(513);result.path.push_back(pos);result.bounces.reserve(16);
        const bool fire=in.type==46||in.type==48;
        for(int i=0;i<512;++i) {
            Vec move=velocity*tick;move.z-=.5f*gravity*tick*tick;velocity.z-=gravity*tick;
            if(Length(move)<.01f) {result.ended=true;break;}
            const Hit hit=mesh.Trace(pos,pos+move);pos=hit.end;
            if(hit.fraction<1.f) {
                velocity=(velocity-hit.normal*(2.f*Dot(velocity,hit.normal)))*elasticity;
                pos=pos+hit.normal*.5f;result.bounces.push_back(pos);
                if(hit.normal.z>.7f&&(fire||Length(velocity)<20.f)) result.ended=true;
            }
            result.path.push_back(pos);
            const float time=(i+1)*tick;
            if(((in.type==43||in.type==44)&&time>=1.625f)||(fire&&time>=2.125f))result.ended=true;
            if(result.ended)break;
        }
        return result;
    }
}
