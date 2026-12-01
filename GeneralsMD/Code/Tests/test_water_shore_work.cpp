#include "Platform/WaterShoreWork.h"
#include <atomic>
#include <thread>
#include <cfenv>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);std::exit(1); } } while(0)
static unsigned threads=3;
static std::atomic<unsigned> dispatches{0},jobs{0};
void dispatch(int count,int,WaterShoreWork::Job job,void *opaque) {
    ++dispatches;
    std::atomic<int> next{count-1}; // reverse claim order, independent output slots
    auto run=[&]() { std::fesetround(FE_TONEAREST);for(;;) { const int i=next.fetch_sub(1);if(i<0)break;job(i,opaque);++jobs; } };
    std::vector<std::thread> workers;
    for(unsigned i=1;i<threads;++i) workers.emplace_back(run);
    run();for(auto &worker:workers)worker.join();
}
struct Fixture {
    int width=33,height=25;std::vector<uint8_t> heights;
    std::vector<WaterOpticalContext::Polygon> polygons;WaterOpticalContext::Field field;
    Fixture() {
        heights.resize(size_t(width)*height);
        for(int y=0;y<height;++y)for(int x=0;x<width;++x)heights[size_t(y)*width+x]=uint8_t(x>=24?20:(std::max)(0,x-14));
        WaterOpticalContext::Polygon polygon;polygon.points={{0,0,10},{320,0,10},{320,240,10},{0,240,10}};polygons.push_back(polygon);
        CHECK(WaterOpticalContext::Build(heights.data(),width,height,0,10,1,10,polygons,field));
    }
};
template<class Batch>void build(Batch &source,const Fixture &f) {
    CHECK(source.Build(f.heights.data(),f.width,f.height,0,10,1,f.polygons,{{10,&f.field}})==WaterShoreHistory::BuildResult::Ready);
}
bool same(const std::vector<WaterShoreHistory::State>&a,const std::vector<WaterShoreHistory::State>&b) {
    return a.size()==b.size() && (a.empty() || !std::memcmp(a.data(),b.data(),a.size()*sizeof(a[0])));
}
int main() {
    std::fesetround(FE_TONEAREST);Fixture fixture;
    WaterShoreSource::Batch source;WaterShoreSource::Batch oracle;build(source,fixture);build(oracle,fixture);
    CHECK(!source.Cells().empty());
    std::vector<WaterShoreHistory::Cell> cells;
    for(size_t n=0;n<25317;++n) cells.push_back(source.Cells()[n%source.Cells().size()]);
    // Include every original context and invalid source IDs, plus irregular tails.
    cells[123].sourceIndex=uint32_t(-1);
    size_t compared=0;
    for(unsigned workerCount:{1u,3u,7u}) {
        threads=workerCount;WaterShoreWork::Source parallel(source,&dispatch),serial(source,nullptr);
        for(size_t count:{size_t(0),size_t(1),size_t(511),size_t(512),size_t(2047),size_t(2048),cells.size()})
            for(double time:{0.0,.05,.1,.199999999,1.7,6.3,17.0,3600.0}) {
                std::vector<double> expected(count+2,-123),actual(count+2,-123),disabled(count+2,-123);
                oracle(time,cells.data(),count,expected.data()+1);
                parallel(time,cells.data(),count,actual.data()+1);serial(time,cells.data(),count,disabled.data()+1);
                CHECK(!std::memcmp(expected.data(),actual.data(),expected.size()*sizeof(double)));
                CHECK(!std::memcmp(expected.data(),disabled.data(),expected.size()*sizeof(double)));
                compared+=count;
            }
    }
    CHECK(dispatches>0 && jobs>dispatches);
    // History remains serial after the forcing join. Compare committed, partial
    // preview, repeated time, fixed boundaries, catch-up decay, rewind and refresh.
    using namespace WaterShoreHistory;
    cells.clear();for(int y=0;y<64;++y)for(int x=0;x<64;++x)cells.push_back({x,y,10,uint32_t((y*64+x)%source.Contexts().size())});
    History actual,expected;CHECK(actual.Install({},cells,7,0)==BuildResult::Ready);CHECK(expected.Install({},cells,7,0)==BuildResult::Ready);
    WaterShoreWork::Source parallel(source,&dispatch);
    for(double time:{0.0,.013,.077,.1,.101,.199,.2,.49,3.25,3.25,0.0,.1}) {
        CHECK(actual.Advance(time,parallel)==expected.Advance(time,oracle));
        CHECK(same(actual.Committed(),expected.Committed()));
        CHECK(same(actual.Preview(parallel),expected.Preview(oracle)));
        CHECK(same(actual.Preview(parallel),expected.Preview(oracle)));
        Mapping mapping={0,0,320,320,64,64};std::vector<uint32_t>a(4096,0x12345678),b=a;
        auto coverage=[](const State &s,double,double,double) { return WaterShoreSource::CoverageFromBreakup(s,.73); };
        CHECK(RasterizeAlpha(actual.Domain(),actual.Preview(parallel),mapping,10,time,coverage,a));
        CHECK(RasterizeAlpha(expected.Domain(),expected.Preview(oracle),mapping,10,time,coverage,b));CHECK(a==b);
    }
    // Changed mutable inputs have no stale cache; a failed/cleared source also
    // keeps the original zero-rate semantics for out-of-range source indices.
    source.Clear();oracle.Clear();std::vector<double>a(25317,-1),b=a;
    cells.resize(25317);parallel(1.5,cells.data(),cells.size(),a.data());oracle(1.5,cells.data(),cells.size(),b.data());CHECK(a==b);
    fixture.field.exposure.assign(fixture.field.exposure.size(),70);build(source,fixture);build(oracle,fixture);
    parallel(1.5,cells.data(),cells.size(),a.data());oracle(1.5,cells.data(),cells.size(),b.data());CHECK(!std::memcmp(a.data(),b.data(),a.size()*sizeof(double)));
    std::printf("PASS %zu rate values bitwise; %u dispatches/%u jobs; independent original serial batch, changed inputs, full history + packed atlas equality\n",compared,dispatches.load(),jobs.load());
}
