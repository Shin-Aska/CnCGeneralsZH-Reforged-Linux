#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct IDirect3DDevice9;
namespace RigidOrderedRanges {
inline bool Startup_Flag(const char *name)
{
    const char *value = std::getenv(name);
    return value && std::strcmp(value, "1") == 0;
}
inline bool Startup_Default(const char *name)
{
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
    const char *value = std::getenv(name);
    return !value || std::strcmp(value, "0") != 0;
#else
    (void)name;
    return false;
#endif
}
inline bool Batch()
{
#if defined(__linux__) || defined(ZH_RENDERER_SDL_VULKAN)
    static const bool enabled = Startup_Default("ZH_RIGID_ORDERED_BATCH");
    return enabled;
#else
    return false;
#endif
}
inline bool StaticEnvironment()
{
    static const bool enabled = Startup_Default("ZH_RIGID_ORDERED_STATIC_ENV");
    return enabled;
}
inline bool StandardAlpha()
{
    static const bool enabled = Startup_Default("ZH_RIGID_ORDERED_STANDARD_ALPHA");
    return enabled;
}

enum CategoryKind : unsigned {Opaque = 0, Environment = 1, Alpha = 2, InvalidCategory = ~0u};
inline unsigned &ActiveCategory()
{
    static thread_local unsigned kind = Opaque;
    return kind;
}
class CategoryScope {
    unsigned Previous;
public:
    explicit CategoryScope(unsigned kind) : Previous(ActiveCategory()) { ActiveCategory() = kind; }
    ~CategoryScope() { ActiveCategory() = Previous; }
    CategoryScope(const CategoryScope &) = delete;
    CategoryScope &operator=(const CategoryScope &) = delete;
};
inline bool &SuppressedForTest()
{
    static bool suppressed = false;
    return suppressed;
}
inline bool Enabled() { return Batch() && !SuppressedForTest(); }
// Only a native fixture calls this setter. The game never reads fault environment.
inline const char *&FaultNameForTest()
{
    static const char *name = nullptr;
    return name;
}
inline void SetFaultForTest(const char *name) { FaultNameForTest() = name; }
inline bool Fault(const char *name)
{
    const char *requested = FaultNameForTest();
    return requested && std::strcmp(requested, name) == 0;
}

struct View { unsigned Pass = 0; };
inline View &ActiveView()
{
    static thread_local View view;
    return view;
}
class ViewScope {
    View Previous;
    bool On;
public:
    explicit ViewScope(unsigned pass) : On(Batch())
    {
        if (On) {
            Previous = ActiveView();
            ActiveView().Pass = pass;
        }
    }
    ~ViewScope()
    {
        if (On) {
            ActiveView() = Previous;
        }
    }
    ViewScope(const ViewScope &) = delete;
    ViewScope &operator=(const ViewScope &) = delete;
};

struct Shared {
    unsigned Pass = 0, Present = 0, FVF = 0, Stride = 0, IndexSize = 0;
    unsigned StreamOffset = 0, Width = 0, Height = 0;
    std::uint64_t Frame = 0, Generation = 0, VertexBytes = 0, IndexBytes = 0;
    const void *Vertex = nullptr, *Index = nullptr, *Colour = nullptr, *Depth = nullptr;
    unsigned VertexVersion = 0, IndexVersion = 0;
};
struct Range {
    int BaseVertex = 0;
    unsigned FirstIndex = 0, IndexCount = 0, MinVertex = 0, VertexCount = 0;
};
static_assert(sizeof(Range) == 20, "range identity has no padding");
inline bool Same(const Range &left, const Range &right)
{
    return std::memcmp(&left, &right, sizeof(Range)) == 0;
}
// Fast admission reads immutable device capabilities and the caller's bound FVF.
// Inspect/Validate independently verify effective native state and live bytes.
bool Supported(IDirect3DDevice9 *, unsigned fvf);
bool Inspect(IDirect3DDevice9 *, Shared &);
bool Validate(IDirect3DDevice9 *, const Shared &, const Range &);
bool Draw(IDirect3DDevice9 *, const Range *, const float *worlds, unsigned count);

struct Subrun {
    Range Geometry;
    unsigned FirstSource = 0, Count = 0, FirstMatrixSlot = 0;
};
struct MatrixSlot { unsigned Source = 0, Reuse = ~0u; };
struct Plan {
    Subrun Runs[256];
    MatrixSlot Matrices[256];
    unsigned RunCount = 0, MatrixCount = 0, UniqueWorlds = 0;
};

// Adjacent equal geometry uses contiguous instance rows. A singleton geometry
// packet may reuse an earlier exact-world row. Packet/source order never changes.
inline bool MakePlan(const Range *ranges, const float *worlds, unsigned count, Plan &plan)
{
    plan.RunCount = plan.MatrixCount = plan.UniqueWorlds = 0;
    if (!ranges || !worlds || count < 2 || count > 256) {
        return false;
    }
    unsigned worldMap[512] = {};
    const auto locate = [&](unsigned source) {
        uint32_t hash = 2166136261u;
        for (unsigned i = 0; i < 16; ++i) {
            uint32_t bits;
            std::memcpy(&bits, worlds + source * 16 + i, sizeof(bits));
            hash = (hash ^ bits) * 16777619u;
        }
        unsigned slot = hash & 511;
        while (worldMap[slot]
            && std::memcmp(worlds + source * 16,
                worlds + plan.Matrices[worldMap[slot] - 1].Source * 16, 64) != 0) {
            slot = (slot + 1) & 511;
        }
        return slot;
    };
    for (unsigned first = 0; first < count;) {
        unsigned end = first + 1;
        while (end < count && Same(ranges[first], ranges[end])) {
            ++end;
        }
        Subrun &run = plan.Runs[plan.RunCount++];
        run.Geometry = ranges[first];
        run.FirstSource = first;
        run.Count = end - first;
        if (run.Count == 1) {
            const unsigned entry = locate(first);
            if (worldMap[entry]) {
                run.FirstMatrixSlot = worldMap[entry] - 1;
            } else {
                run.FirstMatrixSlot = plan.MatrixCount;
                plan.Matrices[plan.MatrixCount++] = {first, ~0u};
                worldMap[entry] = run.FirstMatrixSlot + 1;
                ++plan.UniqueWorlds;
            }
        } else {
            run.FirstMatrixSlot = plan.MatrixCount;
            for (unsigned source = first; source < end; ++source) {
                const unsigned entry = locate(source);
                const unsigned matrix = plan.MatrixCount++;
                plan.Matrices[matrix] = {source, worldMap[entry] ? worldMap[entry] - 1 : ~0u};
                if (!worldMap[entry]) {
                    worldMap[entry] = matrix + 1;
                    ++plan.UniqueWorlds;
                }
            }
        }
        first = end;
    }
    return true;
}

struct BatchFrame {
    uint64_t Sources[3] = {}, Groups[3] = {}, Packets[3] = {}, MatrixSlots[3] = {};
    uint64_t UniqueWorlds[3] = {}, Attempted[3] = {}, Refused[3] = {};
    uint64_t TierSources[3][3] = {}, TierGroups[3][3] = {};
    uint64_t IndirectGroups[3] = {}, IndirectSubruns[3] = {};
};
struct BatchCounts {
    BatchFrame Frame;
    unsigned Present = 0, Logs = 0;
    bool Started = false;
};
inline BatchCounts &BatchStats()
{
    static BatchCounts stats;
    return stats;
}
inline void BatchObserve(unsigned present)
{
    auto &state = BatchStats();
    if (state.Started && state.Present != present) {
        static const bool profile = Startup_Flag("ZH_RIGID_ORDERED_PROFILE");
        if (profile && state.Logs++ < 256) {
            for (unsigned pass = 1; pass <= 2; ++pass) {
                const auto &frame = state.Frame;
                std::fprintf(stderr,
                    "rigid-ordered: present=%u view=%u sources=%llu preparations=%llu packets=%llu "
                    "matrix_slots=%llu unique_worlds=%llu attempted_sources=%llu refused_groups=%llu "
                    "env_sources=%llu env_groups=%llu alpha_sources=%llu alpha_groups=%llu "
                    "mdi_groups=%llu mdi_subruns=%llu\n", state.Present, pass,
                    (unsigned long long)frame.Sources[pass], (unsigned long long)frame.Groups[pass],
                    (unsigned long long)frame.Packets[pass], (unsigned long long)frame.MatrixSlots[pass],
                    (unsigned long long)frame.UniqueWorlds[pass], (unsigned long long)frame.Attempted[pass],
                    (unsigned long long)frame.Refused[pass], (unsigned long long)frame.TierSources[pass][Environment],
                    (unsigned long long)frame.TierGroups[pass][Environment],
                    (unsigned long long)frame.TierSources[pass][Alpha], (unsigned long long)frame.TierGroups[pass][Alpha],
                    (unsigned long long)frame.IndirectGroups[pass], (unsigned long long)frame.IndirectSubruns[pass]);
            }
        }
        state.Frame = {};
    }
    state.Started = true;
    state.Present = present;
}
inline void BatchCommit(unsigned pass, unsigned sources, unsigned packets, unsigned slots,
    unsigned unique, unsigned kind, bool indirect, unsigned subruns)
{
    auto &frame = BatchStats().Frame;
    frame.Sources[pass] += sources;
    ++frame.Groups[pass];
    frame.Packets[pass] += packets;
    frame.MatrixSlots[pass] += slots;
    frame.UniqueWorlds[pass] += unique;
    if (kind < 3) {
        frame.TierSources[pass][kind] += sources;
        ++frame.TierGroups[pass][kind];
    }
    if (indirect) {
        ++frame.IndirectGroups[pass];
        frame.IndirectSubruns[pass] += subruns;
    }
}
}
