// Optional scratch allocation without coupling shared renderer math to the engine.
#pragma once
#include <cstddef>
#include <limits>
#include <new>
#include <type_traits>
#include <utility>
namespace OptionalAllocation {
// The project's throwing operator new may throw ErrorCode. Its public nothrow
// form reports allocation failure as nullptr. Normalize ONLY raw allocation;
// constructors and renderer callbacks still keep their original exceptions.
template<class T> struct Allocator {
    using value_type = T;
    using is_always_equal = std::true_type;
    template<class U> struct rebind { using other = Allocator<U>; };
    Allocator() noexcept = default;
    template<class U> Allocator(const Allocator<U> &) noexcept {}
    T *allocate(std::size_t count) {
        static_assert(alignof(T) <= alignof(std::max_align_t), "optional scratch needs ordinary alignment");
        if (count > (std::numeric_limits<std::size_t>::max)() / sizeof(T)) throw std::bad_alloc();
        void *bytes = ::operator new(count * sizeof(T), std::nothrow);
        if (!bytes) throw std::bad_alloc();
        return static_cast<T *>(bytes);
    }
    void deallocate(T *bytes, std::size_t) noexcept { ::operator delete(bytes); }
};
template<class T,class U> bool operator==(const Allocator<T> &,const Allocator<U> &) noexcept { return true; }
template<class T,class U> bool operator!=(const Allocator<T> &,const Allocator<U> &) noexcept { return false; }
// Engine users supply the actual enum type/value. No numeric error-code copy and
// no catch-all around rendering: every non-memory engine error is rethrown.
template<class Error, Error OutOfMemory, class Operation> bool Try(Operation &&operation) {
    try { return std::forward<Operation>(operation)(); }
    catch (const std::bad_alloc &) { return false; }
    catch (Error error) { if (error != OutOfMemory) throw; return false; }
}
}
