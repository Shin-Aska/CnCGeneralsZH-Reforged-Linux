#include "Common/Errors.h"
#include "Platform/OptionalAllocation.h"
#include "Platform/RigidOrderedRanges.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <vector>
// Match GameMemory's actual throwing ErrorCode contract and public nothrow
// failure semantics. The tests inject the enum, never stand in std::bad_alloc for it.
static unsigned failure = 0, injected = 0;
void *operator new(std::size_t bytes) {
    const unsigned mode = failure; failure = 0;
    if (mode) { ++injected; if (mode == 1) throw std::bad_alloc(); throw ERROR_OUT_OF_MEMORY; }
    if (void *p = std::calloc(1, bytes ? bytes : 1)) return p;
    throw ERROR_OUT_OF_MEMORY;
}
void *operator new(std::size_t bytes, const std::nothrow_t &) noexcept {
    try { return ::operator new(bytes); } catch (...) { return nullptr; }
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete(void *p, const std::nothrow_t &) noexcept { std::free(p); }
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
struct ConstructorError { ConstructorError() { throw ERROR_BUG; } };
int main() {
    // A fresh optional Plan may fail without consuming a queued source/task.
    failure = 2;
    std::unique_ptr<RigidOrderedRanges::Plan> plan(new (std::nothrow) RigidOrderedRanges::Plan);
    CHECK(!plan && failure == 0 && injected == 1);
    for (unsigned mode : {1u, 2u}) {
        unsigned committed = 0, ordinary = 0;
        const unsigned tasks[] = {0,1,2,3};
        failure = mode;
        const bool accepted = OptionalAllocation::Try<ErrorCode, ERROR_OUT_OF_MEMORY>([&] {
            std::vector<unsigned> scratch;
            scratch.reserve(4); // default allocator: actual throwing enum reaches Try
            for (auto task : tasks) scratch.push_back(task);
            committed = unsigned(scratch.size());
            return true;
        });
        CHECK(!accepted && failure == 0 && committed == 0);
        if (!accepted) for (auto task : tasks) { CHECK(task == ordinary); ++ordinary; }
        CHECK(ordinary == 4); // exact once, original source order
    }
    bool propagated = false;
    try {
        OptionalAllocation::Try<ErrorCode, ERROR_OUT_OF_MEMORY>([]() -> bool { throw ERROR_BUG; });
    } catch (ErrorCode error) { propagated = error == ERROR_BUG; }
    CHECK(propagated);
    propagated = false;
    try {
        OptionalAllocation::Try<ErrorCode, ERROR_OUT_OF_MEMORY>([]() -> bool { throw std::logic_error("renderer error"); });
    } catch (const std::logic_error &) { propagated = true; }
    CHECK(propagated);
    // Shared library scratch normalizes raw allocation only, without Errors.h.
    failure = 2;
    bool refused = false;
    try { std::vector<unsigned, OptionalAllocation::Allocator<unsigned>> scratch; scratch.reserve(4); }
    catch (const std::bad_alloc &) { refused = true; }
    CHECK(refused && failure == 0);
    failure = 2; refused = false;
    try { auto owner = std::allocate_shared<unsigned>(OptionalAllocation::Allocator<unsigned>{}, 7); (void)owner; }
    catch (const std::bad_alloc &) { refused = true; }
    CHECK(refused && failure == 0);
    propagated = false;
    try { auto owner = std::allocate_shared<ConstructorError>(OptionalAllocation::Allocator<ConstructorError>{}); (void)owner; }
    catch (ErrorCode error) { propagated = error == ERROR_BUG; }
    CHECK(propagated); // constructor/render errors are never allocation refusal
    unsigned committed = 0;
    CHECK((OptionalAllocation::Try<ErrorCode, ERROR_OUT_OF_MEMORY>([&] { committed = 4; return true; })));
    CHECK(committed == 4);
    std::printf("PASS actual ErrorCode/std allocation refusal; exact ordinary replay; non-memory rethrow; shared raw-allocation normalization\n");
}
