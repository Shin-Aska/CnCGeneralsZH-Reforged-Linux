// Whole-batch admission is shared by the native draw and these CPU-only checks.
#include "test_harness.h"
#include "W3DDevice/GameClient/ProjectedShadowGpu.h"

#include <cstddef>
#include <limits>

namespace {

ProjectedShadowGpu::Descriptor decal(unsigned width, unsigned height, unsigned step = 1)
{
    ProjectedShadowGpu::Descriptor d = {};
    d.Grid[2] = width;
    d.Grid[3] = height;
    d.Offsets[0] = step;
    d.LayerScale[1] = 10.0f;
    return d;
}

} // namespace

TEST(projected_shadow_terrain_size_budget_handles_boundaries_and_overflow)
{
    unsigned heights = 0, flips = 0;
    CHECK(ProjectedShadowGpu::TerrainByteSizes(2, 2, heights, flips));
    CHECK_EQ(heights, 36u);
    CHECK_EQ(flips, 4u);
    CHECK(ProjectedShadowGpu::TerrainByteSizes(390, 440, heights, flips));
    CHECK_EQ(heights + flips, 3422048u);
    CHECK(!ProjectedShadowGpu::TerrainByteSizes(0, 440, heights, flips));
    CHECK(!ProjectedShadowGpu::TerrainByteSizes(440, 1, heights, flips));
    CHECK(!ProjectedShadowGpu::TerrainByteSizes(8192, 8192, heights, flips));
    CHECK(!ProjectedShadowGpu::TerrainByteSizes(std::numeric_limits<unsigned>::max(), 2, heights, flips));
    CHECK(!ProjectedShadowGpu::TerrainByteSizes(2, std::numeric_limits<unsigned>::max(), heights, flips));
}

TEST(projected_shadow_batch_requires_complete_ordered_coverage)
{
    ProjectedShadowGpu::Descriptor descriptors[] = {decal(9, 5), decal(2, 2)};
    descriptors[1].Offsets[1] = 45;
    descriptors[1].Offsets[2] = 192;
    unsigned patches = 0;
    CHECK(ProjectedShadowGpu::ValidateBatch(descriptors, 2, 49, 198, 32, 32, patches));
    CHECK_EQ(patches, 2u);
    descriptors[1].Offsets[1] = 44;
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, 2, 49, 198, 32, 32, patches));
    descriptors[1].Offsets[1] = 45;
    descriptors[1].Offsets[2] = 198;
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, 2, 49, 198, 32, 32, patches));
    descriptors[1].Offsets[2] = 192;
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, 2, 48, 198, 32, 32, patches));
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, 2, 49, 197, 32, 32, patches));
    CHECK(!ProjectedShadowGpu::ValidateBatch(nullptr, 2, 49, 198, 32, 32, patches));
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, 0, 0, 0, 32, 32, patches));
    CHECK(!ProjectedShadowGpu::ValidateBatch(descriptors, ProjectedShadowGpu::MaxDescriptors + 1,
        49, 198, 32, 32, patches));
}

TEST(projected_shadow_steps_clipping_and_every_patch_tail)
{
    for (unsigned step = 1; step <= 2; ++step) {
        for (unsigned cells = 1; cells <= 2 * ProjectedShadowGpu::PatchCells; ++cells) {
            auto d = decal(cells + 1, 2, step);
            unsigned patches = 0;
            CHECK(ProjectedShadowGpu::ValidateBatch(&d, 1, (cells + 1) * 2,
                cells * 6, 256, 256, patches));
            CHECK_EQ(patches, (cells + ProjectedShadowGpu::PatchCells - 1) / ProjectedShadowGpu::PatchCells);
        }
    }
    auto d = decal(9, 5, 2);
    d.Grid[0] = 14; // Last active sample is half-cell 30 in a 31-sample row.
    unsigned patches = 0;
    CHECK(ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 16, 16, patches));
    ++d.Grid[0];
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 16, 16, patches));
    d.Grid[0] = 0;
    d.Offsets[0] = 3;
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 16, 16, patches));
    d.Offsets[0] = 0;
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 16, 16, patches));
}

TEST(projected_shadow_rejects_nonfinite_and_oversized_batches_before_draw)
{
    auto d = decal(9, 5);
    unsigned patches = 0;
    d.U[2] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 32, 32, patches));
    d.U[2] = 0;
    d.LayerScale[0] = std::numeric_limits<float>::infinity();
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 45, 192, 32, 32, patches));
    d = decal(208, 208);
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, ProjectedShadowGpu::MaxVertices,
        ProjectedShadowGpu::MaxIndices, 256, 256, patches));
    d = decal(2, 2);
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, ProjectedShadowGpu::MaxVertices + 1,
        6, 32, 32, patches));
    CHECK(!ProjectedShadowGpu::ValidateBatch(&d, 1, 4,
        ProjectedShadowGpu::MaxIndices + 1, 32, 32, patches));
    CHECK_EQ(sizeof(ProjectedShadowGpu::Patch), size_t(112));
    CHECK_EQ(offsetof(ProjectedShadowGpu::Descriptor, Offsets) + 3 * sizeof(unsigned), size_t(28));
}

TEST(projected_shadow_failed_request_does_not_poison_later_valid_terrain)
{
    int device = 0, terrain = 0, map = 0, replacement = 0;
    const ProjectedShadowGpu::TerrainKey failed = {&device, &terrain, &map, 11, 8, 390, 440};
    auto current = failed;
    CHECK(current == failed);
    ++current.Revision;
    CHECK(!(current == failed));
    current = failed; current.Map = &replacement;
    CHECK(!(current == failed));
    current = failed; current.Terrain = &replacement;
    CHECK(!(current == failed));
    current = failed; current.Device = &replacement;
    CHECK(!(current == failed));
    current = failed; ++current.Generation;
    CHECK(!(current == failed));
    current = failed; ++current.Width;
    CHECK(!(current == failed));
    current = failed; ++current.Height;
    CHECK(!(current == failed));
    CHECK(!(ProjectedShadowGpu::TerrainKey() == failed));
}
