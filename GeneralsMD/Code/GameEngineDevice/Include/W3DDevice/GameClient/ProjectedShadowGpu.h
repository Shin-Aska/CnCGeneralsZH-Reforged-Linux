// Native terrain projection retains the legacy descriptor order and CPU fallback.
#pragma once

#include <cmath>
#include <cstdint>

struct IDirect3DDevice9;

namespace ProjectedShadowGpu {

enum {
    MaxVertices = 32768,
    MaxIndices = 65536,
    MaxDescriptors = 8192,
    PatchCells = 32,
    MaxPatches = MaxIndices / 6 + MaxDescriptors,
    MaxTerrainBytes = 64 * 1024 * 1024
};

struct Descriptor {
    unsigned Grid[4];       // Half-cell origin, vertex width and height.
    unsigned Offsets[4];    // Half-cell step, batch vertex/index offsets, BGRA.
    float ObjectLift[4];    // Object XYZ and terrain lift.
    float U[4], V[4];       // Original UV axes and offsets.
    float LayerScale[4];    // Bridge height, XY factor, terrain border, reserved.
};

struct Patch {
    Descriptor Decal;
    unsigned Range[4];      // First/count cells, half-row width, flip-row width.
};

// A failed installation is cached only for this exact request. Map edits,
// replacement maps/devices, resize and GPU recreation must permit a new attempt.
struct TerrainKey {
    const void *Device = nullptr, *Terrain = nullptr, *Map = nullptr;
    uint64_t Generation = 0;
    unsigned Revision = 0, Width = 0, Height = 0;

    bool operator==(const TerrainKey &other) const
    {
        return Device == other.Device && Terrain == other.Terrain && Map == other.Map
            && Generation == other.Generation && Revision == other.Revision
            && Width == other.Width && Height == other.Height;
    }
};

static_assert(sizeof(Descriptor) == 96, "terrain projection descriptor layout");
static_assert(sizeof(Patch) == 112, "terrain projection instance layout");

// Check dimensions before multiplying or allocating. The same bound applies to
// CPU installation samples and their resident GPU copies.
inline bool TerrainByteSizes(unsigned width, unsigned height,
    unsigned &heightBytes, unsigned &flipBytes)
{
    if (width < 2 || height < 2) return false;
    const uint64_t halfWidth = uint64_t(width) * 2 - 1;
    const uint64_t halfHeight = uint64_t(height) * 2 - 1;
    if (halfWidth > MaxTerrainBytes / 4 || halfHeight > MaxTerrainBytes / 4) return false;
    const uint64_t heights = halfWidth * halfHeight * 4;
    const uint64_t flips = uint64_t(width - 1) * (height - 1) * 4;
    if (heights + flips > MaxTerrainBytes) return false;
    heightBytes = unsigned(heights);
    flipBytes = unsigned(flips);
    return true;
}

// Preflight the WHOLE legacy batch before recording any native draw. Offsets
// must form one contiguous partition, including the first and last descriptor.
inline bool ValidateBatch(const Descriptor *descriptors, unsigned count,
    unsigned vertices, unsigned indices, unsigned terrainWidth,
    unsigned terrainHeight, unsigned &patches)
{
    unsigned heightBytes = 0, flipBytes = 0;
    if (!TerrainByteSizes(terrainWidth, terrainHeight, heightBytes, flipBytes)
        || !descriptors || !count || count > MaxDescriptors
        || vertices > MaxVertices || indices > MaxIndices) return false;

    const uint64_t halfWidth = uint64_t(terrainWidth) * 2 - 1;
    const uint64_t halfHeight = uint64_t(terrainHeight) * 2 - 1;
    unsigned nextVertex = 0, nextIndex = 0, nextPatch = 0;
    for (unsigned n = 0; n < count; ++n) {
        const Descriptor &d = descriptors[n];
        const unsigned w = d.Grid[2], h = d.Grid[3], step = d.Offsets[0];
        if (w < 2 || h < 2 || w > 208 || h > 208 || (step != 1 && step != 2)
            || d.Offsets[1] != nextVertex || d.Offsets[2] != nextIndex
            || uint64_t(d.Grid[0]) + uint64_t(w - 1) * step >= halfWidth
            || uint64_t(d.Grid[1]) + uint64_t(h - 1) * step >= halfHeight) return false;
        const float *groups[] = {d.ObjectLift, d.U, d.V, d.LayerScale};
        for (const float *group : groups)
            for (unsigned i = 0; i < 4; ++i)
                if (!std::isfinite(group[i])) return false;

        const unsigned cells = (w - 1) * (h - 1);
        nextVertex += w * h;
        nextIndex += cells * 6;
        nextPatch += (cells + PatchCells - 1) / PatchCells;
        if (nextVertex > MaxVertices || nextIndex > MaxIndices || nextPatch > MaxPatches) return false;
    }
    if (nextVertex != vertices || nextIndex != indices) return false;
    patches = nextPatch;
    return true;
}

bool Supported(IDirect3DDevice9 *, uint64_t *generation = nullptr);
void InvalidateTerrain(IDirect3DDevice9 *);
bool TerrainReady(IDirect3DDevice9 *, const void *terrain, const void *map,
    unsigned revision, unsigned width, unsigned height);
bool InstallTerrain(IDirect3DDevice9 *, const void *terrain, const void *map,
    unsigned revision, unsigned width, unsigned height, const float *, const unsigned *);
bool Draw(IDirect3DDevice9 *, const Descriptor *, unsigned count, unsigned vertices, unsigned indices);

} // namespace ProjectedShadowGpu
