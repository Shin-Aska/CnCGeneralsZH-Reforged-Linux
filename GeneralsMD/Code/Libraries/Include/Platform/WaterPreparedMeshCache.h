/* Exact reuse of terrain-culled, rest-waterline-clipped projected water meshes, one per patch. */
#pragma once
#include "WaterProjectedMesh.h"
#include "WaterTerrainCulling.h"
#include "WaterWaveCageMesh.h"
#include <deque>
#include <list>
#include <memory>

namespace WaterPreparedMeshCache {
// Optional coarse CPU attribution; no clocks run without a Profile argument.
struct Profile {
    double (*clock)() = nullptr;
    double stamp = 0, lookupMs = 0, hitCopyMs = 0, validationMs = 0, storeCopyMs = 0, storeMs = 0, computeMs = 0;
    size_t probes = 0, hits = 0, misses = 0, hitCopyBytes = 0, storeCopyBytes = 0, direct = 0;
    void Begin() {
        stamp = clock();
    }
    void Mark(double &phase) {
        const double now = clock();
        phase += now - stamp;
        stamp = now;
    }
};

inline size_t ProfileMeshBytes(const WaterProjectedMesh::Mesh &m) {
    return m.vertices.size() * sizeof(WaterProjectedMesh::Vertex) + m.indices.size() * sizeof(uint16_t)
        + m.transitions.size() * sizeof(WaterProjectedMesh::CentreTransition)
        + m.collars.size() * sizeof(WaterProjectedMesh::BoundaryCollar);
}
// Producer-owned immutable base pins establish exact source IDs. These entries
// hold weak pins, so expired topology or map views cannot keep whole meshes alive.
// Terrain/support generations belong to the renderer's existing invalidation path.
class StaticCache {
public:
    struct Key {
        const uint8_t *heights=nullptr,*support=nullptr;
        uint64_t generation=0;
        int width=0,height=0,border=0;
        double spacing=0,heightScale=0,level=0,verticalBound=0,horizontalBound=0;
        bool operator==(const Key &b) const {
            return heights==b.heights && support==b.support && generation==b.generation && width==b.width && height==b.height && border==b.border &&
                Equal(spacing,b.spacing) && Equal(heightScale,b.heightScale) && Equal(level,b.level) &&
                Equal(verticalBound,b.verticalBound) && Equal(horizontalBound,b.horizontalBound);
        }
    private:
        static bool Equal(double a,double b) { return std::memcmp(&a,&b,sizeof(double))==0; }
    };
    struct View {
        std::vector<WaterTerrainCulling::TriangleProof> *triangles=nullptr;
        std::vector<WaterWaveCageMesh::VertexSample> *vertices=nullptr;
        std::vector<WaterWaveCageMesh::EdgeSample> *edges=nullptr;
        explicit operator bool() const { return triangles!=nullptr; }
    };
    explicit StaticCache(size_t maxBytes=8u*1024u*1024u,size_t maxEntries=8):maxBytes_(maxBytes),maxEntries_(maxEntries) {}
    View Prepare(const std::shared_ptr<const WaterProjectedMesh::Mesh> &base,const Key &key) {
        if(!base || !maxBytes_ || !maxEntries_ || base->indices.size()%3) return {};
        for(auto &e:entries_) if(e.base.lock().get()==base.get() && e.key==key) return {&e.triangles,&e.vertices,&e.edges};
        size_t required=0;
        const size_t counts[]={base->indices.size()/3,base->vertices.size(),4096};
        const size_t widths[]={sizeof(WaterTerrainCulling::TriangleProof),sizeof(WaterWaveCageMesh::VertexSample),sizeof(WaterWaveCageMesh::EdgeSample)};
        for(unsigned i=0;i<3;++i) {
            if(counts[i]>(maxBytes_-required)/widths[i]) return {};
            required+=counts[i]*widths[i];
        }
        Entry e;e.base=base;e.key=key;
        e.triangles.resize(base->indices.size()/3);e.vertices.resize(base->vertices.size());e.edges.reserve(4096);
        e.bytes=e.triangles.capacity()*sizeof(WaterTerrainCulling::TriangleProof)+e.vertices.capacity()*sizeof(WaterWaveCageMesh::VertexSample)+
            e.edges.capacity()*sizeof(WaterWaveCageMesh::EdgeSample);
        if(e.bytes>maxBytes_) return {};
        while(!entries_.empty() && (entries_.size()>=maxEntries_ || bytes_>maxBytes_-e.bytes)) { bytes_-=entries_.front().bytes;entries_.pop_front(); }
        const size_t addedBytes=e.bytes;entries_.push_back(std::move(e));bytes_+=addedBytes;auto &stored=entries_.back();
        return {&stored.triangles,&stored.vertices,&stored.edges};
    }
    void Clear() { entries_.clear();bytes_=0; }
    size_t CachedBytes() const { return bytes_; }
    size_t EntryCount() const { return entries_.size(); }
private:
    struct Entry {
        std::weak_ptr<const WaterProjectedMesh::Mesh> base;
        Key key;
        std::vector<WaterTerrainCulling::TriangleProof> triangles;
        std::vector<WaterWaveCageMesh::VertexSample> vertices;
        std::vector<WaterWaveCageMesh::EdgeSample> edges;
        size_t bytes=0;
    };
    std::list<Entry> entries_;
    size_t bytes_=0,maxBytes_,maxEntries_;
};

class Cache {
public:
    class View {
        friend class Cache;
        std::shared_ptr<const WaterProjectedMesh::Mesh> pinned_;
        const WaterProjectedMesh::Mesh *fallback_ = nullptr;
        explicit View(std::shared_ptr<const WaterProjectedMesh::Mesh> mesh) : pinned_(std::move(mesh)) {}
        explicit View(const WaterProjectedMesh::Mesh &mesh) : fallback_(&mesh) {}
    public:
        View() = default;
        const WaterProjectedMesh::Mesh &Get() const {
            return pinned_ ? *pinned_ : *fallback_;
        }
        const WaterProjectedMesh::Mesh &operator*() const {
            return Get();
        }
        const WaterProjectedMesh::Mesh *operator->() const {
            return &Get();
        }
    };
    explicit Cache(size_t maxBytes=32u*1024u*1024u,size_t maxEntries=8):maxBytes_(maxBytes),maxEntries_(maxEntries) {}

