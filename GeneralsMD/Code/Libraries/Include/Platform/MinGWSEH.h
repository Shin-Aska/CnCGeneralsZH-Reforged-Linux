// GCC does not implement the MSVC __try statement. Keep the guarded call in a
// C frame with a Windows exception table, outside the caller's C++ unwind data.
#pragma once
#include <windows.h>

using ZhExceptionFilter = int (*)(int, EXCEPTION_POINTERS *);
extern "C" bool ZhRunWithSeh(void (*call)(void *), void *context, ZhExceptionFilter filter);

template <class F>
bool ZhGuardWindowsCall(F call, ZhExceptionFilter filter)
{
    return ZhRunWithSeh([](void *context) { (*static_cast<F *>(context))(); }, &call, filter);
}

inline int ZhAccessViolationFilter(int code, EXCEPTION_POINTERS *)
{
    return static_cast<DWORD>(code) == EXCEPTION_ACCESS_VIOLATION
        ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

inline int ZhHandleStructuredException(int, EXCEPTION_POINTERS *)
{
    return EXCEPTION_EXECUTE_HANDLER;
}
