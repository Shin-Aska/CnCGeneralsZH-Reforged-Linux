/* Exact fork/join forcing over an immutable shore batch; no engine state. */
#pragma once
#include "Platform/WaterShoreSource.h"
#include <algorithm>
#include <cstdio>
#include <vector>
#include <cstring>
#include <limits>

namespace WaterShoreWork {
using Job=void (*)(int,void *);
using Dispatch=void (*)(int,int,Job,void *);
class Source {
    const WaterShoreSource::Batch &batch_;
    Dispatch dispatch_;
    bool verify_;
    static constexpr size_t ChunkCells=512;
    struct Work {
        const WaterShoreSource::Batch *batch;
        const WaterShoreSource::Batch::Temporal *temporal;
        const WaterShoreHistory::Cell *nodes;
        size_t count;
        double *rates;
        static void Run(int index,void *opaque) {
            const auto &work=*static_cast<const Work *>(opaque);
            const size_t first=size_t(index)*ChunkCells;
            const size_t count=(std::min)(ChunkCells,work.count-first);
            work.batch->EvaluateRange(*work.temporal,work.nodes+first,count,work.rates+first);
        }
    };
public:
    explicit Source(const WaterShoreSource::Batch &batch,Dispatch dispatch,bool verify=false)
        :batch_(batch),dispatch_(dispatch),verify_(verify) {}
    void operator()(double time,const WaterShoreHistory::Cell *nodes,size_t count,double *rates) const {
        // Bound dispatch conversion and keep small fields on the original serial
        // path. No memory, cache, game object or topology is changed by a worker.
        const size_t chunks=count/ChunkCells+(count%ChunkCells!=0);
        const bool parallel=dispatch_ && count>=ChunkCells*4 && chunks<=size_t((std::numeric_limits<int>::max)());
        if(!parallel) batch_(time,nodes,count,rates);
        else {
            const auto temporal=WaterShoreSource::Batch::PrepareTime(time);
            Work work{&batch_,&temporal,nodes,count,rates};
            dispatch_(int(chunks),1,&Work::Run,&work); // synchronous: stack refs outlive every job
        }
        if(verify_) {
            // Opt-in actual production-pool oracle. Allocation and reporting occur
            // after the join on the caller, and never in a worker.
            std::vector<double> expected(count);
            batch_(time,nodes,count,expected.data());
            const bool equal=!count || std::memcmp(expected.data(),rates,count*sizeof(double))==0;
            std::fprintf(stderr,"water-shore-work: cells=%zu chunks=%zu parallel=%u rates_equal=%u\n",count,chunks,unsigned(parallel),unsigned(equal));
            if(!equal) std::copy(expected.begin(),expected.end(),rates);
        }
    }
};
}
