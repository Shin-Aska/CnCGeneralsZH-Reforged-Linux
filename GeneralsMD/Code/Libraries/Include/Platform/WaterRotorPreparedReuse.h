/* Exact completed geometry reuse; all physical water attributes remain live. */
#pragma once
#include "Platform/WaterBowRefinement.h"
#include "Platform/WaterPreparedMeshCache.h"
#include "Platform/OptionalAllocation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <utility>
#include <vector>
#include <new>
#include <type_traits>
namespace WaterRotorPreparedReuse {
struct Key {
    // The current three-region key needs 112 words. A bounded key cannot allocate;
    // future growth past the limit rejects reuse rather than truncating its identity.
    static constexpr size_t MaxWords = 128;
    std::array<uint64_t, MaxWords> words = {};
    size_t count = 0;
    bool complete = true;
    void Integer(uint64_t x) {
        if (count < words.size()) words[count++] = x;
        else complete = false;
    }
    bool Valid() const { return complete; }
    size_t WordCount() const { return count; }
    void Scalar(double x) { uint64_t bits;std::memcpy(&bits,&x,sizeof(bits));Integer(bits); }
    void Pointer(const void *x) { Integer(reinterpret_cast<uintptr_t>(x)); }
    void Point(WaterProjectedMesh::Point p) { Scalar(p.x);Scalar(p.y); }
    void View(const WaterBowRefinement::View &v,const WaterProjectedMesh::Point corners[4]) {
        Integer(v.resolution.columns);Integer(v.resolution.rows);Scalar(v.width);Scalar(v.height);
        for(double x:v.projection.matrix)Scalar(x);for(double x:v.projection.inverse)Scalar(x);
        Scalar(v.projection.depth.a);Scalar(v.projection.depth.b);Scalar(v.projection.depth.c);
        Scalar(v.projection.nearDistance);Scalar(v.projection.farDistance);Scalar(v.projection.margin);
        for(double x:v.verticalClip)Scalar(x);for(unsigned i=0;i<4;++i)Point(corners[i]);
    }
    // Refine/Collect/Demand read these effective fields. Raw peak/amplitude,
    // tile IDs, centre and moving do not enter their geometric arithmetic once
    // admission/selection/PrepareBow have completed. Validate unused proof fields
    // too; shoulder contours use a different Demand and deliberately bypass.
    bool Active(const std::vector<WaterBowRefinement::Active> &active) {
        using namespace WaterBowRefinement;
        if(active.empty() || active.size()>MaxRegions)return false;
        Integer(active.size());
        for(const auto &a:active) {
            const auto &p=a.prepared;const auto &b=p.bow;
            if(b.shoulder || !Finite(p.screen)||!Finite(p.cell)||!Finite(b.origin)||!Finite(b.centre)||!Finite(b.forward)||!Finite(b.hullCentre)||
                !std::isfinite(a.amount)||a.amount<0||a.amount>1||!std::isfinite(p.desiredDepth)||p.desiredDepth<0||p.desiredDepth>2||
                !std::isfinite(p.heightGate)||p.heightGate<0||p.heightGate>1||!std::isfinite(b.amplitude)||b.amplitude<0||
                !std::isfinite(b.sigmaAlong)||b.sigmaAlong<=0||!std::isfinite(b.sigmaAcross)||b.sigmaAcross<=0||!std::isfinite(b.reach)||b.reach<=0)return false;
            Point(b.origin);Point(b.forward);Scalar(b.sigmaAlong);Scalar(b.sigmaAcross);Point(b.hullCentre);Scalar(b.reach);
            Point(p.cell);Scalar(p.desiredDepth);Scalar(p.heightGate);Scalar(a.amount);
        }
        return true;
    }
    bool operator==(const Key &b) const {
        return complete && b.complete && count == b.count &&
            std::equal(words.begin(), words.begin() + count, b.words.begin());
    }
    uint64_t Digest()const { uint64_t h=1469598103934665603ull;for(size_t i=0;i<count;++i) { h^=words[i];h*=1099511628211ull; }return h; }
};
inline bool SameDouble(double a,double b){return std::memcmp(&a,&b,sizeof(a))==0;}
inline bool SameMesh(const WaterProjectedMesh::Mesh&a,const WaterProjectedMesh::Mesh&b) {
    if(a.cells!=b.cells||a.indices!=b.indices||a.vertices.size()!=b.vertices.size()||a.transitions.size()!=b.transitions.size()||a.collars.size()!=b.collars.size())return false;
    for(size_t i=0;i<a.vertices.size();++i) {
        const auto &x=a.vertices[i],&y=b.vertices[i];
        if(!SameDouble(x.world.x,y.world.x)||!SameDouble(x.world.y,y.world.y)||!SameDouble(x.edgeParameter,y.edgeParameter)||
            x.boundary!=y.boundary||x.knot!=y.knot||x.transition!=y.transition||x.collar!=y.collar||x.lattice!=y.lattice)return false;
    }
    for(size_t i=0;i<a.transitions.size();++i) {
        const auto &x=a.transitions[i],&y=b.transitions[i];if(!SameDouble(x.analytic,y.analytic))return false;
        for(unsigned j=0;j<3;++j)if(!SameDouble(x.source[j].x,y.source[j].x)||!SameDouble(x.source[j].y,y.source[j].y)||!SameDouble(x.weight[j],y.weight[j]))return false;
    }
    for(size_t i=0;i<a.collars.size();++i) {
        const auto &x=a.collars[i],&y=b.collars[i];if(x.count!=y.count||!SameDouble(x.fade,y.fade))return false;
        for(int j=0;j<x.count;++j)if(x.edge[j]!=y.edge[j]||!SameDouble(x.parameter[j],y.parameter[j])||!SameDouble(x.weight[j],y.weight[j]))return false;
    }
    return true;
}
inline uint64_t MeshDigest(const WaterProjectedMesh::Mesh &m) {
    uint64_t h=1469598103934665603ull;
    const auto integer=[&](uint64_t x){h^=x;h*=1099511628211ull;};
    const auto scalar=[&](double x){uint64_t b;std::memcpy(&b,&x,sizeof(b));integer(b);};
    integer(m.cells);integer(m.vertices.size());integer(m.indices.size());
    for(const auto &v:m.vertices){scalar(v.world.x);scalar(v.world.y);scalar(v.edgeParameter);integer(v.boundary);integer(v.knot);integer(v.transition);integer(v.collar);integer(v.lattice);}
    for(auto i:m.indices)integer(i);
    for(const auto&t:m.transitions){scalar(t.analytic);for(unsigned j=0;j<3;++j){scalar(t.source[j].x);scalar(t.source[j].y);scalar(t.weight[j]);}}
    for(const auto&c:m.collars){integer(c.count);scalar(c.fade);for(int j=0;j<c.count;++j){integer(c.edge[j]);scalar(c.parameter[j]);scalar(c.weight[j]);}}
    return h;
}
struct Result {
    std::shared_ptr<const WaterProjectedMesh::Mesh> mesh;
    WaterBowRefinement::Stats stats;
    size_t refinedVertices=0,refinedTriangles=0;
    explicit operator bool()const{return bool(mesh);}
};
class Cache {
    std::weak_ptr<const WaterProjectedMesh::Mesh> base_, observed_, retired_;
    Key key_;
    Result result_;
    size_t bytes_ = 0;
    bool repeatedBase_ = false;

