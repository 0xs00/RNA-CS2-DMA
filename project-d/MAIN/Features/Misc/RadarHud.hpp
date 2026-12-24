#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace RadarHud
{
    struct Point { float x = 0, y = 0; };
    struct Affine
    {
        float a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
        Point Apply(Point p) const { return {a*p.x+b*p.y+x, c*p.x+d*p.y+y}; }
    };
    inline Affine Compose(const Affine& outer, const Affine& inner)
    {
        const auto t = outer.Apply({inner.x, inner.y});
        return {outer.a*inner.a+outer.b*inner.c, outer.a*inner.b+outer.b*inner.d,
                outer.c*inner.a+outer.d*inner.c, outer.c*inner.b+outer.d*inner.d, t.x, t.y};
    }
    inline bool Finite(float f) { return std::isfinite(f); }
    inline bool Range(float f, float lo, float hi) { return Finite(f) && f >= lo && f <= hi; }
    inline bool Pointer(uint64_t p) { return p >= 0x10000 && p < 0x00007FFFFFFF0000ULL; }
    template<class T, size_t N> T Field(const std::array<uint8_t,N>& bytes, size_t offset)
    {
        T value{};
        if (offset <= N && sizeof(T) <= N-offset) std::memcpy(&value, bytes.data()+offset, sizeof(T));
        return value;
    }
    struct State
    {
        bool valid = false, round = true;
        uint64_t capturedMs = 0, radar = 0, panel = 0;
        float mapX = 0, mapY = 0, scale = 0, centerX = 0, centerY = 0;
        float angle = 0, halfPanel = 0, radius = 0;
        float rootWidth = 0, rootHeight = 0;
        Affine panelToRoot;
    };
    inline bool Fresh(const State& s, uint64_t now)
    {
        return s.valid && now >= s.capturedMs && now-s.capturedMs <= 200;
    }
    inline bool Project(const State& s, Point world, Point display, Point& result)
    {
        if (!s.valid || !Finite(world.x) || !Finite(world.y) ||
            !Range(s.rootWidth,320,16384) || !Range(s.rootHeight,200,16384) ||
            !Range(display.x, 1, 32768) || !Range(display.y, 1, 32768)) return false;
        float x = (world.x-s.mapX)*s.scale-s.centerX;
        float y = (s.mapY-world.y)*s.scale-s.centerY;
        if (!Finite(x) || !Finite(y)) return false;
        const float length = std::hypot(x,y);
        if (s.round && length > s.radius) { x *= s.radius/length; y *= s.radius/length; }
        const float angle = s.angle * 0.01745329251994329577f;
        const float cosine = std::cos(angle), sine = std::sin(angle);
        Point local{cosine*x-sine*y, sine*x+cosine*y};
        if (!s.round && (std::abs(local.x)>s.radius || std::abs(local.y)>s.radius)) return false;
        result = s.panelToRoot.Apply({local.x+s.halfPanel, local.y+s.halfPanel});
        result.x *= display.x/s.rootWidth;
        result.y *= display.y/s.rootHeight;
        return Finite(result.x) && Finite(result.y);
    }

    namespace Profile
    {
        constexpr uint32_t clientStamp=0x6B04B843, clientSize=0x2996000;
        constexpr uint32_t panoramaStamp=0x6B04A82A, panoramaSize=0x630000;
        constexpr uint64_t hud=0x25CF6C8, radarVtable=0x1CDC3B0;
        constexpr uint64_t panelVtable=0x4CCFF8;
        constexpr std::array<uint64_t,7> propertyIds{
            0x5E2628, 0x5E2628, 0x5E262A, 0x5E2EA6, 0x5E2EAB, 0x5E4009, 0x5E4032
        };
    }
    enum class Status { Waiting, Unsupported, Hidden, Invalid, Ready };
    inline const char* StatusText(Status s)
    {
        switch (s) {
        case Status::Unsupported: return "CS2 build unsupported - update the HUD profile";
        case Status::Hidden: return "CS2 radar hidden / HUD changing";
        case Status::Invalid: return "Waiting for complete, valid HUD reads";
        case Status::Ready: return "Following CS2 radar - full-screen Fuser";
        default: return "Waiting for CS2 radar";
        }
    }

    template<class Read> class Reader
    {
        Read read;
        uint64_t client=0, panorama=0, radar=0;
        bool verified=false;
        std::array<uint8_t,7> ids{};
        State layout;
        uint64_t layoutAt=0, resolvedAt=0;
        template<class T> bool Get(uint64_t at, T& value)
        {
            value={};
            return Pointer(at) && read(at, &value, sizeof(value));
        }
        bool Image(uint64_t base, uint32_t stamp, uint32_t size)
        {
            std::array<uint8_t,0x1000> bytes{};
            if (!Get(base,bytes) || Field<uint16_t>(bytes,0)!=0x5A4D) return false;
            const auto nt=Field<uint32_t>(bytes,0x3C);
            return nt <= 0xF00 && Field<uint32_t>(bytes,nt)==0x4550 &&
                Field<uint16_t>(bytes,nt+4)==0x8664 && Field<uint32_t>(bytes,nt+8)==stamp &&
                Field<uint32_t>(bytes,nt+0x50)==size;
        }
        bool Resolve(uint64_t now)
        {
            uint64_t manager=0;
            std::array<uint8_t,0x20> tree{};
            if (!Get(client+Profile::hud,manager) || !Get(manager+0x258,tree)) return false;
            const auto count=Field<uint32_t>(tree,0xC)&0x7FFFFFFF;
            const auto entries=Field<uint64_t>(tree,0x10);
            int index=Field<int>(tree,0x18);
            if (!count || count>4096 || !Pointer(entries)) return false;
            for (int depth=0; depth<64; ++depth)
            {
                if (index<0 || static_cast<uint32_t>(index)>=count) return false;
                std::array<uint8_t,32> node{};
                std::array<char,64> name{};
                if (!Get(entries+uint64_t(index)*32,node) || !Get(Field<uint64_t>(node,16),name)) return false;
                if (std::find(name.begin(),name.end(),'\0')==name.end()) return false;
                const auto lower=[](unsigned char c) { return c>='A' && c<='Z' ? c+32 : c; };
                const char* wanted="CCSGO_HudRadar";
                size_t at=0;
                while (wanted[at] && name[at] && lower(wanted[at])==lower(name[at])) ++at;
                const int cmp=lower(wanted[at])-lower(name[at]);
                if (!cmp)
                {
                    const auto element=Field<uint64_t>(node,24);
                    if (!Pointer(element) || element<0x10020) return false;
                    uint64_t vtable=0;
                    if (!Get(element-0x20,vtable) || vtable!=client+Profile::radarVtable) return false;
                    if (radar!=element-0x20) layoutAt=0;
                    radar=element-0x20; resolvedAt=now;
                    return true;
                }
                index=Field<int>(node,cmp<0 ? 0 : 4);
            }
            return false;
        }
        struct Length { float value=0; int unit=1; };
        static bool Pixels(Length n, float reference, float& out)
        {
            if (!Range(n.value,-32768,32768) || (n.unit!=1 && n.unit!=2)) return false;
            out=n.unit==2 ? n.value*reference*0.01f : n.value;
            return Finite(out);
        }
        bool Layout(uint64_t panel, State& output)
        {
            struct Layer { std::array<uint8_t,0x230> data{}; uint64_t address=0; };
            std::vector<Layer> layers;
            for (int depth=0; depth<24; ++depth)
            {
                if (!Pointer(panel)) return false;
                for (const auto& seen:layers) if (seen.address==panel) return false;
                Layer layer; layer.address=panel;
                if (!Get(panel,layer.data) || Field<uint64_t>(layer.data,0)!=panorama+Profile::panelVtable) return false;
                if (!(layer.data[0x11C]&1) || (Field<uint16_t>(layer.data,0x228)&0x100)) return false;
                layers.push_back(layer);
                panel=Field<uint64_t>(layer.data,0x18);
                if (!panel) break;
            }
            if (layers.empty() || panel) return false;
            const auto& root=layers.back().data;
            output.rootWidth=Field<float>(root,0x1D0);
            output.rootHeight=Field<float>(root,0x1D4);
            if (!Range(output.rootWidth,320,16384) || !Range(output.rootHeight,200,16384)) return false;
            const float uiX=Field<float>(layers.front().data,0x1F0), uiY=Field<float>(layers.front().data,0x1F4);
            if (!Range(uiX,0.1f,8) || !Range(uiY,0.1f,8)) return false;
            output.panelToRoot={uiX,0,0,uiY,0,0};
            for (size_t i=0; i<layers.size(); ++i)
            {
                const auto& data=layers[i].data;
                const float width=Field<float>(data,0x1D0), height=Field<float>(data,0x1D4);
                if (!Range(width,1,32768) || !Range(height,1,32768)) return false;
                const float parentW=i+1<layers.size()?Field<float>(layers[i+1].data,0x1D0):output.rootWidth;
                const float parentH=i+1<layers.size()?Field<float>(layers[i+1].data,0x1D4):output.rootHeight;
                const int count=Field<int>(data,0xA0);
                if (count<0 || count>256) return false;
                std::array<uint64_t,7> properties{};
                if (count)
                {
                    std::vector<uint8_t> entries(size_t(count)*16);
                    const auto pointer=Field<uint64_t>(data,0xA8);
                    if (!Pointer(pointer) || !read(pointer,entries.data(),entries.size())) return false;
                    for (int j=0;j<count;++j) for (size_t k=0;k<ids.size();++k)
                    {
                        const auto id=ids[k];
                        const bool present=id>=192 || ((Field<uint64_t>(data,0x78+(id/64)*8)>>(id%64))&1);
                        if (present && entries[j*16]==id) std::memcpy(&properties[k],entries.data()+j*16+8,8);
                    }
                }
                float x=Field<float>(data,0x1C0), y=Field<float>(data,0x1C4);
                float extra=0, opacity=1, sx=1, sy=1, angle=0;
                Length lx{},ly{},ox{50,2},oy{50,2};
                if (properties[0] && (!Get(properties[0]+16,lx) || !Pixels(lx,parentW,extra))) return false;
                x+=extra; extra=0;
                if (properties[1] && (!Get(properties[1]+24,ly) || !Pixels(ly,parentH,extra))) return false;
                y+=extra;
                if (properties[2] && (!Get(properties[2]+16,opacity) || !Range(opacity,0.001f,1))) return false;
                if (properties[4])
                {
                    std::array<float,2> scale{};
                    if (!Get(properties[4]+16,scale)) return false;
                    sx=scale[0]; sy=scale[1];
                }
                if (properties[5] && !Get(properties[5]+16,angle)) return false;
                if (!Range(x,-32768,32768) || !Range(y,-32768,32768) ||
                    !Range(sx,0.01f,16) || !Range(sy,0.01f,16) || !Range(angle,-3600,3600)) return false;
                const float radians=angle*0.01745329251994329577f, c=std::cos(radians), s=std::sin(radians);
                Affine layer{c*sx,-s*sy,s*sx,c*sy,0,0};
                layer.x=width*0.5f-layer.a*width*0.5f-layer.b*height*0.5f;
                layer.y=height*0.5f-layer.c*width*0.5f-layer.d*height*0.5f;
                if (properties[3])
                {
                    std::array<uint8_t,0x75> transform{};
                    if (!Get(properties[3],transform) || transform[0x30]) return false;
                    std::array<float,16> m{};
                    std::memcpy(m.data(),transform.data()+0x34,64);
                    for (float f:m) if (!Range(f,-32768,32768)) return false;
                    if (m[2]!=0 || m[6]!=0 || m[8]!=0 || m[9]!=0 || m[12]!=0 || m[13]!=0 || m[15]!=1) return false;
                    if (properties[6] && (!Get(properties[6]+16,ox) || !Get(properties[6]+24,oy))) return false;
                    float originX=0,originY=0;
                    if (!Pixels(ox,width,originX) || !Pixels(oy,height,originY)) return false;
                    Affine matrix{m[0],m[1],m[4],m[5],m[3],m[7]};
                    matrix.x+=originX-matrix.a*originX-matrix.b*originY;
                    matrix.y+=originY-matrix.c*originX-matrix.d*originY;
                    layer=Compose(matrix,layer);
                }
                layer.x+=x; layer.y+=y;
                output.panelToRoot=Compose(layer,output.panelToRoot);
            }
            const auto a=output.panelToRoot.Apply({0,0}), b=output.panelToRoot.Apply({300,300});
            return Range(a.x,-output.rootWidth,output.rootWidth) && Range(a.y,-output.rootHeight,output.rootHeight) &&
                Range(b.x-a.x,10,output.rootWidth) && Range(b.y-a.y,10,output.rootHeight);
        }
    public:
        explicit Reader(Read function):read(function) {}
        Status Update(uint64_t clientBase, uint64_t panoramaBase, uint64_t now, State& out)
        {
            out={};
            if (client!=clientBase || panorama!=panoramaBase)
            {
                client=clientBase; panorama=panoramaBase; verified=false; radar=0; layoutAt=0; resolvedAt=0;
            }
            if (!Pointer(client) || !Pointer(panorama)) return Status::Waiting;
            if (!verified)
            {
                if (!Image(client,Profile::clientStamp,Profile::clientSize) ||
                    !Image(panorama,Profile::panoramaStamp,Profile::panoramaSize)) return Status::Unsupported;
                for (size_t i=0;i<ids.size();++i)
                    if (!Get(panorama+Profile::propertyIds[i],ids[i]) || ids[i]==255) return Status::Invalid;
                verified=true;
            }
            if ((!radar || now-resolvedAt>=1000) && !Resolve(now)) { radar=0; layoutAt=0; return Status::Waiting; }
            std::array<uint8_t,0x400> data{};
            float zoom=0;
            if (!Get(radar,data) || Field<uint64_t>(data,0)!=client+Profile::radarVtable ||
                !Get(radar+0x17E2C,zoom)) { radar=0; layoutAt=0; return Status::Invalid; }
            const auto container=Field<uint64_t>(data,0x330);
            uint64_t panel=0;
            if (!Pointer(container) || !Get(container+8,panel) || !Pointer(panel)) return Status::Invalid;
            if (!layoutAt || now-layoutAt>=100 || layout.panel!=panel)
            {
                State next;
                if (!Layout(panel,next)) { layoutAt=0; return Status::Hidden; }
                next.panel=panel; layout=next; layoutAt=now;
            }
            State s=layout;
            if (data[0x60]>1) return Status::Invalid;
            s.round=data[0x60]!=0; s.radar=radar;
            s.mapX=Field<float>(data,0x1F0); s.mapY=Field<float>(data,0x1F4);
            s.centerX=Field<float>(data,0x230); s.centerY=Field<float>(data,0x234);
            const float size=Field<float>(data,0x200), baseSize=Field<float>(data,0x1FC);
            if (!Range(baseSize,1,4096) || !Range(size,10,2048) || !Range(zoom,0.01f,4)) return Status::Invalid;
            s.scale=Field<float>(data,0x214)*(s.round ? zoom : size/baseSize);
            s.angle=Field<float>(data,0x23C); s.halfPanel=Field<float>(data,0x220);
            const float radiusSquared=Field<float>(data,0x218);
            if (!Range(s.mapX,-65536,65536) || !Range(s.mapY,-65536,65536) ||
                !Range(s.centerX,-32768,32768) || !Range(s.centerY,-32768,32768) ||
                !Range(s.scale,0.00001f,10) || !Range(s.angle,-3600,3600) ||
                !Range(s.halfPanel,20,1024) || !Range(radiusSquared,1,1048576) ||
                !Range(Field<float>(data,0x238),-0.001f,0.001f)) return Status::Invalid;
            s.radius=s.round ? std::sqrt(radiusSquared) : size*0.5f;
            s.capturedMs=now; s.valid=true; out=s;
            return Status::Ready;
        }
    };
}
