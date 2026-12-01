#include "Platform/RigidOrderedRanges.h"
#include <cstdio>

using namespace RigidOrderedRanges;
static unsigned checks = 0, failures = 0;

#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        ++failures; \
        std::printf("FAIL %u: %s\n", __LINE__, #condition); \
    } \
} while (0)

int main()
{
    const Range a{0, 0, 6, 0, 4}, b{0, 6, 6, 4, 4};
    Range ranges[256];
    float worlds[256][16] = {};
    for (unsigned i = 0; i < 256; ++i) {
        ranges[i] = i % 2 ? a : b;
        worlds[i][0] = worlds[i][5] = worlds[i][10] = worlds[i][15] = 1;
    }

    // Nonadjacent geometry stays in source order, while identical worlds reuse a row.
    Plan plan;
    CHECK(MakePlan(ranges, worlds[0], 256, plan));
    CHECK(plan.RunCount == 256 && plan.MatrixCount == 1 && plan.UniqueWorlds == 1);
    for (unsigned i = 0; i < 256; ++i) {
        CHECK(plan.Runs[i].FirstMatrixSlot == 0 && plan.Runs[i].Count == 1);
        CHECK(plan.Runs[i].FirstSource == i && Same(plan.Runs[i].Geometry, ranges[i]));
    }

    // A single instanced packet needs contiguous matrix slots even for equal worlds.
    for (auto &range : ranges) range = a;
    CHECK(MakePlan(ranges, worlds[0], 256, plan));
    CHECK(plan.RunCount == 1 && plan.MatrixCount == 256 && plan.UniqueWorlds == 1);
    for (unsigned i = 1; i < 256; ++i) CHECK(plan.Matrices[i].Reuse == 0);

    ranges[1] = b;
    ranges[3] = b;
    CHECK(MakePlan(ranges, worlds[0], 4, plan));
    CHECK(plan.RunCount == 4 && plan.MatrixCount == 1);
    worlds[3][12] = 1;
    CHECK(MakePlan(ranges, worlds[0], 4, plan));
    CHECK(plan.MatrixCount == 2 && plan.UniqueWorlds == 2);
    CHECK(plan.Runs[3].FirstMatrixSlot == 1);

    // A later singleton may reuse a row published by an earlier instanced packet.
    ranges[0] = ranges[1] = a;
    ranges[2] = b;
    CHECK(MakePlan(ranges, worlds[0], 3, plan));
    CHECK(plan.RunCount == 2 && plan.MatrixCount == 2 && plan.UniqueWorlds == 1);
    CHECK(plan.Runs[0].FirstSource == 0 && plan.Runs[0].Count == 2);
    CHECK(plan.Runs[1].FirstSource == 2 && plan.Runs[1].FirstMatrixSlot == 0);

    CHECK(!MakePlan(nullptr, worlds[0], 4, plan));
    CHECK(!MakePlan(ranges, nullptr, 4, plan));
    CHECK(!MakePlan(ranges, worlds[0], 1, plan));
    CHECK(!MakePlan(ranges, worlds[0], 257, plan));
    CHECK(plan.RunCount == 0 && plan.MatrixCount == 0 && plan.UniqueWorlds == 0);
    std::printf("ordered plan checks=%u failures=%u\n", checks, failures);
    return failures ? 1 : 0;
}