    void DropEntry() noexcept {
        // A draw may pin the result across Clear. Do not allocate another retained
        // mesh until that pin expires; there is only one completed mesh at a time.
        if (result_.mesh && result_.mesh.use_count() > 1) retired_ = result_.mesh;
        result_ = Result{};
        base_.reset();
        key_ = Key{};
        bytes_ = 0;
    }
public:
    Result Find(const std::shared_ptr<const WaterProjectedMesh::Mesh> &base, const Key &key) {
        if (!base || !key.Valid()) return {};
        if (observed_.lock().get() != base.get()) {
            observed_ = base;
            repeatedBase_ = false;
        } else repeatedBase_ = true;
        // Locking the producer's immutable token excludes allocator-address reuse.
        return base_.lock().get() == base.get() && key_ == key ? result_ : Result{};
    }

    Result StoreOwned(const std::shared_ptr<const WaterProjectedMesh::Mesh> &base, const Key &key,
        WaterProjectedMesh::Mesh &mesh, const WaterBowRefinement::Stats &stats,
        size_t refinedVertices, size_t refinedTriangles) noexcept {
        if (!base || !key.Valid() || !repeatedBase_ || observed_.lock().get() != base.get() ||
            !retired_.expired() || (result_.mesh && result_.mesh.use_count() > 1)) return {};
        constexpr size_t Limit = 8u * 1024u * 1024u - 1;
        size_t bytes = sizeof(Cache) + 64; // include shared ownership/control-block overhead
        const size_t counts[] = {mesh.vertices.capacity(), mesh.indices.capacity(),
            mesh.transitions.capacity(), mesh.collars.capacity()};
        const size_t widths[] = {sizeof(WaterProjectedMesh::Vertex), sizeof(uint16_t),
            sizeof(WaterProjectedMesh::CentreTransition), sizeof(WaterProjectedMesh::BoundaryCollar)};
        for (unsigned i = 0; i < 4; ++i) {
            if (counts[i] > (Limit - bytes) / widths[i]) return {};
            bytes += counts[i] * widths[i];
        }
        // Discard the old unpinned entry before allocation. Never clone vector storage:
        // allocate only the shared owner, then transfer the already-completed draw mesh.
        // Allocation refusal leaves that ordinary mesh intact for the current draw.
        DropEntry();
        try {
            static_assert(std::is_nothrow_default_constructible<WaterProjectedMesh::Mesh>::value,
                "only raw shared-owner allocation may fail here");
            auto stored = std::allocate_shared<WaterProjectedMesh::Mesh>(
                OptionalAllocation::Allocator<WaterProjectedMesh::Mesh>{});
            static_assert(std::is_nothrow_move_assignable<WaterProjectedMesh::Mesh>::value,
                "cache transfer must leave ordinary mesh intact on allocation refusal");
            *stored = std::move(mesh);
            key_ = key;
            base_ = base;
            result_ = {std::move(stored), stats, refinedVertices, refinedTriangles};
            bytes_ = bytes;
            return result_;
        } catch (const std::bad_alloc &) {
            return {};
        }
    }

    void Clear() noexcept {
        DropEntry();
        observed_.reset();
        repeatedBase_ = false;
    }
    size_t Bytes() const { return bytes_; }
};
}
