#pragma once
#include <algorithm>
#include <cmath>
#include <Menu/MenuIcons.hpp>
#include "InfernoRadius.hpp"

namespace UtilityTimerVisual {
    constexpr float kPi=3.14159265358979323846f;
    constexpr ImU32 kRing=IM_COL32(153,191,238,245);

    template<class Matrix>
    void Radius(ImDrawList* list,std::span<const InfernoRadius::Segment> outline,const Matrix& view,float width,float height) {
        if(!list)return;
        const auto projected=InfernoRadius::Project(outline,view,width,height);
        std::vector<ImVec2> path;path.reserve(projected.size()+1);
        auto same=[](ImVec2 a,ImVec2 b){return std::hypot(a.x-b.x,a.y-b.y)<.01f;};
        auto flush=[&] {
            if(path.size()<2){path.clear();return;}
            const bool closed=path.size()>2&&same(path.front(),path.back());
            if(closed)path.pop_back();
            list->AddPolyline(path.data(),int(path.size()),IM_COL32(35,190,85,235),closed?ImDrawFlags_Closed:ImDrawFlags_None,1.75f);
            path.clear();
        };
        for(const auto& edge:projected) {
            const ImVec2 a{edge.a.x,edge.a.y},b{edge.b.x,edge.b.y};
            if(!path.empty()&&!same(path.back(),a))flush();
            if(path.empty())path.push_back(a);
            path.push_back(b);
        }
        flush();
    }

    inline void Flame(ImDrawList* list,ImVec2 center,float size) {
        auto p=[&](float x,float y) {return ImVec2(center.x+x*size,center.y+y*size);};
        list->PathLineTo(p(-.08f,-.52f));
        list->PathBezierCubicCurveTo(p(.22f,-.32f),p(.16f,-.16f),p(.21f,-.04f),6);
        list->PathBezierCubicCurveTo(p(.29f,-.10f),p(.31f,-.19f),p(.29f,-.27f),5);
        list->PathBezierCubicCurveTo(p(.60f,.05f),p(.43f,.49f),p(.02f,.50f),10);
        list->PathBezierCubicCurveTo(p(-.40f,.52f),p(-.53f,.13f),p(-.28f,-.12f),8);
        list->PathBezierCubicCurveTo(p(-.29f,.06f),p(-.19f,.12f),p(-.16f,.10f),5);
        list->PathBezierCubicCurveTo(p(-.29f,-.16f),p(.01f,-.23f),p(-.08f,-.52f),8);
        list->PathFillConcave(IM_COL32(245,248,255,255));
        list->PathLineTo(p(.02f,-.04f));
        list->PathBezierCubicCurveTo(p(.04f,.13f),p(.25f,.20f),p(.15f,.36f),6);
        list->PathBezierCubicCurveTo(p(.04f,.50f),p(-.16f,.39f),p(-.12f,.25f),6);
        list->PathBezierCubicCurveTo(p(-.10f,.14f),p(.02f,.11f),p(.02f,-.04f),5);
        list->PathFillConcave(IM_COL32(31,39,48,255));
    }

    inline void Badge(ImDrawList* list,ImVec2 center,bool smoke,float fraction) {
        if(!list || !std::isfinite(fraction))return;
        fraction=std::clamp(fraction,0.f,1.f);
        constexpr float radius=12.f,stroke=1.8f;
        list->AddCircleFilled({center.x,center.y+1.f},radius+2.f,IM_COL32(0,0,0,65),40);
        list->AddCircleFilled(center,radius,IM_COL32(31,39,48,225),40);
        list->AddCircle(center,radius+.5f,IM_COL32(121,151,191,65),40,stroke);
        if(fraction>0.f) {
            list->PathArcTo(center,radius+.5f,-kPi*.5f,-kPi*.5f+2.f*kPi*fraction,48);
            list->PathStroke(kRing,ImDrawFlags_None,stroke);
        }
        if(smoke)MenuIcons::Draw(list,MenuIcons::Icon::Grenade,center,17.f,IM_COL32(245,248,255,255));
        else Flame(list,center,14.f);
    }

}
