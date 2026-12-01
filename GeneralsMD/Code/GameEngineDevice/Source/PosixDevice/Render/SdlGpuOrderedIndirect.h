// Private ordered-indirect experiment. The caller validates actual VB/IB ranges
// and supplies one immutable common state. Entries retain their original order.
#pragma once
#include <SDL3/SDL.h>
#include <cstdint>
#include <cstddef>
#include <limits>

struct SdlOrderedIndexedSubrun {
    uint32_t FirstIndex;
    uint32_t IndexCount;
    int32_t BaseVertex;
    uint32_t InstanceCount;
    uint32_t FirstMatrixSlot;
};
static_assert(sizeof(SdlOrderedIndexedSubrun) == 20, "ordered sender ABI");
static_assert(sizeof(SDL_GPUIndexedIndirectDrawCommand) == 20, "SDL indirect ABI");

struct SdlOrderedIndirectLimits {
    bool MultiDraw = false;
    bool FirstInstance = false;
    uint32_t MaxDrawCount = 0;
};

struct SdlOrderedIndirectStats {
    uint64_t Groups = 0, Subruns = 0, Instances = 0, Bytes = 0;
    uint64_t Refused = 0, EncodedCalls = 0, EncodedSubruns = 0;
};

// These backend properties are published only after successful VkDevice creation,
// from enabled VkPhysicalDeviceFeatures and the selected physical device's limit.
static constexpr const char *SdlOrderedMultiDrawProperty = "zhr.vulkan.enabled.multi_draw_indirect";
static constexpr const char *SdlOrderedFirstInstanceProperty = "zhr.vulkan.enabled.draw_indirect_first_instance";
static constexpr const char *SdlOrderedMaxDrawProperty = "zhr.vulkan.limits.max_draw_indirect_count";
static constexpr uint32_t SdlOrderedMatrixStride = 192;
static constexpr uint32_t SdlOrderedIndirectArenaLimit = 1024 * 1024;
static constexpr uint32_t SdlOrderedIndirectMaxSubruns = 4096;

inline bool Sdl_Encode_Ordered_Indirect(const SdlOrderedIndexedSubrun *entries, unsigned count,
    uint32_t indexSize, uint32_t indexOffset, uint32_t matrixBase, uint64_t stagedSize,
    SDL_GPUIndexedIndirectDrawCommand *commands, uint32_t &matrixSlots, uint64_t &instances)
{
    if (!entries || count < 2 || count > SdlOrderedIndirectMaxSubruns
        || (indexSize != 2 && indexSize != 4) || indexOffset % indexSize || matrixBase % 16) return false;
    matrixSlots = 0;
    instances = 0;
    // Validate every entry before writing any command, allowing exact CPU fallback.
    for (unsigned i = 0; i < count; ++i) {
        const auto &entry = entries[i];
        const uint64_t indices = uint64_t(entry.FirstIndex) + entry.IndexCount;
        const uint64_t slots = uint64_t(entry.FirstMatrixSlot) + entry.InstanceCount;
        if (!entry.IndexCount || !entry.InstanceCount || indices > UINT32_MAX || slots > UINT32_MAX
            || uint64_t(indexOffset) + indices * indexSize > UINT32_MAX
            || uint64_t(matrixBase) + slots * SdlOrderedMatrixStride > stagedSize) return false;
        if (slots > matrixSlots) matrixSlots = uint32_t(slots);
        instances += entry.InstanceCount;
    }
    if (commands) for (unsigned i = 0; i < count; ++i) {
        const auto &entry = entries[i];
        commands[i] = {entry.IndexCount, entry.InstanceCount, entry.FirstIndex,
            entry.BaseVertex, entry.FirstMatrixSlot};
    }
    return true;
}
