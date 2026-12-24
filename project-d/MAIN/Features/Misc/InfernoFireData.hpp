#pragma once
#include <array>
#include <cstring>
#include "InfernoRadius.hpp"

namespace InfernoFireData {
    constexpr uint64_t kCellsOffset=0x1A60;
    constexpr size_t kCellStride=0x1B0;
    using Cell=std::array<uint8_t,kCellStride>;
    template<class T> T Read(const Cell& cell,size_t offset) {
        T value{};
        if(offset<=cell.size()&&sizeof(T)<=cell.size()-offset)std::memcpy(&value,cell.data()+offset,sizeof(T));
        return value;
    }
    inline std::vector<InfernoRadius::Footprint> Decode(std::span<const Cell> cells,
        std::span<const InfernoRadius::Vec> positions,std::span<const uint8_t> burning,int count) {
        if(count<=0||count>64||positions.size()<size_t(count)||burning.size()<size_t(count)||cells.size()>64)return {};
        std::vector<InfernoRadius::Footprint> result;result.reserve(cells.size());
        for(const auto& cell:cells) {
            const auto center=Read<InfernoRadius::Vec>(cell,0);
            const int state=Read<int>(cell,0x1A0);
            if(!InfernoRadius::Valid(center)||state<0||state>4||state==3||Read<uint8_t>(cell,0x2D)!=1)continue;
            bool active=false;
            for(int i=0;i<count;++i)if(burning[i]&&
                std::hypot(double(center.x)-positions[i].x,double(center.y)-positions[i].y)<.25&&
                std::fabs(double(center.z)-positions[i].z)<.25){active=true;break;}
            if(!active||InfernoRadius::Match(center,result))continue;
            const float extent=Read<float>(cell,0x1A8),traceRadius=Read<float>(cell,0x1AC);
            if(!std::isfinite(extent)||extent<0||extent>512||!std::isfinite(traceRadius)||traceRadius<=0||traceRadius>512)continue;
            InfernoRadius::Footprint footprint{center,{}};
            bool valid=true;
            for(size_t i=0;i<footprint.reach.size();++i) {
                const float fraction=Read<float>(cell,0x38+sizeof(float)*i);
                if(!std::isfinite(fraction)||fraction<0||fraction>1){valid=false;break;}
                footprint.reach[i]=std::min(fraction*traceRadius,std::max(60.f,extent));
            }
            if(valid)result.push_back(footprint);
        }
        return result;
    }
}
