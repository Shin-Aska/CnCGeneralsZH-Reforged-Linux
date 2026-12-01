#pragma once
#include "SunRepeatGeometry.h"
namespace SunRepeatGeometry {
// The original sorted oracle remains byte-identical. Only the native backend
// needs this optional wrapper; no frontend object or shared inline definition changes.
enum ProofPath { SortedIndexSuperset, IdenticalIndexStream };
inline Reason ProveFast(const View *primary, unsigned primaryCount, const View *secondary, unsigned secondaryCount, unsigned *path = nullptr, bool crosscheck = false) {
    if (path) *path = SortedIndexSuperset;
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
    // Common real rigid 1+1 layout: same CURRENT physical vertices, stride,
    // raster/depth state and complete ordered index stream. Both original Check
    // calls and BOTH work budgets above have already passed before touching bytes.
    // Equal invalid streams still refuse after a full vertex-index bounds pass.
    if (primaryCount == 1 && secondaryCount == 1) {
        const View &a = primary[0], &b = secondary[0];
        if (a.VertexIdentity == b.VertexIdentity && a.Stride == b.Stride && a.Cull == b.Cull
            && a.Depth == b.Depth && a.IndexSize == b.IndexSize && a.Count == b.Count) {
            const uint8_t *left = a.Indices + uint64_t(a.Start)*a.IndexSize;
            const uint8_t *right = b.Indices + uint64_t(b.Start)*b.IndexSize;
            if (std::memcmp(left, right, size_t(a.Count)*a.IndexSize) == 0) {
                const uint64_t vertices = std::min(a.VertexBytes/a.Stride, b.VertexBytes/b.Stride);
                for (unsigned i = 0; i < a.Count; ++i) {
                    unsigned vertex = 0;
                    std::memcpy(&vertex, left + size_t(i)*a.IndexSize, a.IndexSize);
                    if (vertex >= vertices) return Format;
                }
                if (crosscheck) {
                    const Reason oracle = Prove(primary, primaryCount, secondary, secondaryCount);
                    if (oracle != Proven) return oracle;
                }
                if (path) *path = IdenticalIndexStream;
                return Proven;
            }
        }
    }
    return Prove(primary, primaryCount, secondary, secondaryCount);
}
}
