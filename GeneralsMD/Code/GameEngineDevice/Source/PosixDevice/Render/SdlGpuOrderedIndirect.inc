// Included once by the private SdlGpuFrameBatch.cpp overlay.
#include <map>

namespace {
bool valid_prepared_native_constants(const SdlRecordedDraw &draw, size_t constantBytes, size_t streamBytes)
{
    const uint32_t ranges[][2] = {{draw.VertexConstants, draw.VertexConstantsSize},
        {draw.VertexWaterConstants, draw.VertexWaterConstantsSize},
        {draw.PixelConstants, draw.PixelConstantsSize},
        {draw.PixelWaterConstants[0], draw.PixelWaterConstantsSize[0]},
        {draw.PixelWaterConstants[1], draw.PixelWaterConstantsSize[1]},
        {draw.PixelWaterConstants[2], draw.PixelWaterConstantsSize[2]}};
    for (const auto &range : ranges)
        if (range[1] && (range[0] % 16 || range[1] > 65536
            || uint64_t(range[0]) + range[1] > constantBytes)) return false;
    return !draw.InstanceStride || (draw.InstanceCount && uint64_t(draw.InstanceOffset)
        + uint64_t(draw.InstanceCount) * draw.InstanceStride <= streamBytes);
}

struct OrderedIndirectRecord { uint32_t DrawIndex, Offset, Count, MaxDraws; };
struct OrderedIndirectState {
    uint64_t Generation = 0;
    std::vector<OrderedIndirectRecord> Records;
    std::vector<uint8_t> Bytes;
    SDL_GPUBuffer *Buffer = nullptr;
    SdlOrderedIndirectStats Statistics;
    uint32_t DrawLimitForTest = 0;
    uint32_t ArenaLimitForTest = 0;
};
std::map<const SdlGpuFrame *, OrderedIndirectState> OrderedIndirectOwners;

bool release_ordered_indirect(SdlGpuFrame *owner)
{
    const auto found = OrderedIndirectOwners.find(owner);
    if (found == OrderedIndirectOwners.end()) return true;
    // Final-owner hook only. Ordinary recording/upload/replay never waits.
    if (owner->Has_Pending_Work() || !SDL_WaitForGPUIdle(owner->Device())) return false;
    if (found->second.Buffer) SDL_ReleaseGPUBuffer(owner->Device(), found->second.Buffer);
    OrderedIndirectOwners.erase(found);
    return true;
}

OrderedIndirectState *ordered_indirect_state(const SdlGpuFrame *owner)
{
    const auto found = OrderedIndirectOwners.find(owner);
    return found == OrderedIndirectOwners.end() ? nullptr : &found->second;
}

OrderedIndirectState *prepare_ordered_indirect(SdlGpuFrame *owner)
{
    if (auto *state = ordered_indirect_state(owner))
        return state->Generation == owner->Device_Generation() ? state : nullptr;
    if (!owner->Register_Owner_Release_Hook(release_ordered_indirect)) return nullptr;
    try {
        auto &state = OrderedIndirectOwners[owner];
        state.Generation = owner->Device_Generation();
        return &state;
    } catch (const std::bad_alloc &) {
        owner->Unregister_Owner_Release_Hook(release_ordered_indirect);
        return nullptr;
    } catch (ErrorCode error) {
        owner->Unregister_Owner_Release_Hook(release_ordered_indirect);
        if (error != ERROR_OUT_OF_MEMORY) throw;
        return nullptr;
    }
}
} // namespace

bool SdlGpuFrame::Record_Prepared_Native_Draw_Batch(const SdlNativeDrawPacket *packets, unsigned count,
    uint64_t expectedBatch, uint64_t expectedGeneration)
{
    if (NativeRecordRefusalsForTest) { --NativeRecordRefusalsForTest; return false; }
    if (expectedBatch != BatchNumber || expectedGeneration != DeviceGeneration
        || count > 4096 || (count && !packets)) return false;
    for (unsigned i = 0; i < count; ++i) {
        const auto &packet = packets[i];
        if (packet.Blocks || packet.Count || !valid_native_draw(packet.Target, packet.Draw, nullptr, 0)
            || !valid_prepared_native_constants(packet.Draw, ConstantBytes.size(), StreamBytes.size())) return false;
    }
    if (Commands.size() + count > UINT32_MAX || Draws.size() + count > UINT32_MAX
        || Targets.size() + count > UINT32_MAX) return false;
    try {
        Draws.reserve(Draws.size() + count);
        Commands.reserve(Commands.size() + count);
        Targets.reserve(Targets.size() + count);
    } catch (const std::bad_alloc &) { return false; }
    catch (ErrorCode error) { if (error != ERROR_OUT_OF_MEMORY) throw; return false; }
    const SdlTarget oldTarget = TargetSet ? CurrentTarget : Back_Buffer_Target();
    const bool oldSet = TargetSet;
    // All constant offsets are owned by this same, still-current batch. Unlike
    // Append_Native_Draw, this path intentionally preserves their exact bytes.
    for (unsigned i = 0; i < count; ++i) {
        Set_Target(packets[i].Target);
        Record_Draw(packets[i].Draw);
    }
    CurrentTarget = oldTarget;
    TargetSet = oldSet;
    return true;
}

SdlOrderedIndirectStats SdlGpuFrame::Ordered_Indirect_Stats() const
{
    const auto *state = ordered_indirect_state(this);
    return state ? state->Statistics : SdlOrderedIndirectStats();
}

