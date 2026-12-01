#include "Platform/WaterRotorPreparedReuse.h"
#include "../GameEngine/Include/Common/Errors.h"
#include "Platform/WaterWaveCage.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#define CHECK(x) do {if(!(x)){std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
static unsigned refuseAllocation = 0, allocationDelay = 0;
static unsigned refuseOptionalAllocation = 0, optionalDelay = 0, optionalRefusalsLeft = 0, optionalAllocations = 0;
void *operator new(std::size_t bytes) {
    if(refuseAllocation && allocationDelay) --allocationDelay;
    else if(refuseAllocation) {const unsigned kind=refuseAllocation;refuseAllocation=0;if(kind==1)throw std::bad_alloc();throw ERROR_OUT_OF_MEMORY;}
    if(void *p=std::malloc(bytes?bytes:1))return p;
    throw std::bad_alloc();
}
void *operator new(std::size_t bytes, const std::nothrow_t &) noexcept {
    ++optionalAllocations;
    if(refuseOptionalAllocation && optionalDelay) --optionalDelay;
    else if(refuseOptionalAllocation) {
        refuseAllocation=refuseOptionalAllocation;
        if(!--optionalRefusalsLeft) refuseOptionalAllocation=0;
    }
    try { return ::operator new(bytes); } catch (...) { return nullptr; }
}
void operator delete(void *p, const std::nothrow_t &) noexcept {std::free(p);}
void operator delete(void *p) noexcept {std::free(p);}
void operator delete(void *p,std::size_t) noexcept {std::free(p);}
using namespace WaterBowRefinement;
using WaterProjectedMesh::Mesh;
using WaterRotorPreparedReuse::Key;
View view() {
    View v;v.projection={ { .004,0,0,0,.004,0,0,0,1 },{0},{0,0,1},.1,1000,.12 };
    CHECK(v.projection.Prepare());v.resolution={40,40};v.width=1280;v.height=720;v.verticalClip[1]=.01;return v;
}
Active active(const View &v,double peak,double x=-120) {
    Bow b;b.origin=b.centre=b.hullCentre={x,0};b.forward={1,0};b.sigmaAlong=b.sigmaAcross=8;
    b.amplitude=peak;b.moving=1;b.reach=128;b.level=10;
    Active a;CHECK(PrepareBow(b,v,a.prepared));a.amount=1;
    a.prepared.heightGate=Smooth(.25,1,3.6*peak);return a;
}
Key key(const View &v,const Point corners[4],const std::vector<Active>&a,
    size_t probe=2,size_t budget=60000,unsigned flags=7,uint64_t revision=5) {
    Key k;CHECK(k.Active(a));k.View(v,corners);k.Integer(probe);k.Integer(budget);k.Integer(flags);k.Integer(revision);return k;
}
Mesh pipeline(const Mesh &base,const View &v,const Point corners[4],const std::vector<Active>&a,
    Stats &stats,size_t &refinedVertices,size_t &refinedTriangles) {
    Mesh m=base;CHECK(Refine(m,v,corners,a,60000,stats));CHECK(!stats.rejected);
    refinedVertices=m.vertices.size();refinedTriangles=m.indices.size()/3;
    std::vector<uint8_t> heights(65*65);
    for(unsigned y=0;y<65;++y)for(unsigned x=0;x<65;++x)heights[y*65+x]=uint8_t((std::max)(0.,8.+(double(x)-20.)*.4));
    CHECK(WaterTerrainCulling::CullDryTriangles(m,heights.data(),65,65,20,10,1,10,6,5));
    const auto depth=[&](Point p){return 10-WaterWaveCage::Height(heights.data(),65,65,20,10,1,float(p.x),float(p.y));};
    CHECK(WaterWaveCageMesh::ClipRestWaterline(m,depth,[](Point){return true;}));CHECK(WaterTerrainCulling::CompactVertices(m));return m;
}
WaterRotorPreparedReuse::Result store(WaterRotorPreparedReuse::Cache &cache,
    const std::shared_ptr<const Mesh> &base,const Key &key,const Mesh &mesh,
    const Stats &stats,size_t vertices,size_t triangles) {
    cache.Find(base,key);cache.Find(base,key);
    Mesh owned=mesh;const auto *allocation=owned.vertices.data();
    auto result=cache.StoreOwned(base,key,owned,stats,vertices,triangles);
    if(result) {CHECK(owned.vertices.empty());CHECK(result.mesh->vertices.data()==allocation);}
    return result;
}
bool sameTopology(const Topology &a,const Topology &b) {
    if(a.nodes.size()!=b.nodes.size() || a.triangles.size()!=b.triangles.size()) return false;
    for(size_t i=0;i<a.nodes.size();++i) {
        const auto &x=a.nodes[i],&y=b.nodes[i];
        if(x.logical.x!=y.logical.x || x.logical.y!=y.logical.y || x.source!=y.source || x.parent!=y.parent ||
            !WaterRotorPreparedReuse::SameDouble(x.world.x,y.world.x) || !WaterRotorPreparedReuse::SameDouble(x.world.y,y.world.y) ||
            !WaterRotorPreparedReuse::SameDouble(x.screen.x,y.screen.x) || !WaterRotorPreparedReuse::SameDouble(x.screen.y,y.screen.y)) return false;
    }
    for(size_t i=0;i<a.triangles.size();++i) {
        const auto &x=a.triangles[i],&y=b.triangles[i];
        if(x.a!=y.a || x.b!=y.b || x.c!=y.c || !WaterRotorPreparedReuse::SameDouble(x.gate,y.gate)) return false;
    }
    return true;
}
int main() {
    const auto v=view();const Point corners[4]={{-250,-250},{250,-250},{250,250},{-250,250}};
    Mesh raw;CHECK(WaterProjectedMesh::Build(corners,v.projection,v.resolution,raw));
    auto base=std::make_shared<const Mesh>(raw);WaterRotorPreparedReuse::Cache cache;
    std::vector<Active>a={active(v,1)},b={active(v,9)};
    CHECK(a[0].prepared.bow.amplitude!=b[0].prepared.bow.amplitude && a[0].prepared.heightGate==1 && b[0].prepared.heightGate==1);
    CHECK(key(v,corners,a)==key(v,corners,b));
    Stats sa,sb;size_t va,ta,vb,tb;const auto ma=pipeline(*base,v,corners,a,sa,va,ta),mb=pipeline(*base,v,corners,b,sb,vb,tb);
    CHECK(sa.addedVertices>0 && WaterRotorPreparedReuse::SameMesh(ma,mb));
    const auto ka=key(v,corners,a);CHECK(store(cache,base,ka,ma,sa,va,ta));
    auto hit=cache.Find(base,key(v,corners,b));CHECK(bool(hit));CHECK(WaterRotorPreparedReuse::SameMesh(*hit.mesh,mb));
    CHECK(hit.stats.addedVertices==sb.addedVertices && hit.refinedVertices==vb && hit.refinedTriangles==tb);
    // Unsaturated gates, origin shifts, widths, admissions and active order all miss.
    for(auto changed:{active(v,.12),active(v,.18),active(v,1,-119)}) {
        CHECK(!(ka==key(v,corners,{changed})));CHECK(!cache.Find(base,key(v,corners,{changed})));
    }
    auto widths=a;widths[0].prepared.bow.sigmaAcross+=.001;CHECK(!(ka==key(v,corners,widths)));
    auto admission=a;admission[0].amount=.999;CHECK(!(ka==key(v,corners,admission)));
    const std::vector<Active>ordered={active(v,1,-120),active(v,1,100)},reversed={ordered[1],ordered[0]};
    CHECK(!(key(v,corners,ordered)==key(v,corners,reversed)));
    CHECK(!cache.Find(base,key(v,corners,a,3)));CHECK(!cache.Find(base,key(v,corners,a,2,59999)));
    CHECK(!cache.Find(base,key(v,corners,a,2,60000,6)));CHECK(!cache.Find(base,key(v,corners,a,2,60000,7,6)));
    auto camera=v;camera.projection.matrix[2]+=.0001;CHECK(camera.projection.Prepare());CHECK(!cache.Find(base,key(camera,corners,a)));
    // Equal counts and even equal bytes do not establish immutable ownership.
    auto changedBase=raw;changedBase.vertices[0].world.x+=.00001;
    CHECK(changedBase.vertices.size()==raw.vertices.size() && changedBase.indices.size()==raw.indices.size());
    auto other=std::make_shared<const Mesh>(changedBase);CHECK(!cache.Find(other,ka));
    other=std::make_shared<const Mesh>(raw);CHECK(!cache.Find(other,ka));
    auto sameCounts=ma;sameCounts.vertices[0].world.x+=.00001;CHECK(!WaterRotorPreparedReuse::SameMesh(ma,sameCounts));
    sameCounts=ma;if(!sameCounts.indices.empty())std::swap(sameCounts.indices[0],sameCounts.indices[1]);CHECK(!WaterRotorPreparedReuse::SameMesh(ma,sameCounts));
    auto unsupported=a;unsupported[0].prepared.bow.shoulder=true;Key reject;CHECK(!reject.Active(unsupported));
    unsupported=a;unsupported[0].prepared.bow.amplitude=std::numeric_limits<double>::quiet_NaN();CHECK(!reject.Active(unsupported));
    unsupported=a;unsupported[0].prepared.heightGate=std::numeric_limits<double>::infinity();CHECK(!reject.Active(unsupported));
    CHECK(cache.Bytes()>0 && cache.Bytes()<8u*1024u*1024u);
    cache.Clear();CHECK(!cache.Find(base,ka));CHECK(WaterRotorPreparedReuse::SameMesh(*hit.mesh,ma));
    // A pinned former result blocks another cache allocation until its draw retires.
    CHECK(!store(cache,base,ka,ma,sa,va,ta));hit={};
    CHECK(store(cache,base,ka,ma,sa,va,ta));base.reset();CHECK(!cache.Find(std::make_shared<const Mesh>(raw),ka));
    // Continuously replaced immutable bases never allocate retained output meshes.
    WaterRotorPreparedReuse::Cache changing;
    for(unsigned i=0;i<8;++i) {
        auto next=std::make_shared<const Mesh>(raw);Mesh ordinary=ma;
        CHECK(!changing.Find(next,ka));CHECK(!changing.StoreOwned(next,ka,ordinary,sa,va,ta));
        CHECK(WaterRotorPreparedReuse::SameMesh(ordinary,ma));CHECK(changing.Bytes()==0);
    }
    auto stable=std::make_shared<const Mesh>(raw);changing.Find(stable,ka);changing.Find(stable,ka);
    Mesh ordinary=ma;const auto *allocation=ordinary.vertices.data();
    for(unsigned kind : {1u,2u}) {
        refuseAllocation=kind;CHECK(!changing.StoreOwned(stable,ka,ordinary,sa,va,ta));CHECK(!refuseAllocation);
        CHECK(ordinary.vertices.data()==allocation && WaterRotorPreparedReuse::SameMesh(ordinary,ma));CHECK(changing.Bytes()==0);
    }
    const auto moved=changing.StoreOwned(stable,ka,ordinary,sa,va,ta);
    CHECK(moved && moved.mesh->vertices.data()==allocation && ordinary.vertices.empty());
    // Enter the real indexed Collect path, including partially filled Query scratch.
    CollectionCache queryCache;const auto *queryIndex=queryCache.Acquire(stable,raw,v,corners);
    CHECK(queryIndex && queryIndex->ValidFor(raw,v));const size_t queryCacheBytes=queryCache.CachedBytes();
    Topology scalarTopology;std::vector<unsigned> scalarSources;
    CHECK(Collect(raw,v,corners,a,scalarTopology,scalarSources));CHECK(!scalarSources.empty());
    // Row-span queries retain scalar source ordering across overlaps, clipped row
    // ranges, empty demand and nonfinite/far-offscreen selection windows.
    std::vector<std::vector<Active>> queryCases={a,{a[0],a[0]},{a[0],active(v,1,100)}};
    for(Point cell : {Point{-5.5,0},Point{40.5,40},Point{20,20},Point{1e100,-1e100},
        Point{std::numeric_limits<double>::quiet_NaN(),10}}) {
        auto changed=a[0];changed.prepared.cell=cell;queryCases.push_back({changed});
    }
    auto inactive=a[0];inactive.amount=0;queryCases.push_back({inactive});
    for(const auto &selection:queryCases) {
        Topology expected,actual;std::vector<unsigned> expectedSources,actualSources,queried;
        CHECK(Collect(raw,v,corners,selection,expected,expectedSources));
        CHECK(queryIndex->Query(selection,queried) && queried==expectedSources);
        CHECK(Collect(raw,v,corners,selection,actual,actualSources,queryIndex));
        CHECK(actualSources==expectedSources && sameTopology(actual,expected));
    }
    unsigned queryAllocations=0;
    {
        std::vector<unsigned,OptionalAllocation::Allocator<unsigned>> selected;
        const unsigned before=optionalAllocations;
        CHECK(queryIndex->Query(a,selected));queryAllocations=optionalAllocations-before;
        CHECK(selected==decltype(selected)(scalarSources.begin(),scalarSources.end()));
    }
    CHECK(queryAllocations>1); // exercise refusal after a query has already selected sources
    for(unsigned kind : {1u,2u}) {
        for(unsigned delay=0;delay<queryAllocations;++delay) {
            Topology actual;std::vector<unsigned> sources;
            refuseOptionalAllocation=kind;optionalDelay=delay;optionalRefusalsLeft=1;
            CHECK(Collect(raw,v,corners,a,actual,sources,queryIndex));
            CHECK(!refuseOptionalAllocation && !refuseAllocation && !optionalRefusalsLeft);
            CHECK(sources==scalarSources && sameTopology(actual,scalarTopology));
            CHECK(queryCache.CachedBytes()==queryCacheBytes && queryIndex->ValidFor(raw,v));
        }
        for(bool indexed : {false,true}) {
            Topology actual;std::vector<unsigned> sources;
            // Indexed mode refuses Query and then the scalar gate memo; scalar mode refuses only the memo.
            refuseOptionalAllocation=kind;optionalDelay=0;optionalRefusalsLeft=indexed?2:1;
            CHECK(Collect(raw,v,corners,a,actual,sources,indexed?queryIndex:nullptr));
            CHECK(!refuseOptionalAllocation && !refuseAllocation && !optionalRefusalsLeft);
            CHECK(sources==scalarSources && sameTopology(actual,scalarTopology));
        }
        Stats actualStats,expectedStats;Edit edit;Mesh actual=raw,expected=raw;
        CollectionIndex actualIndex(actual,v,corners);
        refuseOptionalAllocation=kind;optionalDelay=0;optionalRefusalsLeft=2;
        CHECK(Refine(actual,v,corners,a,60000,actualStats,MaxAddedVertices,MaxAddedTriangles,&actualIndex,&edit));
        CHECK(!refuseOptionalAllocation && !optionalRefusalsLeft);
        CHECK(Refine(expected,v,corners,a,60000,expectedStats));
        CHECK(WaterRotorPreparedReuse::SameMesh(actual,expected));
        CHECK(actualStats.sourceTriangles==expectedStats.sourceTriangles && actualStats.addedVertices==expectedStats.addedVertices &&
            actualStats.addedTriangles==expectedStats.addedTriangles && actualStats.regions==expectedStats.regions && actualStats.rejected==expectedStats.rejected);
        CHECK(edit.removed==scalarSources && edit.replacementIndex==raw.indices.size()-scalarSources.size()*3);
        Topology retried;std::vector<unsigned> retriedSources;
        CHECK(Collect(raw,v,corners,a,retried,retriedSources,queryIndex));
        CHECK(retriedSources==scalarSources && sameTopology(retried,scalarTopology));
    }
    // Production reserves optional source IDs before cull compaction. Failure
    // disables cull/shore proof reuse together and still completes ordinary preparation.
    for(unsigned kind : {1u,2u}) {
        Stats stats;Edit edit;Mesh actual=raw;
        CHECK(Refine(actual,v,corners,a,60000,stats,MaxAddedVertices,MaxAddedTriangles,nullptr,&edit));
        std::vector<uint8_t> heights(65*65);
        for(unsigned y=0;y<65;++y)for(unsigned x=0;x<65;++x)heights[y*65+x]=uint8_t((std::max)(0.,8.+(double(x)-20.)*.4));
        WaterPreparedMeshCache::StaticCache staticCache;WaterPreparedMeshCache::StaticCache::Key staticKey;
        staticKey.heights=heights.data();staticKey.support=heights.data();staticKey.width=staticKey.height=65;
        staticKey.border=20;staticKey.spacing=10;staticKey.heightScale=1;staticKey.level=10;
        staticKey.verticalBound=6;staticKey.horizontalBound=5;
        auto prepared=staticCache.Prepare(stable,staticKey);CHECK(prepared);
        const size_t retainedBytes=staticCache.CachedBytes();std::vector<unsigned> vertexSources;
        refuseAllocation=kind;
        bool useStatic=OptionalAllocation::Try<ErrorCode,ERROR_OUT_OF_MEMORY>([&] {
            vertexSources.reserve(actual.vertices.size());return true;
        });
        CHECK(!useStatic && !refuseAllocation && vertexSources.empty());
        WaterTerrainCulling::StaticPreparation cull;
        cull.proofs=useStatic?prepared.triangles:nullptr;cull.removed=useStatic?&edit.removed:nullptr;
        cull.replacementIndex=edit.replacementIndex;cull.vertexSources=useStatic?&vertexSources:nullptr;
        CHECK(WaterTerrainCulling::CullDryTriangles(actual,heights.data(),65,65,20,10,1,10,6,5,nullptr,&cull));
        WaterWaveCageMesh::StaticPreparation shore;
        shore.vertices=useStatic?prepared.vertices:nullptr;shore.vertexSources=useStatic?&vertexSources:nullptr;
        shore.edges=useStatic?prepared.edges:nullptr;
        const auto depth=[&](Point p){return 10-WaterWaveCage::Height(heights.data(),65,65,20,10,1,float(p.x),float(p.y));};
        CHECK(WaterWaveCageMesh::ClipRestWaterline(actual,depth,[](Point){return true;},65535,&shore));
        CHECK(WaterTerrainCulling::CompactVertices(actual));CHECK(WaterRotorPreparedReuse::SameMesh(actual,ma));
        CHECK(staticCache.CachedBytes()==retainedBytes && !prepared.vertices->front().ready && prepared.edges->empty());
    }
    // Every new cache allocation can be refused under either engine contract.
    // Refusal must preserve ordinary geometry and allow the next attempt to fill the cache.
    for(unsigned kind : {1u,2u}) {
        for(unsigned delay=0;;++delay) {
            WaterPreparedMeshCache::StaticCache preparation;
            WaterPreparedMeshCache::StaticCache::View prepared;
            WaterPreparedMeshCache::StaticCache::Key staticKey;
            refuseAllocation=kind;allocationDelay=delay;
            const bool accepted=OptionalAllocation::Try<ErrorCode,ERROR_OUT_OF_MEMORY>([&] {
                prepared=preparation.Prepare(stable,staticKey);return true;
            });
            const bool injected=!refuseAllocation;refuseAllocation=allocationDelay=0;
            if(!injected) {CHECK(accepted && prepared);break;}
            CHECK(!accepted && !prepared && preparation.CachedBytes()==0 && preparation.EntryCount()==0);
            CHECK(preparation.Prepare(stable,staticKey) && preparation.CachedBytes()>0);
        }
        for(unsigned delay=0;;++delay) {
            CollectionCache collection;const CollectionIndex *index=nullptr;
            refuseAllocation=kind;allocationDelay=delay;
            const bool accepted=OptionalAllocation::Try<ErrorCode,ERROR_OUT_OF_MEMORY>([&] {
                index=collection.Acquire(stable,raw,v,corners);return true;
            });
            const bool injected=!refuseAllocation;refuseAllocation=allocationDelay=0;
            if(!injected) {CHECK(accepted && index);break;}
            CHECK(!accepted && !index && collection.CachedBytes()==0);
            Stats ordinaryStats;Mesh fallback=raw;
            CHECK(Refine(fallback,v,corners,a,60000,ordinaryStats,MaxAddedVertices,MaxAddedTriangles,index));
            Stats oracleStats;Mesh oracle=raw;CHECK(Refine(oracle,v,corners,a,60000,oracleStats));
            CHECK(WaterRotorPreparedReuse::SameMesh(fallback,oracle));
            CHECK(collection.Acquire(stable,raw,v,corners) && collection.CachedBytes()>0);
        }
        Topology topology;
        topology.nodes.resize(3);topology.nodes[0].logical={0,0};topology.nodes[1].logical={4,0};topology.nodes[2].logical={0,4};
        topology.triangles.push_back({0,1,2,1});
        std::vector<SubdivisionEdge> edges(3);const std::vector<unsigned> edgeFor={0,1,2};
        for(unsigned delay=0;;++delay) {
            SubdivisionCache subdivision;
            refuseAllocation=kind;allocationDelay=delay;
            subdivision.Store(topology,edges,edgeFor);
            const bool injected=!refuseAllocation;refuseAllocation=allocationDelay=0;
            if(!injected) {CHECK(subdivision.CachedBytes()>0);break;}
            CHECK(subdivision.CachedBytes()==0);
            subdivision.Store(topology,edges,edgeFor);CHECK(subdivision.CachedBytes()>0);
            std::vector<SubdivisionEdge> copied;std::vector<unsigned> copiedFor;
            CHECK(subdivision.Lookup(topology,copied,copiedFor) && copiedFor==edgeFor && copied.size()==edges.size());
        }
    }
    Key overflow;for(size_t i=0;i<Key::MaxWords+1;++i)overflow.Integer(i);
    CHECK(!overflow.Valid() && !(overflow==overflow));CHECK(!changing.Find(stable,overflow));
    WaterRotorPreparedReuse::Cache bounded;bounded.Find(stable,ka);bounded.Find(stable,ka);
    Mesh large=ma;large.vertices.reserve(8u*1024u*1024u/sizeof(WaterProjectedMesh::Vertex)+1);
    const auto *largeAllocation=large.vertices.data();CHECK(!bounded.StoreOwned(stable,ka,large,sa,va,ta));
    CHECK(large.vertices.data()==largeAllocation && WaterRotorPreparedReuse::SameMesh(large,ma));CHECK(bounded.Bytes()==0);
    std::printf("PASS effective raw-peak equivalence; exact refined/clipped mesh and counters; gate/order/probe/budget/mode/view/revision/immutable-source exclusions; pinned single-entry lifetime; no-copy ownership transfer; changing-base bypass; bounded key; allocation-refusal fallback for caches, partial Query, scalar gate memo, source-ID reservation and refinement; <8MiB\n");
}
