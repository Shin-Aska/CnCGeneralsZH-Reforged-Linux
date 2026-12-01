#pragma once
// CPU-only current-buffer proof; no addresses or results survive the call.
#include <algorithm>
#include "Platform/OptionalAllocation.h"
#include <cstdint>
#include <cstring>
#include <new>
#include <tuple>
#include <vector>
namespace SunRepeatGeometry {
struct View {
    const void *VertexIdentity;
    uint64_t VertexBytes;
    unsigned Stride;
    const uint8_t *Indices;
    uint64_t IndexBytes;
    unsigned IndexSize, Start, Count, Cull, Depth;
    bool Strip;
};
enum Reason { Proven, State, Bound, Format, Geometry, Allocation };
struct Triangle {
    uintptr_t Vertex;
    unsigned Stride, Cull, A, B, C;
    auto Key() const { return std::make_tuple(Vertex, Stride, Cull, A, B, C); }
    bool operator<(const Triangle &other) const { return Key() < other.Key(); }
};
inline bool MonotoneDepth(unsigned depth) { return depth == 2 || depth == 4; }
inline bool Check(const View &v) {
    return v.VertexIdentity && v.Indices && v.Stride >= 12 && v.VertexBytes >= v.Stride
        && (v.IndexSize == 2 || v.IndexSize == 4) && v.Count && v.Count % 3 == 0 && !v.Strip
        && MonotoneDepth(v.Depth) // D3DCMP_LESS, D3DCMP_LESSEQUAL
        && (v.Cull == 1 || v.Cull == 2 || v.Cull == 3)
        && (uint64_t(v.Start) + v.Count)*v.IndexSize <= v.IndexBytes;
}
inline bool Read(const View &v, unsigned offset, Triangle &t) {
    unsigned values[3] = {};
    for (unsigned i = 0; i < 3; ++i) {
        std::memcpy(&values[i], v.Indices + (uint64_t(v.Start)+offset+i)*v.IndexSize, v.IndexSize);
        if ((uint64_t(values[i])+1)*v.Stride > v.VertexBytes) return false;
    }
    // Exact ordered indices preserve provoking vertex, winding and raster setup.
    // Do not rotate, sort, reverse or collapse triangles on geometric similarity.
    t = {reinterpret_cast<uintptr_t>(v.VertexIdentity), v.Stride, v.Cull, values[0], values[1], values[2]};
    return true;
}
inline Reason Prove(const View *primary, unsigned primaryCount, const View *secondary, unsigned secondaryCount) {
    if (!primary || !secondary || !primaryCount || !secondaryCount || primaryCount > 4096 || secondaryCount > 4096) return Bound;
    constexpr uint64_t MaxTriangles = 65536; // at most 2 MiB scratch, independent of scene instance count
    uint64_t count = 0, secondaryTriangles = 0;
    for (unsigned i = 0; i < primaryCount; ++i) {
        if (!Check(primary[i])) return Format;
        count += primary[i].Count / 3;
    }
    for (unsigned i = 0; i < secondaryCount; ++i) {
        if (!Check(secondary[i])) return Format;
        secondaryTriangles += secondary[i].Count / 3;
    }
    if (count > MaxTriangles || secondaryTriangles > MaxTriangles) return Bound;
    try {
        std::vector<Triangle, OptionalAllocation::Allocator<Triangle>> triangles;
        triangles.reserve(static_cast<size_t>(count));
        for (unsigned i = 0; i < primaryCount; ++i) for (unsigned j = 0; j < primary[i].Count; j += 3) {
            Triangle t; if (!Read(primary[i], j, t)) return Format;
            triangles.push_back(t);
        }
        std::sort(triangles.begin(), triangles.end());
        for (unsigned i = 0; i < secondaryCount; ++i) for (unsigned j = 0; j < secondary[i].Count; j += 3) {
            Triangle t; if (!Read(secondary[i], j, t)) return Format;
            if (!std::binary_search(triangles.begin(), triangles.end(), t)) return Geometry;
        }
    } catch (const std::bad_alloc &) { return Allocation; }
    return Proven;
}
}
