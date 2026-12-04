#include <windows.h>
#include <excpt.h>
#include <stdbool.h>

typedef int (*Filter)(int, EXCEPTION_POINTERS *);
static _Thread_local Filter active_filter;

/* __try1 emits the reference to this function in the x64 scope table. */
__attribute__((used)) static LONG seh_filter(EXCEPTION_POINTERS *exception, void *frame)
{
    (void)frame;
    return active_filter(exception->ExceptionRecord->ExceptionCode, exception);
}

bool ZhRunWithSeh(void (*call)(void *), void *context, Filter filter)
{
    Filter previous = active_filter;
    volatile bool completed = false;
    active_filter = filter;
    __try1(seh_filter)
    call(context);
    completed = true;
    __except1
    active_filter = previous;
    return completed;
}
