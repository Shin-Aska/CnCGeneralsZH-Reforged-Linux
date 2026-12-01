#include "Platform/RigidTaskLifetimeGuard.h"
#include "Platform/RigidTaskRunGuard.h"
#include <cstdio>

struct Mesh { unsigned Value; };
struct Task { Task *Next = nullptr; };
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
    Mesh meshes[256];
    RigidTaskLifetimeGuard::Counter<Mesh> repeated;
    // Releasing every task must leave at least one independent owner.
    for (unsigned i = 0; i < 255; ++i) CHECK(repeated.Append(meshes, 256));
    CHECK(!repeated.Append(meshes, 256));

    RigidTaskLifetimeGuard::Counter<Mesh> independent;
    for (auto &mesh : meshes) CHECK(independent.Append(&mesh, 2));
    RigidTaskLifetimeGuard::Counter<Mesh> noOwner;
    CHECK(!noOwner.Append(meshes, 1));

    Task a, b, distinct;
    Task *seen[256] = {};
    unsigned count = 1;
    seen[0] = &a;
    Task *tail = nullptr;
    CHECK(!RigidTaskRunGuard::RejectDuplicate(seen, count, &distinct, &tail));
    CHECK(count == 1 && tail == nullptr);
    CHECK(RigidTaskRunGuard::RejectDuplicate(seen, count, &a, &tail));
    CHECK(count == 0 && tail == &a);

    count = 2;
    seen[0] = &a;
    seen[1] = &b;
    tail = nullptr;
    CHECK(RigidTaskRunGuard::RejectDuplicate(seen, count, &a, &tail));
    CHECK(count == 0 && tail == &b);
    std::printf("ordered lifetime/cycle checks=%u failures=%u\n", checks, failures);
    return failures ? 1 : 0;
}
