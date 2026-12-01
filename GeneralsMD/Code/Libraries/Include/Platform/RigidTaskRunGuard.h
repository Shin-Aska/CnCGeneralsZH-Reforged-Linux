// A prospective run never owns/releases nodes until every pointer is unique.
#pragma once
namespace RigidTaskRunGuard {
template<class Task> inline bool RejectDuplicate(Task *const *tasks,unsigned &count,Task *candidate,Task **cycleTail=nullptr) {
    for(unsigned i=0;i<count;++i) if(tasks[i]==candidate) {
        if(cycleTail)*cycleTail=count?tasks[count-1]:nullptr;
        count=0; // reject the WHOLE run, never expose a partial cyclic group
        return true;
    }
    return false;
}
}
