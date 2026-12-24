#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace InfernoRadius {
    struct Vec {float x=0,y=0,z=0;};
    struct Segment {Vec a,b;};
    struct Footprint {Vec position;std::array<float,15> reach{};};
    inline const Footprint* Match(Vec p,std::span<const Footprint> footprints) {
        for(const auto& footprint:footprints)
            if(std::hypot(double(p.x)-footprint.position.x,double(p.y)-footprint.position.y)<.25&&
                std::fabs(double(p.z)-footprint.position.z)<.25)return &footprint;
        return nullptr;
    }
    inline bool Valid(Vec p) {
        return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
            std::fabs(p.x)<1000000.f&&std::fabs(p.y)<1000000.f&&std::fabs(p.z)<1000000.f;
    }
    inline std::vector<Segment> BuildFootprint(std::span<const Vec> positions,std::span<const uint8_t> burning,int count,
                                             std::span<const Footprint> footprints={}) {
        if(count<=0||count>64||positions.size()<size_t(count)||burning.size()<size_t(count))return {};
        constexpr double radius=45,epsilon=1e-7;
        constexpr double maxHeightDifference=24;
        struct Point {double x,y;};
        struct Cell {std::vector<Point> polygon;float z;double minX=0,minY=0,maxX=0,maxY=0;};
        auto cross=[](Point a,Point b,Point p) {return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);};
        auto lerp=[](Point a,Point b,double t) {return Point{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t};};
        Vec origin{};
        for(int i=0;i<count;++i)if(burning[i]){origin=positions[i];break;}
        std::vector<Cell> cells;cells.reserve(count);
        for(int i=0;i<count;++i)if(burning[i]) {
            if(!Valid(positions[i]))return {};
            const auto c=positions[i];
            bool duplicate=false;
            for(int j=0;j<i;++j)if(burning[j]&&std::fabs(double(c.z)-positions[j].z)<=maxHeightDifference&&
                std::hypot(double(c.x)-positions[j].x,double(c.y)-positions[j].y)<.001) {duplicate=true;break;}
            if(duplicate)continue;
            const Point center{double(c.x)-origin.x,double(c.y)-origin.y};
            constexpr double h=radius*.86602540378443864676;
            Cell cell{{{center.x+radius,center.y},{center.x+radius*.5,center.y+h},
                       {center.x-radius*.5,center.y+h},{center.x-radius,center.y},
                       {center.x-radius*.5,center.y-h},{center.x+radius*.5,center.y-h}},c.z};
            if(const auto* footprint=Match(c,footprints)) {
                cell.polygon.clear();cell.polygon.reserve(footprint->reach.size());
                for(size_t k=0;k<footprint->reach.size();++k) {
                    const double reach=footprint->reach[k],angle=k*(6.28318530717958647692/15.);
                    if(!std::isfinite(reach)||reach<0||reach>512)return {};
                    cell.polygon.push_back({center.x+reach*std::cos(angle),center.y+reach*std::sin(angle)});
                }
            }
            for(int j=0;j<count&&!cell.polygon.empty();++j)if(!burning[j]&&Valid(positions[j])&&
                std::fabs(double(c.z)-positions[j].z)<=maxHeightDifference) {
                const double dx=double(positions[j].x)-c.x,dy=double(positions[j].y)-c.y,d2=dx*dx+dy*dy;
                if(d2<.000001||d2>=4*radius*radius)continue;
                auto distance=[&](Point p){return d2*.5-dx*(p.x-center.x)-dy*(p.y-center.y);};
                std::vector<Point> clipped;clipped.reserve(cell.polygon.size()+1);
                Point a=cell.polygon.back();double da=distance(a);
                for(auto b:cell.polygon) {
                    const double db=distance(b);
                    if((da>=0)!=(db>=0))clipped.push_back(lerp(a,b,da/(da-db)));
                    if(db>=0)clipped.push_back(b);
                    a=b;da=db;
                }
                cell.polygon=std::move(clipped);
            }
            if(cell.polygon.size()>=3) {
                cell.minX=cell.maxX=cell.polygon.front().x;cell.minY=cell.maxY=cell.polygon.front().y;
                for(auto p:cell.polygon) {
                    cell.minX=std::min(cell.minX,p.x);cell.maxX=std::max(cell.maxX,p.x);
                    cell.minY=std::min(cell.minY,p.y);cell.maxY=std::max(cell.maxY,p.y);
                }
                cells.push_back(std::move(cell));
            }
        }
        struct Interval {double begin,end;};
        std::vector<Segment> outline;outline.reserve(cells.size()*8);
        std::vector<Interval> covered;covered.reserve(cells.size());
        for(size_t i=0;i<cells.size();++i) {
            const auto& cell=cells[i];
            for(size_t e=0;e<cell.polygon.size();++e) {
                const Point a=cell.polygon[e],b=cell.polygon[(e+1)%cell.polygon.size()];
                if(std::hypot(b.x-a.x,b.y-a.y)<.001)continue;
                covered.clear();
                for(size_t j=0;j<cells.size();++j) {
                    if(i==j||std::fabs(double(cell.z)-cells[j].z)>maxHeightDifference)continue;
                    if(std::max(a.x,b.x)<cells[j].minX-epsilon||std::min(a.x,b.x)>cells[j].maxX+epsilon||
                       std::max(a.y,b.y)<cells[j].minY-epsilon||std::min(a.y,b.y)>cells[j].maxY+epsilon)continue;
                    const auto& other=cells[j].polygon;
                    std::vector<double> cuts{0,1};cuts.reserve(other.size()+2);
                    for(size_t k=0;k<other.size();++k) {
                        const Point p=other[k],q=other[(k+1)%other.size()];
                        const double dx=b.x-a.x,dy=b.y-a.y,ex=q.x-p.x,ey=q.y-p.y,den=dx*ey-dy*ex;
                        if(std::fabs(den)>epsilon) {
                            const double t=((p.x-a.x)*ey-(p.y-a.y)*ex)/den;
                            const double u=((p.x-a.x)*dy-(p.y-a.y)*dx)/den;
                            if(t>0&&t<1&&u>=-epsilon&&u<=1+epsilon)cuts.push_back(t);
                        } else if(std::fabs(cross(a,b,p))<=epsilon) {
                            const double length2=dx*dx+dy*dy;
                            cuts.push_back(std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/length2,0.,1.));
                            cuts.push_back(std::clamp(((q.x-a.x)*dx+(q.y-a.y)*dy)/length2,0.,1.));
                        }
                    }
                    std::sort(cuts.begin(),cuts.end());
                    for(size_t k=1;k<cuts.size();++k)if(cuts[k]-cuts[k-1]>epsilon) {
                        const Point mid=lerp(a,b,(cuts[k]+cuts[k-1])*.5);
                        bool inside=false;
                        for(size_t n=0;n<other.size();++n) {
                            const auto p=other[n],q=other[(n+1)%other.size()];
                            if(std::hypot(q.x-p.x,q.y-p.y)<.0001)continue;
                            if(std::fabs(cross(p,q,mid))<=epsilon&&
                               (mid.x-p.x)*(mid.x-q.x)+(mid.y-p.y)*(mid.y-q.y)<=epsilon) {
                                const double dot=(b.x-a.x)*(q.x-p.x)+(b.y-a.y)*(q.y-p.y);
                                inside=dot<0||j<i;break;
                            }
                            if((p.y>mid.y)!=(q.y>mid.y)&&mid.x<(q.x-p.x)*(mid.y-p.y)/(q.y-p.y)+p.x)inside=!inside;
                        }
                        if(inside)covered.push_back({cuts[k-1],cuts[k]});
                    }
                }
                std::sort(covered.begin(),covered.end(),[](auto p,auto q){return p.begin<q.begin;});
                auto emit=[&](double begin,double end) {
                    if(end-begin<=epsilon)return;
                    auto world=[&](double t) {const auto p=lerp(a,b,t);return Vec{float(p.x+origin.x),float(p.y+origin.y),cell.z};};
                    const auto p=world(begin),q=world(end);
                    if(std::hypot(q.x-p.x,q.y-p.y)>.001f)outline.push_back({p,q});
                };
                double cursor=0;
                for(auto range:covered) {if(range.begin>cursor)emit(cursor,range.begin);cursor=std::max(cursor,range.end);}
                if(cursor<1)emit(cursor,1);
            }
        }
        return outline;
    }
    inline std::vector<Segment> SmoothOutline(std::span<const Segment> outline,bool exteriorOnly=false) {
        if(outline.empty())return {};
        auto distance=[](Vec a,Vec b){return std::hypot(double(a.x)-b.x,double(a.y)-b.y);};
        auto mix=[](Vec a,Vec b,double t){return Vec{float(a.x+(double(b.x)-a.x)*t),
            float(a.y+(double(b.y)-a.y)*t),float(a.z+(double(b.z)-a.z)*t)};};
        auto segmentDistance=[&](Vec p,Vec a,Vec b) {
            const double dx=double(b.x)-a.x,dy=double(b.y)-a.y,length2=dx*dx+dy*dy;
            const double t=length2>1e-12?std::clamp(((p.x-double(a.x))*dx+(p.y-double(a.y))*dy)/length2,0.,1.):0;
            return distance(p,mix(a,b,t));
        };
        std::vector<int> next(outline.size(),-1),incoming(outline.size(),0);
        for(size_t i=0;i<outline.size();++i) {
            if(!Valid(outline[i].a)||!Valid(outline[i].b))return {};
            int matches=0;double bestTurn=-4;
            for(size_t j=0;j<outline.size();++j)if(i!=j&&distance(outline[i].b,outline[j].a)<.02&&
                std::fabs(double(outline[i].b.z)-outline[j].a.z)<=24) {
                const double ax=double(outline[i].b.x)-outline[i].a.x,ay=double(outline[i].b.y)-outline[i].a.y;
                const double bx=double(outline[j].b.x)-outline[j].a.x,by=double(outline[j].b.y)-outline[j].a.y;
                const double turn=std::atan2(ax*by-ay*bx,ax*bx+ay*by);
                if(turn>bestTurn){bestTurn=turn;next[i]=int(j);}
                ++matches;
            }
            if(matches==0||(!exteriorOnly&&matches!=1))next[i]=-1;
            else ++incoming[next[i]];
        }
        for(auto& index:next)if(index>=0&&incoming[index]!=1)index=-1;
        std::vector<uint8_t> visited(outline.size());
        std::vector<Segment> result;result.reserve(outline.size()*6);
        auto emit=[&](Vec a,Vec b){if(distance(a,b)>.0001)result.push_back({a,b});};
        for(size_t start=0;start<outline.size();++start)if(!visited[start]) {
            std::vector<size_t> chain;
            int current=int(start);
            while(current>=0&&!visited[current]) {
                visited[current]=1;chain.push_back(size_t(current));current=next[current];
            }
            if(current!=int(start)||chain.size()<3) {
                if(!exteriorOnly)for(auto i:chain)result.push_back(outline[i]);
                continue;
            }
            std::vector<Vec> loop;loop.reserve(chain.size());
            for(size_t k=0;k<chain.size();++k)
                loop.push_back(mix(outline[chain[k]].a,outline[chain[(k+chain.size()-1)%chain.size()]].b,.5));
            if(exteriorOnly) {
                double area=0;
                const auto origin=loop.front();
                for(size_t k=0;k<loop.size();++k) {
                    const auto a=loop[k],b=loop[(k+1)%loop.size()];
                    area+=(double(a.x)-origin.x)*(double(b.y)-origin.y)-(double(a.y)-origin.y)*(double(b.x)-origin.x);
                }
                if(area<=.01)continue;
            }
            bool changed=true;
            while(changed&&loop.size()>3) {
                changed=false;
                for(size_t k=0;k<loop.size();++k) {
                    const auto a=loop[(k+loop.size()-1)%loop.size()],b=loop[(k+1)%loop.size()];
                    const double total=distance(a,loop[k])+distance(loop[k],b);
                    if(segmentDistance(loop[k],a,b)<.02&&std::fabs(total-distance(a,b))<.02&&
                        std::fabs(double(a.z)-loop[k].z)<.02&&std::fabs(double(b.z)-loop[k].z)<.02) {
                        loop.erase(loop.begin()+k);changed=true;break;
                    }
                }
            }
            if(exteriorOnly) {
                double perimeter=0;
                for(size_t k=0;k<loop.size();++k)perimeter+=distance(loop[k],loop[(k+1)%loop.size()]);
                const size_t samples=size_t(std::clamp(int(std::ceil(perimeter/5.)),12,2048));
                std::vector<Vec> rounded;rounded.reserve(samples);
                size_t edge=0;double offset=0;
                for(size_t k=0;k<samples;++k) {
                    const double target=perimeter*k/samples;
                    double length=distance(loop[edge],loop[(edge+1)%loop.size()]);
                    while(edge+1<loop.size()&&offset+length<target) {
                        offset+=length;++edge;length=distance(loop[edge],loop[(edge+1)%loop.size()]);
                    }
                    rounded.push_back(mix(loop[edge],loop[(edge+1)%loop.size()],length>0?(target-offset)/length:0));
                }
                auto simple=[](const std::vector<Vec>& points) {
                    auto cross=[](Vec a,Vec b,Vec p){return (double(b.x)-a.x)*(double(p.y)-a.y)-(double(b.y)-a.y)*(double(p.x)-a.x);};
                    for(size_t i=0;i<points.size();++i)for(size_t j=i+1;j<points.size();++j) {
                        if(j==i+1||(i==0&&j+1==points.size()))continue;
                        const auto a=points[i],b=points[(i+1)%points.size()],c=points[j],d=points[(j+1)%points.size()];
                        if(std::max(a.x,b.x)<std::min(c.x,d.x)||std::max(c.x,d.x)<std::min(a.x,b.x)||
                           std::max(a.y,b.y)<std::min(c.y,d.y)||std::max(c.y,d.y)<std::min(a.y,b.y))continue;
                        const double abC=cross(a,b,c),abD=cross(a,b,d),cdA=cross(c,d,a),cdB=cross(c,d,b);
                        if(abC*abD<=0&&cdA*cdB<=0)return false;
                    }
                    return true;
                };
                if(simple(rounded)) {
                    for(int pass=0;pass<3;++pass) {
                        std::vector<Vec> candidate;candidate.reserve(samples);
                        for(size_t k=0;k<samples;++k) {
                            const auto a=mix(rounded[(k+samples-2)%samples],rounded[(k+2)%samples],.5);
                            const auto b=mix(rounded[(k+samples-1)%samples],rounded[(k+1)%samples],.5);
                            candidate.push_back(mix(mix(a,b,.8),rounded[k],.375));
                        }
                        if(!simple(candidate))break;
                        rounded=std::move(candidate);
                    }
                    for(size_t k=0;k<rounded.size();++k)emit(rounded[k],rounded[(k+1)%rounded.size()]);
                    continue;
                }
            }
            std::vector<Vec> enter(loop.size()),leave(loop.size());
            for(size_t k=0;k<loop.size();++k) {
                const auto p=loop[k],a=loop[(k+loop.size()-1)%loop.size()],b=loop[(k+1)%loop.size()];
                const double before=distance(p,a),after=distance(p,b);
                double cut=std::min({18.,before*.45,after*.45});
                for(auto edge:outline) {
                    if(std::fabs(double(p.z)-(edge.a.z+edge.b.z)*.5)>24)continue;
                    if(distance(p,edge.a)<.02||distance(p,edge.b)<.02)continue;
                    const double gap=segmentDistance(p,edge.a,edge.b);
                    if(gap>.02)cut=std::min(cut,gap*.4);
                }
                enter[k]=before>0?mix(p,a,cut/before):p;
                leave[k]=after>0?mix(p,b,cut/after):p;
            }
            for(size_t k=0;k<loop.size();++k) {
                emit(leave[(k+loop.size()-1)%loop.size()],enter[k]);
                Vec previous=enter[k];
                const int steps=std::clamp(int(std::ceil((distance(enter[k],loop[k])+distance(loop[k],leave[k]))/3.)),2,12);
                for(int step=1;step<=steps;++step) {
                    const double t=double(step)/steps;
                    const auto p=mix(mix(enter[k],loop[k],t),mix(loop[k],leave[k],t),t);
                    emit(previous,p);previous=p;
                }
            }
        }
        return result;
    }
    inline std::vector<Segment> Build(std::span<const Vec> positions,std::span<const uint8_t> burning,int count,
                                      std::span<const Footprint> footprints={}) {
        if(count<=0||count>64||positions.size()<size_t(count)||burning.size()<size_t(count))return {};
        std::vector<Vec> active;active.reserve(count);
        for(int i=0;i<count;++i)if(burning[i]) {
            if(!Valid(positions[i]))return {};
            active.push_back(positions[i]);
        }
        std::sort(active.begin(),active.end(),[](Vec a,Vec b){return a.x!=b.x?a.x<b.x:a.y!=b.y?a.y<b.y:a.z<b.z;});
        std::vector<uint8_t> visited(active.size());
        std::vector<Segment> result;
        for(size_t start=0;start<active.size();++start)if(!visited[start]) {
            std::vector<size_t> group{start};visited[start]=1;
            for(size_t k=0;k<group.size();++k)for(size_t j=0;j<active.size();++j)if(!visited[j]) {
                const auto a=active[group[k]],b=active[j];
                const double xy=std::hypot(double(a.x)-b.x,double(a.y)-b.y),z=std::fabs(double(a.z)-b.z);
                auto reach=[&](Vec p) {const auto* f=Match(p,footprints);return f?double(*std::max_element(f->reach.begin(),f->reach.end())):45.;};
                if(xy<=reach(a)+reach(b)&&z<=48&&z<=16+xy*.75){visited[j]=1;group.push_back(j);}
            }
            double cx=0,cy=0,cz=0;
            std::vector<Vec> flat;flat.reserve(group.size());
            std::vector<Footprint> flatFootprints;flatFootprints.reserve(group.size());
            for(auto index:group) {
                const auto p=active[index];cx+=p.x;cy+=p.y;cz+=p.z;flat.push_back({p.x,p.y,0});
                if(const auto* footprint=Match(p,footprints)) {flatFootprints.push_back(*footprint);flatFootprints.back().position.z=0;}
            }
            cx/=group.size();cy/=group.size();cz/=group.size();
            double xx=0,xy=0,yy=0,xz=0,yz=0;
            for(auto index:group) {
                const auto p=active[index];const double x=p.x-cx,y=p.y-cy,z=p.z-cz;
                xx+=x*x;xy+=x*y;yy+=y*y;xz+=x*z;yz+=y*z;
            }
            const double regularizer=std::max(1.,xx+yy)*1e-8;
            xx+=regularizer;yy+=regularizer;
            const double determinant=xx*yy-xy*xy;
            double slopeX=(xz*yy-yz*xy)/determinant,slopeY=(yz*xx-xz*xy)/determinant;
            const double slope=std::hypot(slopeX,slopeY);
            if(slope>1.25){slopeX*=1.25/slope;slopeY*=1.25/slope;}
            const std::vector<uint8_t> lit(group.size(),1);
            auto outline=SmoothOutline(BuildFootprint(flat,lit,int(flat.size()),flatFootprints),true);
            for(auto edge:outline) {
                edge.a.z=float(cz+slopeX*(edge.a.x-cx)+slopeY*(edge.a.y-cy));
                edge.b.z=float(cz+slopeX*(edge.b.x-cx)+slopeY*(edge.b.y-cy));
                result.push_back(edge);
            }
        }
        return result;
    }
    template<class Matrix>
    std::vector<Segment> Project(std::span<const Segment> outline,const Matrix& matrix,float width,float height) {
        if(outline.empty()||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return {};
        struct Clip {double x,y,w;};
        auto transform=[&](Vec p) {return Clip{
            matrix[0][0]*double(p.x)+matrix[0][1]*double(p.y)+matrix[0][2]*double(p.z)+matrix[0][3],
            matrix[1][0]*double(p.x)+matrix[1][1]*double(p.y)+matrix[1][2]*double(p.z)+matrix[1][3],
            matrix[3][0]*double(p.x)+matrix[3][1]*double(p.y)+matrix[3][2]*double(p.z)+matrix[3][3]};};
        auto finite=[](Clip p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.w);};
        std::vector<Segment> screen;screen.reserve(outline.size());
        for(auto edge:outline) {
            const Clip a=transform(edge.a),b=transform(edge.b);
            if(!finite(a)||!finite(b))return {};
            double enter=0,leave=1;
            for(int plane=0;plane<5&&enter<=leave;++plane) {
                auto distance=[&](Clip p) {switch(plane) {
                    case 0:return p.w-.01;case 1:return p.x+p.w;case 2:return p.w-p.x;
                    case 3:return p.y+p.w;default:return p.w-p.y;
                }};
                const double da=distance(a),db=distance(b);
                if(da<0&&db<0){leave=-1;break;}
                if((da<0)!=(db<0)) {
                    const double t=da/(da-db);
                    if(da<0)enter=std::max(enter,t);else leave=std::min(leave,t);
                }
            }
            if(enter>=leave)continue;
            auto point=[&](double t) {
                const Clip p{a.x+t*(b.x-a.x),a.y+t*(b.y-a.y),a.w+t*(b.w-a.w)};
                return Vec{std::clamp(float((1+p.x/p.w)*width*.5),0.f,width),
                           std::clamp(float((1-p.y/p.w)*height*.5),0.f,height),0};
            };
            const auto p=point(enter),q=point(leave);
            if(std::hypot(p.x-q.x,p.y-q.y)>.001f)screen.push_back({p,q});
        }
        return screen;
    }
}