    // The owner clears this cache when terrain, optical support or processing rules change.
    // Dynamic refinement is part of the complete input mesh. A processingKey separates
    // callbacks with different conservative displacement margins or processing rules.
    template <class Compute>
    void Process(WaterProjectedMesh::Mesh &mesh, float level, bool cullTerrain, bool waveCage,
        const Compute &compute, bool *reused = nullptr, Profile *profile = nullptr, uint32_t processingKey = 0) {
        if (profile)
            profile->Begin();
        if (reused) *reused=false;
        size_t inputBytes=0;
        const bool cacheable = maxBytes_ && maxEntries_ && std::isfinite(level) && Measure(mesh, maxBytes_,
            inputBytes);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!cacheable) {
            compute(mesh);
            if (profile)
                profile->Mark(profile->computeMs);
            return;
        }
        for (const Entry &entry : entries_) {
            if (profile)
                ++profile->probes;
            if (!(Same(level, entry.level) && cullTerrain == entry.cullTerrain &&
                waveCage == entry.waveCage && processingKey == entry.processingKey && Same(mesh, entry.input)))
                continue;
            if (profile) {
                profile->Mark(profile->lookupMs);
                ++profile->hits;
            }
            mesh = *entry.output;
            if (profile) {
                profile->Mark(profile->hitCopyMs);
                profile->hitCopyBytes += ProfileMeshBytes(*entry.output);
            }
            if (reused) *reused=true;
            return;
        }
        if (profile) {
            profile->Mark(profile->lookupMs);
            ++profile->misses;
        }
        const bool validInput = Valid(mesh);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!validInput) {
            compute(mesh);
            if (profile)
                profile->Mark(profile->computeMs);
            return;
        }
        WaterProjectedMesh::Mesh before=mesh;
        if (profile) {
            profile->Mark(profile->storeCopyMs);
            profile->storeCopyBytes += inputBytes;
        }
        compute(mesh);
        if (profile)
            profile->Mark(profile->computeMs);
        size_t outputBytes=0;
        // Bypasses preserve the existing entries. Neither an oversized output nor invalid
        // callback result can displace a valid earlier input/output pair.
        const bool validOutput = Measure(mesh, maxBytes_ - inputBytes, outputBytes) && Valid(mesh);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!validOutput)
            return;
        WaterProjectedMesh::Mesh after=mesh;
        if (profile) {
            profile->Mark(profile->storeCopyMs);
            profile->storeCopyBytes += outputBytes;
        }
        const bool fits = Measure(before, maxBytes_, inputBytes, true) && Measure(after, maxBytes_ - inputBytes,
            outputBytes, true);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!fits)
            return;
        const size_t bytes=inputBytes+outputBytes;
        // FIFO keeps eviction independent of frame timing, as the topology cache does.
        while (!entries_.empty() && (entries_.size()>=maxEntries_ || cachedBytes_>maxBytes_-bytes)) {
            cachedBytes_-=entries_.front().bytes;entries_.pop_front();
        }
        entries_.emplace_back();
        Entry &entry=entries_.back();
        std::swap(entry.input, before);
        entry.output = std::make_shared<const WaterProjectedMesh::Mesh>(std::move(after));
        entry.level = level;
        entry.cullTerrain = cullTerrain;
        entry.waveCage = waveCage;
        entry.processingKey = processingKey;
        entry.bytes = bytes;
        cachedBytes_ += bytes;
        if (profile)
            profile->Mark(profile->storeMs);
    }

    // Pin a read-only cached result through this draw, including cache Clear or
    // eviction during shader setup. Cacheable misses consume mesh's buffers;
    // bypass views borrow the computed caller mesh, which must outlive the view.
    // CachedBytes covers cache-owned entries; release each view after its draw.
    // Never cast away a view's const and pass its mesh back as mutable input.
    template <class Compute>
    View ProcessView(WaterProjectedMesh::Mesh &mesh, float level, bool cullTerrain, bool waveCage,
        const Compute &compute, bool *reused = nullptr, Profile *profile = nullptr, uint32_t processingKey = 0) {
        if (profile)
            profile->Begin();
        if (reused)
            *reused = false;
        size_t inputBytes = 0;
        const bool cacheable = maxBytes_ && maxEntries_ && std::isfinite(level) && Measure(mesh, maxBytes_,
            inputBytes);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!cacheable) {
            compute(mesh);
            if (profile)
                profile->Mark(profile->computeMs);
            return View(mesh);
        }
        for (const Entry &entry : entries_) {
            if (profile)
                ++profile->probes;
            if (!(Same(level, entry.level) && cullTerrain == entry.cullTerrain && waveCage == entry.waveCage
                && processingKey == entry.processingKey && Same(mesh, entry.input)))
                continue;
            if (profile) {
                profile->Mark(profile->lookupMs);
                ++profile->hits;
            }
            if (reused)
                *reused = true;
            return View(entry.output);
        }
        if (profile) {
            profile->Mark(profile->lookupMs);
            ++profile->misses;
        }
        const bool validInput = Valid(mesh);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!validInput) {
            compute(mesh);
            if (profile)
                profile->Mark(profile->computeMs);
            return View(mesh);
        }
        WaterProjectedMesh::Mesh before = mesh;
        if (profile) {
            profile->Mark(profile->storeCopyMs);
            profile->storeCopyBytes += inputBytes;
        }
        compute(mesh);
        if (profile)
            profile->Mark(profile->computeMs);
        size_t outputBytes = 0;
        const bool validOutput = Measure(mesh, maxBytes_ - inputBytes, outputBytes) && Valid(mesh);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!validOutput)
            return View(mesh);
        const bool inputFits = Measure(before, maxBytes_, inputBytes, true);
        bool outputFits = inputFits && Measure(mesh, maxBytes_ - inputBytes, outputBytes, true);
        if (profile)
            profile->Mark(profile->validationMs);
        if (!inputFits)
            return View(mesh);
        if (!outputFits) {
            // Match Process's compact-copy admission when spare caller capacity
            // alone exceeds the budget; never retain unaccounted moved buffers.
            WaterProjectedMesh::Mesh compact = mesh;
            if (profile) {
                profile->Mark(profile->storeCopyMs);
                profile->storeCopyBytes += ProfileMeshBytes(mesh);
            }
            outputFits = Measure(compact, maxBytes_ - inputBytes, outputBytes, true);
            if (profile)
                profile->Mark(profile->validationMs);
            if (!outputFits)
                return View(mesh);
            std::swap(mesh, compact);
        }
        const size_t bytes = inputBytes + outputBytes;
        while (!entries_.empty() && (entries_.size() >= maxEntries_ || cachedBytes_ > maxBytes_ - bytes)) {
            cachedBytes_ -= entries_.front().bytes;
            entries_.pop_front();
        }
        entries_.emplace_back();
        Entry &entry = entries_.back();
        std::swap(entry.input, before);
        entry.output = std::make_shared<const WaterProjectedMesh::Mesh>(std::move(mesh));
        entry.level=level;entry.cullTerrain=cullTerrain;entry.waveCage=waveCage;entry.processingKey=processingKey;entry.bytes=bytes;
        cachedBytes_+=bytes;
        if (profile)
            profile->Mark(profile->storeMs);
        return View(entry.output);
    }
    void Clear() { entries_.clear();cachedBytes_=0; }
    size_t CachedBytes() const { return cachedBytes_; }
    size_t EntryCount() const { return entries_.size(); }