void SdlGpuFrame::Ordered_Indirect_Draw_Limit_For_Test(uint32_t limit)
{
    if (auto *state = prepare_ordered_indirect(this)) state->DrawLimitForTest = limit;
}

void SdlGpuFrame::Ordered_Indirect_Arena_Limit_For_Test(uint32_t limit)
{
    if (auto *state = prepare_ordered_indirect(this)) state->ArenaLimitForTest = limit;
}
SdlOrderedIndirectLimits SdlGpuFrame::Ordered_Indirect_Limits() const
{
    SdlOrderedIndirectLimits result;
    if (!GpuDevice || strcmp(SDL_GetGPUDeviceDriver(GpuDevice), "vulkan")) return result;
    const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(GpuDevice);
    result.MultiDraw = SDL_GetBooleanProperty(props, SdlOrderedMultiDrawProperty, false);
    result.FirstInstance = SDL_GetBooleanProperty(props, SdlOrderedFirstInstanceProperty, false);
    const Sint64 limit = SDL_GetNumberProperty(props, SdlOrderedMaxDrawProperty, 0);
    if (limit > 0 && uint64_t(limit) <= UINT32_MAX) result.MaxDrawCount = uint32_t(limit);
    return result;
}

bool SdlGpuFrame::Record_Native_Indexed_Indirect(const SdlTarget &target, const SdlRecordedDraw &common,
    const SdlNativeUniformBlock *blocks, unsigned blockCount, const SdlOrderedIndexedSubrun *entries,
    unsigned count, uint32_t matrixBase, uint64_t expectedBatch, uint64_t expectedGeneration)
{
    auto refuse = [&]() {
        if (auto *state = ordered_indirect_state(this)) ++state->Statistics.Refused;
        return false;
    };
    const char *flag = SDL_getenv("ZH_RIGID_ORDERED_INDIRECT");
    if (flag && strcmp(flag, "0") == 0) return refuse();
    const SdlOrderedIndirectLimits limits = Ordered_Indirect_Limits();
    if (!limits.MultiDraw || !limits.FirstInstance || limits.MaxDrawCount < 2
        || expectedBatch != BatchNumber || expectedGeneration != DeviceGeneration
        || !common.VertexBuffer || !common.IndexBuffer || common.InstanceStride != SdlOrderedMatrixStride
        || common.ModernWaterMaterial || (!blockCount && blocks)
        || !valid_native_draw(target, common, blocks, blockCount)) return refuse();
    uint32_t slots = 0;
    uint64_t instances = 0;
    if (!Sdl_Encode_Ordered_Indirect(entries, count, common.IndexSize, common.IndexOffset,
        matrixBase, StreamBytes.size(), nullptr, slots, instances)) return refuse();
    auto *state = prepare_ordered_indirect(this);
    if (!state) return refuse();
    const size_t bytes = size_t(count) * sizeof(SDL_GPUIndexedIndirectDrawCommand);
    const uint32_t arenaLimit = state->ArenaLimitForTest
        ? std::min(state->ArenaLimitForTest, SdlOrderedIndirectArenaLimit) : SdlOrderedIndirectArenaLimit;
    if (state->Bytes.size() + bytes > arenaLimit) return refuse();
    try {
        state->Bytes.reserve(state->Bytes.size() + bytes);
        state->Records.reserve(state->Records.size() + 1);
    } catch (const std::bad_alloc &) { return refuse(); }
    catch (ErrorCode error) { if (error != ERROR_OUT_OF_MEMORY) throw; return refuse(); }
    if (!state->Buffer) {
        SDL_GPUBufferCreateInfo info = {};
        info.usage = SDL_GPU_BUFFERUSAGE_INDIRECT;
        info.size = SdlOrderedIndirectArenaLimit;
        state->Buffer = SDL_CreateGPUBuffer(GpuDevice, &info);
        if (!state->Buffer) return refuse();
    }
    SdlRecordedDraw draw = common;
    draw.InstanceOffset = matrixBase;
    draw.InstanceCount = slots;
    if (!blockCount && !valid_prepared_native_constants(draw, ConstantBytes.size(), StreamBytes.size())) return refuse();
    const uint32_t drawIndex = uint32_t(Draws.size());
    // The existing recorder validates, reserves all remaining storage, copies
    // uniforms and appends once. On refusal no indirect bytes/records are consumed.
    if (blockCount) {
        if (!Record_Native_Draw(target, draw, blocks, blockCount)) return refuse();
    } else {
        const SdlNativeDrawPacket packet = {target, draw, nullptr, 0};
        if (!Record_Prepared_Native_Draw_Batch(&packet, 1, expectedBatch, expectedGeneration)) return refuse();
    }
    const uint32_t offset = uint32_t(state->Bytes.size());
    state->Bytes.resize(state->Bytes.size() + bytes);
    for (unsigned i = 0; i < count; ++i) {
        const auto &entry = entries[i];
        const SDL_GPUIndexedIndirectDrawCommand command = {entry.IndexCount, entry.InstanceCount,
            entry.FirstIndex, entry.BaseVertex, entry.FirstMatrixSlot};
        memcpy(&state->Bytes[offset + i * sizeof(command)], &command, sizeof(command));
    }
    uint32_t maxDraws = limits.MaxDrawCount;
    if (state->DrawLimitForTest && maxDraws > state->DrawLimitForTest)
        maxDraws = state->DrawLimitForTest;
    state->Records.push_back({drawIndex, offset, count, maxDraws});
    ++state->Statistics.Groups;
    state->Statistics.Subruns += count;
    state->Statistics.Instances += instances;
    state->Statistics.Bytes += bytes;
    return true;
}
