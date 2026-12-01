/* Bounded render-only refinement of projected water near a submitted vessel's bow. */
#pragma once
#include "Platform/WaterProjectedMesh.h"
#include "Platform/OptionalAllocation.h"
#include "Platform/WaterHullModel.h"
#include "Platform/WaterFftGeometry.h"
#include "Platform/WaterVesselWaves.h"
#include <array>
#include <map>
#include <limits>
#include <deque>
#include <list>
#include <memory>

namespace WaterBowRefinement {
using Point=WaterProjectedMesh::Point;
struct Logical { int x=0,y=0; bool operator<(const Logical &b) const { return x<b.x || (x==b.x && y<b.y); } };
struct Node { Logical logical;Point screen{},world{};int source=-1,parent=-1; };
struct Triangle { unsigned a=0,b=0,c=0;double gate=1; };
struct Topology { std::vector<Node> nodes;std::vector<Triangle> triangles; };
constexpr unsigned MaxRegions=3,RegionVertices=2730,RegionTriangles=5460;
constexpr unsigned MaxAddedVertices=MaxRegions*RegionVertices,MaxAddedTriangles=MaxRegions*RegionTriangles;
constexpr unsigned MaxTopologyNodes=10000,MaxTopologyTriangles=19000;
constexpr double CoreRadius=4,WindowRadius=6,AdmissionSeconds=.25;
inline double Saturate(double x) { return (std::max)(0.0,(std::min)(1.0,x)); }
inline double Smooth(double a,double b,double x) { const double t=Saturate((x-a)/(b-a));return t*t*(3-2*t); }
inline bool Finite(Point p) { return std::isfinite(p.x)&&std::isfinite(p.y); }

// Canonical logical edge ownership is independent of projection, demand and
// morph. Cache only that recipe; all physical coordinates, aliases and gates
// are recomputed in the original arithmetic order on every use.
struct SubdivisionEdge { unsigned lo=0,hi=0,count=0,node=0;double gate=1,amount=0; };
class SubdivisionCache {
    template<class T> using Scratch = std::vector<T, OptionalAllocation::Allocator<T>>;
    struct Entry {
        Scratch<Logical> logical;
        Scratch<std::array<unsigned,3>> triangles;
        Scratch<SubdivisionEdge> edges;
        Scratch<unsigned> edgeFor;
        size_t bytes=0;
    };
    Scratch<Entry> entries_;
    size_t bytes_=0,maxBytes_,maxEntries_,hits_=0,misses_=0;
public:
    explicit SubdivisionCache(size_t maxBytes=4u*1024u*1024u,size_t maxEntries=16):maxBytes_(maxBytes),maxEntries_(maxEntries) {}
    bool Lookup(const Topology &input,std::vector<SubdivisionEdge> &edges,std::vector<unsigned> &edgeFor) {
        for(const auto &e:entries_) {
            if(e.logical.size()!=input.nodes.size() || e.triangles.size()!=input.triangles.size()) continue;
            bool same=true;
            for(size_t i=0;i<e.logical.size();++i)
                if(e.logical[i].x!=input.nodes[i].logical.x || e.logical[i].y!=input.nodes[i].logical.y) { same=false;break; }
            if(!same) continue;
            for(size_t i=0;i<e.triangles.size();++i) {
                const auto &t=input.triangles[i];
                if(e.triangles[i]!=std::array<unsigned,3>{{t.a,t.b,t.c}}) { same=false;break; }
            }
            if(!same) continue;
            edges.assign(e.edges.begin(),e.edges.end());edgeFor.assign(e.edgeFor.begin(),e.edgeFor.end());
            for(auto &edge:edges) { edge.gate=1;edge.amount=0;edge.node=0; }
            size_t ordinal=0;
            for(const auto &t:input.triangles) for(unsigned k=0;k<3;++k) {
                auto &edge=edges[edgeFor[ordinal++]];edge.gate=(std::min)(edge.gate,t.gate);
            }
            ++hits_;return true;
        }
        ++misses_;return false;
    }
    void Store(const Topology &input,const std::vector<SubdivisionEdge> &edges,const std::vector<unsigned> &edgeFor) {
        if(!maxEntries_ || !maxBytes_) return;
        try {
        Entry entry;
        entry.logical.reserve(input.nodes.size());entry.triangles.reserve(input.triangles.size());
        for(const auto &n:input.nodes) entry.logical.push_back(n.logical);
        for(const auto &t:input.triangles) entry.triangles.push_back({{t.a,t.b,t.c}});
        entry.edges.assign(edges.begin(),edges.end());entry.edgeFor.assign(edgeFor.begin(),edgeFor.end());
        entry.bytes=entry.logical.capacity()*sizeof(Logical)+entry.triangles.capacity()*sizeof(std::array<unsigned,3>)+
            entry.edges.capacity()*sizeof(SubdivisionEdge)+entry.edgeFor.capacity()*sizeof(unsigned);
        if(entry.bytes>maxBytes_) return;
        while(!entries_.empty() && (entries_.size()>=maxEntries_ || bytes_>maxBytes_-entry.bytes)) {
            bytes_-=entries_.front().bytes;entries_.erase(entries_.begin());
        }
        const size_t addedBytes=entry.bytes;
        entries_.push_back(std::move(entry));bytes_+=addedBytes;
        } catch (const std::bad_alloc &) {
            // Recipe storage is optional; the caller already has the exact live edges.
        }
    }
    void Clear() { entries_.clear();bytes_=hits_=misses_=0; }
    size_t Hits() const { return hits_; }
    size_t Misses() const { return misses_; }
    size_t CachedBytes() const { return bytes_; }
};

// Red subdivision with shared edge samples also represents green stitches: a zero edge
// collapses to its canonical logical endpoint. Children target their CURRENT parents, so
// topology birth/death converges even after a nonlinear GPU displacement/sample operation.
// Output is atomic on rejection; independent callers may stress every edge separately.
template<class Weight> bool Subdivide(const Topology &input,const WaterProjectedMesh::Projection &projection,
    Weight weight,Topology &output,unsigned levels=2,bool lockBoundary=true, SubdivisionCache *cache=nullptr) {
    if(levels>2 || input.nodes.size()>MaxTopologyNodes || input.triangles.size()>MaxTopologyTriangles) return false;
    for(const Node &n:input.nodes) if(!Finite(n.world)||!Finite(n.screen)) return false;
    for(const Triangle &t:input.triangles) if(t.a>=input.nodes.size()||t.b>=input.nodes.size()||t.c>=input.nodes.size()||
        !std::isfinite(t.gate)||t.gate<0||t.gate>1) return false;
    Topology current=input;
    std::vector<Point> targets;targets.reserve(MaxTopologyNodes);for(const Node &n:input.nodes) targets.push_back(n.screen);
    for(unsigned level=1;level<=levels;++level) {
        if(current.triangles.size()>MaxTopologyTriangles/4) return false;
        using Edge=SubdivisionEdge;
        std::vector<Edge> edges;
        std::vector<unsigned> edgeFor;
        if(!cache || !cache->Lookup(current,edges,edgeFor)) {
        using Key=std::array<int,4>;
        struct Occurrence { Key key;unsigned lo,hi,ordinal;double gate; };
        std::vector<Occurrence> occurrences;occurrences.reserve(current.triangles.size()*3);
        for(const Triangle &t:current.triangles) {
            const unsigned p[3]={t.a,t.b,t.c};
            for(unsigned e=0;e<3;++e) {
                unsigned a=p[e],b=p[(e+1)%3];if(current.nodes[b].logical<current.nodes[a].logical) std::swap(a,b);
                const Logical x=current.nodes[a].logical,y=current.nodes[b].logical;
                occurrences.push_back({{{x.x,x.y,y.x,y.y}},a,b,unsigned(occurrences.size()),t.gate});
            }
        }
        // Canonical key order is the old map's iteration order. Preserve encounter
        // order within each key too: coincident logical edges use its last endpoints.
        std::sort(occurrences.begin(),occurrences.end(),[](const Occurrence &a,const Occurrence &b) {
            return a.key<b.key || (a.key==b.key && a.ordinal<b.ordinal);
        });
        edges.reserve(occurrences.size());
        edgeFor.resize(occurrences.size());
        for(size_t i=0;i<occurrences.size();++i) {
            const auto &o=occurrences[i];
            if(i==0 || o.key!=occurrences[i-1].key) edges.push_back(Edge{});
            Edge &edge=edges.back();edge.lo=o.lo;edge.hi=o.hi;++edge.count;
            edge.gate=(std::min)(edge.gate,o.gate);edgeFor[o.ordinal]=unsigned(edges.size()-1);
        }
            if(cache) cache->Store(current,edges,edgeFor);
        }
        if(current.nodes.size()+edges.size()>MaxTopologyNodes) return false;
        current.nodes.reserve(current.nodes.size()+edges.size());
        for(Edge &e:edges) {
            const Node lo=current.nodes[e.lo],hi=current.nodes[e.hi];
            Node node;node.logical={(lo.logical.x+hi.logical.x)/2,(lo.logical.y+hi.logical.y)/2};
            const Point target={(targets[e.lo].x+targets[e.hi].x)*.5,(targets[e.lo].y+targets[e.hi].y)*.5};
            Point finalWorld;if(!projection.Transform(target,finalWorld,true)) return false;
            const double demand=weight(level,node.logical,finalWorld);
            if(!std::isfinite(demand)||demand<0||demand>1) return false;
            e.amount=(lockBoundary&&e.count==1)?0:demand*e.gate;
            if(e.amount==0 || (lo.screen.x==hi.screen.x && lo.screen.y==hi.screen.y)) {
                node.screen=lo.screen;node.world=lo.world;node.parent=int(e.lo);
            } else {
                node.screen={lo.screen.x+(hi.screen.x-lo.screen.x)*(.5*e.amount),lo.screen.y+(hi.screen.y-lo.screen.y)*(.5*e.amount)};
                if(!projection.Transform(node.screen,node.world,true)) return false;
            }
            e.node=unsigned(current.nodes.size());current.nodes.push_back(node);targets.push_back(target);
        }
        std::vector<Triangle> triangles;triangles.reserve(current.triangles.size()*4);
        size_t edgeOrdinal=0;
        for(const Triangle &t:current.triangles) {
            const Edge &ab=edges[edgeFor[edgeOrdinal]],&bc=edges[edgeFor[edgeOrdinal+1]],&ca=edges[edgeFor[edgeOrdinal+2]];
            edgeOrdinal+=3;
            // Every parent edge must open before its children gain detail. If just one edge
            // collapses, a degenerate child's distinct logical edge can coincide with another
            // physical edge; independently splitting it would break nonlinear displaced seams.
            // The minimum fades all such coincident descendants to exact aliases continuously.
            const double gate=t.gate*(std::min)({ab.amount,bc.amount,ca.amount});
            triangles.push_back({t.a,ab.node,ca.node,gate});triangles.push_back({ab.node,t.b,bc.node,gate});
            triangles.push_back({ca.node,bc.node,t.c,gate});triangles.push_back({ab.node,bc.node,ca.node,gate});
        }
        current.triangles.swap(triangles);
    }
    output=std::move(current);return true;
}

struct Bow {
    unsigned id=0;double level=0;
    bool shoulder=false;WaterBowShoulder::Contour contour{};
    // origin is the real contact endpoint; centre is a floor/visibility probe at the end
    // of the clearance ramp, never a second displacement anchor in front of the vessel.
    Point origin{},centre{},forward{},hullCentre{};
    double sigmaAlong=0,sigmaAcross=0,amplitude=0,moving=0,reach=0;
};
inline bool MakeBow(unsigned id,const WaterHullModel::Hull &mean,const WaterHullModel::Hull &contact,double level,Bow &out,bool shoulder=WaterBowShoulder::Enabled()) {
    if(!std::isfinite(level)) return false;
    const auto &h=contact.data[0][3]>=3&&contact.data[0][3]<=12?contact:mean;
    for(unsigned row=0;row<4;++row) for(float value:h.data[row]) if(!std::isfinite(value)) return false;
    if(h.data[0][3]<3||h.data[0][3]>12||std::abs(level-h.data[0][2])>.1) return false;
    const double speed=std::hypot(h.data[2][0],h.data[2][1]);if(!(speed>double(.3f))) return false;
    Bow b;b.id=id;b.level=level;b.hullCentre={h.data[0][0],h.data[0][1]};
    b.forward={h.data[2][0]/speed,h.data[2][1]/speed};
    const double blend=Smooth(-.25,.25,b.forward.x*h.data[1][0]+b.forward.y*h.data[1][1]);
    const double x=h.data[3][0]+(h.data[3][2]-h.data[3][0])*blend,y=h.data[3][1]+(h.data[3][3]-h.data[3][1])*blend;
    b.origin={b.hullCentre.x+x*h.data[1][0]-y*h.data[1][1],b.hullCentre.y+x*h.data[1][1]+y*h.data[1][0]};
    b.centre={b.origin.x+WaterHullModel::FadeDistance*b.forward.x,b.origin.y+WaterHullModel::FadeDistance*b.forward.y};
    const auto pressure=WaterVesselWaves::BowPressure(h.data[1][3],float(speed));
    b.sigmaAlong=pressure.along;b.sigmaAcross=pressure.across;b.amplitude=pressure.amplitude;
    b.moving=Smooth(.3,14,speed);b.reach=h.data[2][3]+110;
    if(shoulder) {
        if(!WaterBowShoulder::Prepare(h,level,pressure.along,pressure.amplitude,b.contour))return false;
        b.shoulder=true;
        const auto origin=WaterBowShoulder::ToWorld(b.contour,b.contour.supportCentre);
        b.origin={origin.x,origin.y};
        // Narrowest ridge scale in every orientation, including turning/broadside motion.
        b.sigmaAlong=b.sigmaAcross=b.contour.width;
        b.centre={b.origin.x+WaterBowShoulder::ShoulderOffset*b.contour.width*b.forward.x,
            b.origin.y+WaterBowShoulder::ShoulderOffset*b.contour.width*b.forward.y};
    }
    if(!Finite(b.centre)||b.sigmaAlong<=0||b.sigmaAcross<=0||b.reach<=0) return false;
    out=b;return true;
}
struct View { WaterProjectedMesh::Projection projection;WaterProjectedMesh::Resolution resolution;double width=0,height=0;double verticalClip[3]={}; };
struct Prepared { Bow bow;Point screen{},cell{};double desiredDepth=0,heightGate=0; };
inline bool PrepareBow(const Bow &bow,const View &view,Prepared &out,double safeAmplitude=1) {
    if(!std::isfinite(view.width)||!std::isfinite(view.height)||view.width<=0||view.height<=0||
        view.resolution.columns<2||view.resolution.rows<2||!std::isfinite(safeAmplitude)||
        !Finite(bow.origin)||!Finite(bow.centre)||!Finite(bow.forward)||!Finite(bow.hullCentre)||
        !std::isfinite(bow.reach)||bow.reach<=0||
        !std::isfinite(bow.sigmaAlong)||bow.sigmaAlong<=0||!std::isfinite(bow.sigmaAcross)||bow.sigmaAcross<=0||
        !std::isfinite(bow.amplitude)||bow.amplitude<0||
        !std::isfinite(bow.moving)||bow.moving<0||bow.moving>1) return false;
    Prepared p;p.bow=bow;if(!view.projection.Transform(bow.centre,p.screen)) return false;
    const double *m=view.projection.matrix,w=m[6]*bow.centre.x+m[7]*bow.centre.y+m[8];if(w<=1e-9) return false;
    const double j[4]={(m[0]-p.screen.x*m[6])/w*view.width*.5,(m[1]-p.screen.x*m[7])/w*view.width*.5,
        (m[3]-p.screen.y*m[6])/w*view.height*.5,(m[4]-p.screen.y*m[7])/w*view.height*.5};
    const Point a={bow.sigmaAlong*(j[0]*bow.forward.x+j[1]*bow.forward.y),bow.sigmaAlong*(j[2]*bow.forward.x+j[3]*bow.forward.y)};
    const Point b={bow.sigmaAcross*(-j[0]*bow.forward.y+j[1]*bow.forward.x),bow.sigmaAcross*(-j[2]*bow.forward.y+j[3]*bow.forward.x)};
    const double xx=a.x*a.x+b.x*b.x,yy=a.y*a.y+b.y*b.y,xy=a.x*a.y+b.x*b.y;
    const double major=.5*(xx+yy+std::hypot(xx-yy,2*xy)),det=(a.x*b.y-a.y*b.x)*(a.x*b.y-a.y*b.x);
    const double minor=std::sqrt((std::max)(0.0,det/(std::max)(major,1e-20)));
    const double limit=1+view.projection.margin,step=(std::max)(limit*view.width/view.resolution.columns,limit*view.height/view.resolution.rows);
    p.desiredDepth=(std::max)(0.0,(std::min)(2.0,std::log2(3*step/(std::max)(1.665109222*minor,1e-9))));
    const double vzx=(view.verticalClip[0]-p.screen.x*view.verticalClip[2])/w*view.width*.5;
    const double vzy=(view.verticalClip[1]-p.screen.y*view.verticalClip[2])/w*view.height*.5;
    const auto probe=WaterVesselWaves::EvaluateBowPressure(
        {float(bow.sigmaAlong),float(bow.sigmaAcross),float(bow.amplitude)},WaterHullModel::FadeDistance,0);
    const double bound=WaterFftGeometry::MaxVerticalDisplacement;
    const double rawProbe=bow.shoulder?WaterBowShoulder::Evaluate(bow.contour,{bow.centre.x,bow.centre.y}).value:probe.height;
    const double height=bound*std::tanh(rawProbe/bound)*Saturate(safeAmplitude);
    p.heightGate=Smooth(.25,1,std::hypot(vzx,vzy)*height);
    // Keep the floor/visibility probe at +9, but center the fixed detail window on
    // the world pressure anchor. Its inverse horizontal map can lie on either side.
    Point anchorScreen;if(!view.projection.Transform(bow.origin,anchorScreen)) return false;
    p.cell={(anchorScreen.x/limit+1)*view.resolution.columns*.5,(anchorScreen.y/limit+1)*view.resolution.rows*.5};
    if(!Finite(p.cell)||!std::isfinite(p.desiredDepth)||!std::isfinite(p.heightGate)) return false;
    out=p;return true;
}
inline double Demand(const Prepared &p,unsigned level,Logical at,Point world,double admission=1) {
    if(level<1||level>2||!Finite(world)) return 0;
    // The fixed logical window is independent of the physical bow/rotor field.
    // Most nodes in another admitted region (and the outer extraction ring) are
    // exact zeroes; reject those before evaluating the physical inverse bounds.
    const double cellDistance=(std::max)(std::abs(at.x*.25-p.cell.x),std::abs(at.y*.25-p.cell.y));
    const double window=1-Smooth(3,CoreRadius,cellDistance);
    if(window==0) return 0;
    const double dx=world.x-p.bow.origin.x,dy=world.y-p.bow.origin.y;
    const double across=(-dx*p.bow.forward.y+dy*p.bow.forward.x)/p.bow.sigmaAcross;
    const double along=(dx*p.bow.forward.x+dy*p.bow.forward.y)/p.bow.sigmaAlong+
        WaterVesselWaves::BowCurvature*(std::sqrt(1+across*across)-1);
    // Bound the inverse image of the registered bow field without CPU FFT sampling.
    // The curved normalized profile has a global Jacobian Frobenius bound L; moving
    // by at most R can reduce its profile distance by at most R*L. Radial support
    // expands by R as well. The existing cell crop and topology budgets stay fixed.
    const double radius=WaterFftGeometry::MaxHorizontalDisplacement;
    const double lipschitz=std::sqrt(1/(p.bow.sigmaAlong*p.bow.sigmaAlong)+
        (1+WaterVesselWaves::BowCurvature*WaterVesselWaves::BowCurvature)/(p.bow.sigmaAcross*p.bow.sigmaAcross));
    const double profile=(std::max)(0.0,std::hypot(along,across)-radius*lipschitz);
    const double radial=(std::max)(0.0,std::hypot(world.x-p.bow.hullCentre.x,world.y-p.bow.hullCentre.y)-radius);
    double physical=(1-Smooth(1.5,3,profile))*(1-Smooth(p.bow.reach-30,p.bow.reach,radial));
    if(p.bow.shoulder) {
        const auto lower=WaterBowShoulder::InverseProfileLowerBounds(p.bow.contour,{world.x,world.y},radius);
        physical=(1-Smooth(WaterBowShoulder::ShoulderFadeStart,WaterBowShoulder::ShoulderFadeEnd,lower.x))*
            (1-Smooth(WaterBowShoulder::ShoulderFadeStart,WaterBowShoulder::ShoulderFadeEnd,lower.y))*
            (1-Smooth(p.bow.reach-30,p.bow.reach,radial));
    }
    return Smooth(0,1,p.desiredDepth-double(level-1))*p.heightGate*physical*window*Saturate(admission);
}
// Exact authored patch identity; no camera coordinate or transient draw index participates.
struct PatchKey { std::array<uint32_t,12> words{};uintptr_t owner=0;unsigned part=0;
    bool operator==(const PatchKey &b) const { return words==b.words&&owner==b.owner&&part==b.part; } };
inline PatchKey MakePatchKey(const Point corners[4],float level,uintptr_t owner=0,unsigned part=0) {
    PatchKey key;key.owner=owner;key.part=part;for(unsigned i=0;i<4;++i) {
        const auto p=WaterProjectedMesh::SampleKey(float(corners[i].x),float(corners[i].y),level);
        key.words[i*3]=p.x;key.words[i*3+1]=p.y;key.words[i*3+2]=p.z;
    }return key;
}
struct Active { Prepared prepared;double amount=0; };
class Admissions {
public:
    struct Slot { bool occupied=false,seen=false;PatchKey patch;Bow bow;double amount=0,previous=0; };
private:
    std::array<Slot,MaxRegions> slots{};double lastTime=0,step=0;bool initialized=false;
public:
    void Clear() { slots={};lastTime=step=0;initialized=false; }
    void Begin(double time) {
        if(!std::isfinite(time)) { Clear();return; }
        if(initialized&&time<lastTime) Clear();
        step=initialized?(std::min)(1.0,(time-lastTime)/AdmissionSeconds):0;lastTime=time;initialized=true;
        for(auto &s:slots) { s.seen=false;s.previous=s.amount;s.amount=(std::max)(0.0,s.amount-step); }
    }
    // The base keeps its existing budget. A separate fixed global reserve owns local detail;
    // this bound ensures its three regions always fit each draw's 16-bit vertex addressing.
    static size_t WorstBaseVertices() {
        return WaterProjectedMesh::VertexBound(192,128,4u*(WaterSurfaceModel::MeshCells+1));
    }
    bool Request(const PatchKey &patch,const Bow &bow,size_t patchBudget) {
        unsigned samePatch=0;Slot *empty=nullptr;
        for(auto &s:slots) {
            if(!s.occupied) { if(!empty) empty=&s;continue; }
            if(s.patch==patch) ++samePatch;
            if(s.patch==patch&&s.bow.id==bow.id) {
                // A teleport cannot move a live refinement window to unrelated geometry.
                // Retire the old window, then admit the new location from zero.
                if(std::hypot(s.bow.centre.x-bow.centre.x,s.bow.centre.y-bow.centre.y)>64) return false;
                if(!s.seen) s.amount=(std::min)(1.0,s.previous+step);s.seen=true;s.bow=bow;return true;
            }
        }
        if(!empty || patchBudget==0 || patchBudget>65535 ||
            (std::min)(patchBudget,WorstBaseVertices())+size_t(samePatch+1)*RegionVertices>65535) return false;
        empty->occupied=true;empty->seen=true;empty->patch=patch;empty->bow=bow;empty->amount=0;return true;
    }
    void End() { for(auto &s:slots) if(s.occupied&&!s.seen&&s.amount==0) s=Slot{}; }
    const std::array<Slot,MaxRegions> &Slots() const { return slots; }
};

// Protection goes to zero before any authored FFT collar, clipped-cell topology or frustum
// boundary can change eligibility. It is deliberately more conservative than FFT's seam fade.
class Protection {
    struct Line { WaterProjectedMesh::Plane world,screen;double worldScale=0,screenScale=0; };
    std::vector<Line> lines;WaterProjectedMesh::Projection projection{};
public:
    size_t CachedBytes() const { return lines.capacity()*sizeof(Line); }
    bool Prepare(const Point corners[4],const View &view) {
        lines.clear();projection=view.projection;
        const double sx=2*(1+projection.margin)/view.resolution.columns,sy=2*(1+projection.margin)/view.resolution.rows;
        auto add=[&](WaterProjectedMesh::Plane plane,bool world) {
            Line e;e.world=plane;e.worldScale=world?1/(std::max)(1e-20,std::hypot(plane.a,plane.b)):0;
            const double *m=projection.inverse;
            e.screen={plane.a*m[0]+plane.b*m[3]+plane.c*m[6],plane.a*m[1]+plane.b*m[4]+plane.c*m[7],plane.a*m[2]+plane.b*m[5]+plane.c*m[8]};
            const double length=std::hypot(e.screen.a*sx,e.screen.b*sy);e.screenScale=length>1e-12?1/length:0;lines.push_back(e);
        };
        for(unsigned i=0;i<4;++i) { const Point a=corners[i],b=corners[(i+1)%4];
            if(std::hypot(b.x-a.x,b.y-a.y)>1e-12) add({a.y-b.y,b.x-a.x,a.x*b.y-b.x*a.y},true); }
        add({projection.depth.a,projection.depth.b,projection.depth.c-projection.nearDistance},false);
        add({-projection.depth.a,-projection.depth.b,projection.farDistance-projection.depth.c},false);
        return true;
    }
    double Gate(Point world,Point screen,const View &view) const {
        double gate=1;
        for(const Line &e:lines) {
            if(e.worldScale>0) gate=(std::min)(gate,Smooth(24,36,std::abs(WaterProjectedMesh::Distance(e.world,world))*e.worldScale));
            if(e.screenScale>0) gate=(std::min)(gate,Smooth(4,6,std::abs(WaterProjectedMesh::Distance(e.screen,screen))*e.screenScale));
        }
        const double limit=1+projection.margin;
        gate=(std::min)(gate,Smooth(2,4,(limit-std::abs(screen.x))*view.resolution.columns/(2*limit)));
        gate=(std::min)(gate,Smooth(2,4,(limit-std::abs(screen.y))*view.resolution.rows/(2*limit)));
        return gate;
    }
};
// Per immutable projected mesh, shared by the admission probes and the final extraction.
// The mesh, view and authored corners must remain unchanged through the final Collect.
// Buckets contain only fresh lattice triangles. Query results are sorted back into source
// order so vertex numbering, edge ownership and replacement index order stay identical.
class CollectionCache;
class CollectionIndex {
    friend class CollectionCache;
    const WaterProjectedMesh::Mesh *mesh_;
    const View *boundView_;
    View view_;
    Protection protection_;
    std::vector<unsigned> offsets_,sources_;
    mutable std::vector<double> gates_;
    bool valid_=false;
public:
    CollectionIndex(const WaterProjectedMesh::Mesh &mesh,const View &view,const Point corners[4]):mesh_(&mesh),boundView_(&view),view_(view) {
        if(view.resolution.columns<2||view.resolution.rows<2||mesh.indices.size()%3) return;
        const size_t columns=size_t(view.resolution.columns)+1,rows=size_t(view.resolution.rows)+1;
        // Production grids are bounded at 192 x 128; reject unreasonable indexing
        // allocations rather than deriving an allocation from malformed dimensions.
        if(columns>1024 || rows>1024) return;
        const size_t cells=columns*rows;
        std::vector<unsigned> cellFor(mesh.indices.size()/3,unsigned(cells));
        offsets_.resize(cells+1);
        for(size_t i=0;i<mesh.indices.size();i+=3) {
            const unsigned ids[3]={mesh.indices[i],mesh.indices[i+1],mesh.indices[i+2]};
            for(unsigned id:ids) if(id>=mesh.vertices.size()) return;
            if(!Eligible(mesh.vertices[ids[0]])||!Eligible(mesh.vertices[ids[1]])||!Eligible(mesh.vertices[ids[2]])) continue;
            int column=view.resolution.columns,row=view.resolution.rows;
            for(unsigned id:ids) { const int slot=mesh.vertices[id].lattice;
                column=(std::min)(column,slot%(view.resolution.columns+1));row=(std::min)(row,slot/(view.resolution.columns+1)); }
            const unsigned cell=unsigned(size_t(row)*columns+column);
            cellFor[i/3]=cell;++offsets_[cell+1];
        }
        for(size_t i=1;i<offsets_.size();++i) offsets_[i]+=offsets_[i-1];
        sources_.resize(offsets_.back());auto next=offsets_;
        for(size_t i=0;i<cellFor.size();++i) if(cellFor[i]<cells) sources_[next[cellFor[i]]++]=unsigned(i);
        protection_.Prepare(corners,view);gates_.assign(mesh.vertices.size(),-1);valid_=true;
    }
    static bool Eligible(const WaterProjectedMesh::Vertex &v) {
        return v.lattice>=0&&v.boundary<0&&v.knot<0&&v.transition<0&&v.collar<0;
    }
    bool ValidFor(const WaterProjectedMesh::Mesh &mesh,const View &view) const {
        return valid_ && &mesh==mesh_ && &view==boundView_;
    }
    template<class Allocator> bool Query(const std::vector<Active> &active,std::vector<unsigned,Allocator> &selected) const {
        selected.clear();if(!valid_) return false;
        for(const Active &a:active) {
            if(!(a.amount>0 && a.prepared.heightGate>0 && a.prepared.desiredDepth>0)) continue;
            const double left=std::floor(a.prepared.cell.x-WindowRadius),right=std::floor(a.prepared.cell.x+WindowRadius);
            const double top=std::floor(a.prepared.cell.y-WindowRadius),bottom=std::floor(a.prepared.cell.y+WindowRadius);
            // Match ordered floating comparisons, including NaN and far off-screen cells.
            if(!(left<=view_.resolution.columns && right>=0 && top<=view_.resolution.rows && bottom>=0)) continue;
            const int x0=int((std::max)(0.0,left)),x1=int((std::min)(double(view_.resolution.columns),right));
            const int y0=int((std::max)(0.0,top)),y1=int((std::min)(double(view_.resolution.rows),bottom));
            for(int y=y0;y<=y1;++y) {
                const size_t row=size_t(y)*(view_.resolution.columns+1);
                // CSR buckets are contiguous across a row. One span retains the exact
                // cell/source order while avoiding an insertion check for every cell.
                selected.insert(selected.end(),sources_.begin()+offsets_[row+x0],sources_.begin()+offsets_[row+x1+1]);
            }
        }
        std::sort(selected.begin(),selected.end());selected.erase(std::unique(selected.begin(),selected.end()),selected.end());
        return true;
    }
    double Gate(unsigned id,const Node &n) const {
        double &gate=gates_[id];if(gate<0) gate=protection_.Gate(n.world,n.screen,view_);return gate;
    }
};
// Cache immutable extraction buckets and protection gates across renders. Acquire
// accepts only the renderer's untouched mutable copy of its pinned base topology.
// Binding expires at the next Acquire/Clear; no mutable draw geometry is retained.
class CollectionCache {
    struct Entry {
        std::weak_ptr<const WaterProjectedMesh::Mesh> base;
        View view;
        std::array<Point,4> corners;
        std::unique_ptr<CollectionIndex> index;
        size_t bytes=0;
    };
    std::list<Entry> entries_;
    size_t bytes_=0,maxBytes_,maxEntries_;
    static bool Same(double a,double b) { return std::memcmp(&a,&b,sizeof(double))==0; }
    static bool Same(const View &a,const View &b) {
        if(a.resolution.columns!=b.resolution.columns || a.resolution.rows!=b.resolution.rows || !Same(a.width,b.width) || !Same(a.height,b.height)) return false;
        for(unsigned i=0;i<3;++i) if(!Same(a.verticalClip[i],b.verticalClip[i])) return false;
        for(unsigned i=0;i<9;++i) if(!Same(a.projection.matrix[i],b.projection.matrix[i]) || !Same(a.projection.inverse[i],b.projection.inverse[i])) return false;
        const auto &x=a.projection,&y=b.projection;
        return Same(x.depth.a,y.depth.a) && Same(x.depth.b,y.depth.b) && Same(x.depth.c,y.depth.c) &&
            Same(x.nearDistance,y.nearDistance) && Same(x.farDistance,y.farDistance) && Same(x.margin,y.margin);
    }
public:
    explicit CollectionCache(size_t maxBytes=4u*1024u*1024u,size_t maxEntries=8):maxBytes_(maxBytes),maxEntries_(maxEntries) {}
    const CollectionIndex *Acquire(const std::shared_ptr<const WaterProjectedMesh::Mesh> &base,
        const WaterProjectedMesh::Mesh &copy,const View &view,const Point corners[4],bool *reused=nullptr) {
        if(reused) *reused=false;
        if(!base || !maxBytes_ || !maxEntries_ || base->vertices.size()!=copy.vertices.size() || base->indices.size()!=copy.indices.size()) return nullptr;
        // Validate the borrowed copy before rebinding: matching ownership alone
        // cannot authorize stale gates after a caller edits coordinates or flags.
        if(base->indices!=copy.indices) return nullptr;
        for(size_t i=0;i<copy.vertices.size();++i) {
            const auto &a=base->vertices[i],&b=copy.vertices[i];
            if(!Same(a.world.x,b.world.x) || !Same(a.world.y,b.world.y) || !Same(a.edgeParameter,b.edgeParameter) ||
                a.boundary!=b.boundary || a.knot!=b.knot || a.transition!=b.transition || a.collar!=b.collar || a.lattice!=b.lattice) return nullptr;
        }
        for(auto &e:entries_) {
            if(e.base.lock().get()!=base.get() || !Same(e.view,view)) continue;
            bool same=true;
            for(unsigned i=0;i<4;++i) if(!Same(e.corners[i].x,corners[i].x) || !Same(e.corners[i].y,corners[i].y)) same=false;
            if(!same) continue;
            e.index->mesh_=&copy;e.index->boundView_=&view;
            if(reused) *reused=true;return e.index.get();
        }
        Entry e;e.base=base;e.view=view;std::copy(corners,corners+4,e.corners.begin());
        e.index.reset(new CollectionIndex(copy,view,corners));
        if(!e.index->valid_) return nullptr;
        e.bytes=e.index->offsets_.capacity()*sizeof(unsigned)+e.index->sources_.capacity()*sizeof(unsigned)+
            e.index->gates_.capacity()*sizeof(double)+e.index->protection_.CachedBytes()+sizeof(Entry)+sizeof(CollectionIndex);
        if(e.bytes>maxBytes_) return nullptr;
        while(!entries_.empty() && (entries_.size()>=maxEntries_ || bytes_>maxBytes_-e.bytes)) { bytes_-=entries_.front().bytes;entries_.pop_front(); }
        const size_t addedBytes=e.bytes;entries_.push_back(std::move(e));bytes_+=addedBytes;return entries_.back().index.get();
    }
    void Clear() { entries_.clear();bytes_=0; }
    size_t CachedBytes() const { return bytes_; }
};
// One extraction path is shared by admission and actual tessellation. Screen-visible hulls
// alone are insufficient: another same-level polygon must not spend a region's reservation.
inline bool Collect(const WaterProjectedMesh::Mesh &mesh,const View &view,const Point corners[4],
    const std::vector<Active> &active,Topology &base,std::vector<unsigned> &sourceTriangles,
    const CollectionIndex *index=nullptr) {
    if(view.resolution.columns<2||view.resolution.rows<2||mesh.indices.size()%3||active.size()>MaxRegions) return false;
    bool indexed=index && index->ValidFor(mesh,view);
    std::vector<unsigned,OptionalAllocation::Allocator<unsigned>> selected;
    if(indexed) {
        try { indexed=index->Query(active,selected); }
        catch (const std::bad_alloc &) { indexed=false; }
        // A partial query has no authority over scalar selection or the persistent index.
        if(!indexed) selected.clear();
    }
    Protection protection;if(!indexed) protection.Prepare(corners,view);
    base.nodes.clear();base.triangles.clear();sourceTriangles.clear();
    std::vector<int> nodeFor(mesh.vertices.size(),-1);
    std::vector<double,OptionalAllocation::Allocator<double>> gates;
    if(!indexed) {
        try { gates.assign(mesh.vertices.size(),-1); }
        catch (const std::bad_alloc &) { /* original per-node Gate calculation below */ }
    }
    const size_t count=indexed?selected.size():mesh.indices.size()/3;
    for(size_t entry=0;entry<count;++entry) {
        const size_t i=(indexed?selected[entry]:entry)*3;
        const unsigned ids[3]={mesh.indices[i],mesh.indices[i+1],mesh.indices[i+2]};
        if(!indexed) {
            for(unsigned id:ids) if(id>=mesh.vertices.size()) return false;
            if(!CollectionIndex::Eligible(mesh.vertices[ids[0]])||!CollectionIndex::Eligible(mesh.vertices[ids[1]])||!CollectionIndex::Eligible(mesh.vertices[ids[2]])) continue;
            int column=view.resolution.columns,row=view.resolution.rows;
            for(unsigned id:ids) { const int slot=mesh.vertices[id].lattice;column=(std::min)(column,slot%(view.resolution.columns+1));row=(std::min)(row,slot/(view.resolution.columns+1)); }
            bool selected=false;
            for(const Active &a:active) if(a.amount>0 && a.prepared.heightGate>0 && a.prepared.desiredDepth>0 &&
                column>=std::floor(a.prepared.cell.x-WindowRadius)&&column<=std::floor(a.prepared.cell.x+WindowRadius)&&
                row>=std::floor(a.prepared.cell.y-WindowRadius)&&row<=std::floor(a.prepared.cell.y+WindowRadius)) selected=true;
            if(!selected) continue;
        }
        Triangle t;unsigned *target[3]={&t.a,&t.b,&t.c};
        for(unsigned k=0;k<3;++k) {
            const unsigned id=ids[k];const auto &v=mesh.vertices[id];
            if(nodeFor[id]<0) {
                Node n;n.source=int(id);n.world=v.world;n.logical={4*(v.lattice%(view.resolution.columns+1)),4*(v.lattice/(view.resolution.columns+1))};
                const double limit=1+view.projection.margin;
                n.screen={limit*(double(n.logical.x)*.5/view.resolution.columns-1),limit*(double(n.logical.y)*.5/view.resolution.rows-1)};
                nodeFor[id]=int(base.nodes.size());base.nodes.push_back(n);
                if(!indexed && !gates.empty()) gates[id]=protection.Gate(n.world,n.screen,view);
            }
            *target[k]=unsigned(nodeFor[id]);const Node &n=base.nodes[*target[k]];
            t.gate=(std::min)(t.gate,indexed?index->Gate(id,n):
                (!gates.empty()?gates[id]:protection.Gate(n.world,n.screen,view)));
        }
        if(base.triangles.size()>=active.size()*13u*13u*2u) return false;
        base.triangles.push_back(t);sourceTriangles.push_back(unsigned(i/3));
    }
    return true;
}
inline bool HasRefinableDemand(const WaterProjectedMesh::Mesh &mesh,const View &view,const Point corners[4],const Prepared &prepared,const CollectionIndex *index=nullptr) {
    if(!Finite(prepared.cell)||!std::isfinite(prepared.desiredDepth)||!std::isfinite(prepared.heightGate)||
        prepared.desiredDepth<=0||prepared.heightGate<=0) return false;
    Topology base;std::vector<unsigned> source;
    if(!Collect(mesh,view,corners,{{prepared,1}},base,source,index)) return false;
    struct Edge { unsigned a,b,count=1;double gate=1; };
    std::vector<Edge> occurrences;occurrences.reserve(base.triangles.size()*3);
    for(const Triangle &t:base.triangles) {
        const unsigned p[3]={t.a,t.b,t.c};
        for(unsigned i=0;i<3;++i) {
            const auto key=std::minmax(p[i],p[(i+1)%3]);
            occurrences.push_back({key.first,key.second,1,t.gate});
        }
    }
    std::sort(occurrences.begin(),occurrences.end(),[](const Edge &a,const Edge &b) {
        return a.a<b.a || (a.a==b.a && a.b<b.b);
    });
    for(size_t i=0;i<occurrences.size();) {
        Edge edge=occurrences[i++];
        while(i<occurrences.size() && occurrences[i].a==edge.a && occurrences[i].b==edge.b) {
            ++edge.count;edge.gate=(std::min)(edge.gate,occurrences[i++].gate);
        }
        if(edge.count!=2||edge.gate<=0) continue;
        const Node &a=base.nodes[edge.a],&b=base.nodes[edge.b];
        const Point screen={(a.screen.x+b.screen.x)*.5,(a.screen.y+b.screen.y)*.5};Point world;
        if(!view.projection.Transform(screen,world,true)) continue;
        if(Demand(prepared,1,{(a.logical.x+b.logical.x)/2,(a.logical.y+b.logical.y)/2},world)>0) return true;
    }
    return false;
}
struct Stats { size_t regions=0,addedVertices=0,addedTriangles=0,sourceTriangles=0;bool rejected=false; };
// A successful edit keeps all source vertices, removes these ordered triangles,
// and appends replacement triangles. No geometric results are cached here.
struct Edit { std::vector<unsigned> removed; size_t replacementIndex=0; };
inline bool Refine(WaterProjectedMesh::Mesh &mesh,const View &view,const Point corners[4],
    const std::vector<Active> &active,size_t budget,Stats &stats,
    size_t addedVertexBudget=MaxAddedVertices,size_t addedTriangleBudget=MaxAddedTriangles,
    const CollectionIndex *index=nullptr, Edit *edit=nullptr, SubdivisionCache *cache=nullptr) {
    if(edit) *edit={};
    stats={};if(active.empty()) return true;
    if(view.resolution.columns<2||view.resolution.rows<2||!std::isfinite(view.width)||!std::isfinite(view.height)||
        view.width<=0||view.height<=0) { stats.rejected=true;return false; }
    if(active.size()>MaxRegions||mesh.vertices.size()>budget||mesh.indices.size()%3) { stats.rejected=true;return false; }
    for(const Active &a:active) {
        const Prepared &p=a.prepared;
        if(!std::isfinite(a.amount)||a.amount<0||a.amount>1||!Finite(p.screen)||!Finite(p.cell)||
            !std::isfinite(p.desiredDepth)||p.desiredDepth<0||p.desiredDepth>2||
            !std::isfinite(p.heightGate)||p.heightGate<0||p.heightGate>1||
            !Finite(p.bow.origin)||!Finite(p.bow.centre)||!Finite(p.bow.forward)||
            !std::isfinite(p.bow.sigmaAlong)||p.bow.sigmaAlong<=0||!std::isfinite(p.bow.sigmaAcross)||p.bow.sigmaAcross<=0||
            !std::isfinite(p.bow.amplitude)||p.bow.amplitude<0||!Finite(p.bow.hullCentre)||!std::isfinite(p.bow.reach)||p.bow.reach<=0) {
            stats.rejected=true;return false;
        }
    }
    if(!index || !index->ValidFor(mesh,view))
        for(uint16_t source:mesh.indices) if(source>=mesh.vertices.size()) { stats.rejected=true;return false; }
    Topology base;std::vector<unsigned> sourceTriangles;
    if(!Collect(mesh,view,corners,active,base,sourceTriangles,index)) { stats.rejected=true;return false; }
    if(base.triangles.empty()) return true;
    if(base.triangles.size()>active.size()*13u*13u*2u) { stats.rejected=true;return false; }
    Topology refined;
    const auto demand=[&](unsigned level,Logical logical,Point world) {
        double result=0;for(const Active &a:active) result=(std::max)(result,Demand(a.prepared,level,logical,world,a.amount));return result;
    };
    if(!Subdivide(base,view.projection,demand,refined,2,true,cache)) { stats.rejected=true;return false; }
    std::vector<WaterProjectedMesh::Vertex> added;added.reserve(active.size()*RegionVertices);
    std::vector<uint16_t> mapped(refined.nodes.size());
    for(size_t i=0;i<refined.nodes.size();++i) {
        const Node &n=refined.nodes[i];
        if(n.source>=0) mapped[i]=uint16_t(n.source);
        else if(n.parent>=0) mapped[i]=mapped[size_t(n.parent)];
        else {
            const size_t next=mesh.vertices.size()+added.size();
            if(next>=budget||next>=65535||added.size()>=(std::min)(size_t(active.size()*RegionVertices),addedVertexBudget)) { stats.rejected=true;return false; }
            WaterProjectedMesh::Vertex v;v.world=n.world;mapped[i]=uint16_t(next);added.push_back(v);
        }
    }
    // No real new sample means exact original indices, attributes and shader work remain.
    if(added.empty()) return true;
    std::vector<uint16_t> replacement;replacement.reserve(refined.triangles.size()*3);
    for(const Triangle &t:refined.triangles) {
        const uint16_t a=mapped[t.a],b=mapped[t.b],c=mapped[t.c];
        if(a==b||b==c||c==a) continue;
        replacement.insert(replacement.end(),{a,b,c});
    }
    const size_t addedTriangles=replacement.size()/3-sourceTriangles.size();
    if(addedTriangles>(std::min)(size_t(active.size()*RegionTriangles),addedTriangleBudget)) { stats.rejected=true;return false; }
    std::vector<uint16_t> indices;indices.reserve(mesh.indices.size()+addedTriangles*3);
    size_t selected=0;
    for(size_t i=0;i<mesh.indices.size()/3;++i) {
        if(selected<sourceTriangles.size()&&sourceTriangles[selected]==i) { ++selected;continue; }
        indices.insert(indices.end(),mesh.indices.begin()+i*3,mesh.indices.begin()+i*3+3);
    }
    const size_t replacementIndex=indices.size();
    indices.insert(indices.end(),replacement.begin(),replacement.end());
    mesh.vertices.insert(mesh.vertices.end(),added.begin(),added.end());mesh.indices.swap(indices);
    stats.regions=active.size();stats.sourceTriangles=sourceTriangles.size();stats.addedVertices=added.size();stats.addedTriangles=addedTriangles;
    // The source list is already complete; tracking the edit needs no extra allocation.
    if(edit) { edit->removed=std::move(sourceTriangles);edit->replacementIndex=replacementIndex; }
    return true;
}

}