private:
    static bool Same(double a,double b) {
        uint64_t aa,bb;std::memcpy(&aa,&a,sizeof(aa));std::memcpy(&bb,&b,sizeof(bb));return aa==bb;
    }
    static bool Same(float a,float b) {
        uint32_t aa,bb;std::memcpy(&aa,&a,sizeof(aa));std::memcpy(&bb,&b,sizeof(bb));return aa==bb;
    }
    static bool Same(WaterProjectedMesh::Point a,WaterProjectedMesh::Point b) { return Same(a.x,b.x) && Same(a.y,b.y); }
    static bool Same(const WaterProjectedMesh::Mesh &a,const WaterProjectedMesh::Mesh &b) {
        if (a.cells!=b.cells || a.indices!=b.indices || a.vertices.size()!=b.vertices.size() ||
            a.collars.size()!=b.collars.size() || a.transitions.size()!=b.transitions.size()) return false;
        for (size_t i=0;i<a.vertices.size();++i) {
            const auto &x=a.vertices[i],&y=b.vertices[i];
            if (!Same(x.world,y.world) || x.boundary!=y.boundary || !Same(x.edgeParameter,y.edgeParameter) ||
                x.knot!=y.knot || x.transition!=y.transition || x.collar!=y.collar || x.lattice!=y.lattice) return false;
        }
        for (size_t i=0;i<a.transitions.size();++i) {
            const auto &x=a.transitions[i],&y=b.transitions[i];
            if (!Same(x.analytic,y.analytic)) return false;
            for (int j=0;j<3;++j) if (!Same(x.source[j],y.source[j]) || !Same(x.weight[j],y.weight[j])) return false;
        }
        for (size_t i=0;i<a.collars.size();++i) {
            const auto &x=a.collars[i],&y=b.collars[i];
            if (x.count!=y.count || !Same(x.fade,y.fade)) return false;
            // Build leaves unused slots uninitialized. Only active slots have meaning.
            for (int j=0;j<x.count;++j) if (x.edge[j]!=y.edge[j] || !Same(x.parameter[j],y.parameter[j]) || !Same(x.weight[j],y.weight[j])) return false;
        }
        return true;
    }
    static bool Measure(const WaterProjectedMesh::Mesh &mesh,size_t limit,size_t &bytes,bool allocated=false) {
        bytes=0;
        const size_t counts[]={allocated?mesh.vertices.capacity():mesh.vertices.size(),allocated?mesh.indices.capacity():mesh.indices.size(),
            allocated?mesh.transitions.capacity():mesh.transitions.size(),allocated?mesh.collars.capacity():mesh.collars.size()};
        const size_t widths[]={sizeof(WaterProjectedMesh::Vertex),sizeof(uint16_t),sizeof(WaterProjectedMesh::CentreTransition),sizeof(WaterProjectedMesh::BoundaryCollar)};
        for (int i=0;i<4;++i) {
            if (counts[i]>(limit-bytes)/widths[i]) return false;
            bytes+=counts[i]*widths[i];
        }
        return mesh.vertices.size()<=65536 && mesh.indices.size()%3==0;
    }
    static bool Valid(const WaterProjectedMesh::Mesh &mesh) {
        for (const auto &v:mesh.vertices) if (!std::isfinite(v.world.x) || !std::isfinite(v.world.y) || !std::isfinite(v.edgeParameter) ||
            v.boundary < -1 || v.boundary>3 || v.transition < -1 || v.collar < -1 ||
            (v.transition>=0 && size_t(v.transition)>=mesh.transitions.size()) || (v.collar>=0 && size_t(v.collar)>=mesh.collars.size())) return false;
        for (uint16_t i:mesh.indices) if (i>=mesh.vertices.size()) return false;
        for (const auto &t:mesh.transitions) {
            if (!std::isfinite(t.analytic)) return false;
            for (int i=0;i<3;++i) if (!std::isfinite(t.source[i].x) || !std::isfinite(t.source[i].y) || !std::isfinite(t.weight[i])) return false;
        }
        for (const auto &c:mesh.collars) {
            if (c.count<0 || c.count>4 || !std::isfinite(c.fade)) return false;
            for (int i=0;i<c.count;++i) if (!std::isfinite(c.parameter[i]) || !std::isfinite(c.weight[i])) return false;
        }
        return true;
    }
    struct Entry {
        WaterProjectedMesh::Mesh input;
        std::shared_ptr<const WaterProjectedMesh::Mesh> output;
        float level=0;
        bool cullTerrain=false,waveCage=false;
        uint32_t processingKey=0;
        size_t bytes=0;
    };
    size_t maxBytes_,maxEntries_,cachedBytes_=0;
    std::deque<Entry> entries_;
};
}
