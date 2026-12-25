#include "../shared/TLinkScreenGeometry.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace TLinkScreenGeometry;
static Snapshot fixture(int scale=2){
    Sample sample;sample.valid=true;sample.ui=sample.fixed=Size{390,844};
    sample.scale=scale;sample.nativeScale=3;sample.nativePixels=Size{1170,2532};
    Tracker tracker;auto a=tracker.observe(sample,100);
    return captured(a,tracker.observe(sample,101),Size{390.0*scale,844.0*scale});
}
static void roundTrips(){
    for(int scale=1;scale<=3;++scale)for(int angle=1;angle<=4;++angle){
        auto snapshot=fixture(scale);snapshot.captureOrientation=orientation(angle);
        snapshot.uiMappingVerified=true; // synthetic provider with known test ground truth
        if(angle>=3)snapshot.sample.ui=Size{844,390};
        for(int i=0;i<10000;++i){
            const Point normalized{(i%101)/100.0,((i*37)%101)/100.0};
            for(Space from:{Space::Pixels,Space::CapturePoints,Space::Normalized,Space::UIPoints}){
                Size size;assert(extent(snapshot,from,size));
                const Point input{normalized.x*size.width,normalized.y*size.height};
                for(Space to:{Space::Pixels,Space::CapturePoints,Space::Normalized,Space::UIPoints}){
                    Point output,back;assert(!convert(snapshot,from,to,input,output));assert(!convert(snapshot,to,from,output,back));
                    assert(std::abs(back.x-input.x)<1e-9&&std::abs(back.y-input.y)<1e-9);
                }
            }
        }
        // Independent corner oracle, including the landscape direction convention.
        Point expected[4]={{0,0},{1,1},{1,0},{0,1}},output;
        assert(!convert(snapshot,Space::UIPoints,Space::Normalized,Point{0,0},output));
        assert(output.x==expected[angle-1].x&&output.y==expected[angle-1].y);
    }
}
static void invalidAndRounding(){
    auto s=fixture();Point output{7,8};Rect result{7,8,9,10};
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    for(double bad:{nan,inf,-inf,-1.0,781.0}){
        assert(convert(s,Space::Pixels,Space::Normalized,Point{bad,0},output));assert(output.x==7&&output.y==8);
    }
    assert(convert(s,Space::UIPoints,Space::Pixels,Point{},output));
    assert(!convert(s,Space::Pixels,Space::Normalized,Point{-1,9000},output,true));assert(output.x==0&&output.y==1);
    assert(!convert(s,Space::CapturePoints,Space::Pixels,Point{0.25,0.75},output,false,true));assert(output.x==1&&output.y==2);
    assert(convert(s,Space::Pixels,Space::Normalized,Point{},output,false,true));
    assert(!convert(s,Space::Normalized,Space::Pixels,Point{1,1},output));assert(output.x==780&&output.y==1688);
    // Far edge is a boundary, never silently substituted with the last pixel.
    assert(!convertRect(s,Space::CapturePoints,Space::Pixels,Rect{0.2,0.7,1.3,2.1},result,false,true));
    assert(result.x==0&&result.y==1&&result.width==3&&result.height==5);
    for(Rect bad:{Rect{0,0,0,1},Rect{0,0,-1,1},Rect{nan,0,1,1},Rect{1e308,0,1e308,1},Rect{781,0,1,1}})
        assert(convertRect(s,Space::Pixels,Space::Pixels,bad,result));
    assert(!convertRect(s,Space::Pixels,Space::Pixels,Rect{-1,-1,3,3},result,true));
    assert(result.x==0&&result.y==0&&result.width==2&&result.height==2);
    assert(convertRect(s,Space::Pixels,Space::Normalized,Rect{0,0,1,1},result,false,true));
    assert(!validSize(Size{}));assert(!validSize(Size{-1,1}));assert(!validPixels(Size{1.5,2}));
    assert(!validPixels(Size{32768,32768}));assert(!validScale(nan));assert(!validScale(0));assert(!validScale(9));
    uint64_t ageMs=55;assert(!age(s,99,ageMs)&&ageMs==55);assert(!age(s,UINT64_MAX,ageMs));assert(age(s,110,ageMs)&&ageMs==10);
}
static void observations(){
    Tracker tracker;Sample sample=fixture().sample;
    auto a=tracker.observe(sample,100),b=tracker.observe(sample,101);assert(a.generation==b.generation);
    auto held=captured(a,b,Size{780,1688});const auto oldGeneration=held.generation;
    sample.ui=Size{844,390};auto rotated=tracker.observe(sample,102);assert(rotated.generation>oldGeneration);
    assert(!captured(a,rotated,Size{780,1688}).contextStable);
    assert(!captured(a,b,Size{780,1688},false).contextStable); // kept screenshot
    for(Size mismatch:{Size{1170,2532},Size{780,1500},Size{390,844}}){
        auto frame=captured(a,b,mismatch);assert(frame.captured&&!frame.uiMappingVerified&&frame.captureOrientation==Orientation::Unknown);
    }
    assert(!captured(a,b,Size{1e300,2}).captured);
    assert(held.generation==oldGeneration&&held.sample.ui.width==390&&held.sample.scale==2);
    // Nested conversion context restoration, exception unwind, and TLS isolation.
    assert(!context());{
        Scope outer(&held);assert(context()==&held);
        try{Scope inner(&rotated);assert(context()==&rotated);throw std::runtime_error("injected");}catch(const std::runtime_error&){}
        assert(context()==&held);std::thread other([&]{assert(!context());Scope scope(&rotated);assert(context()==&rotated);});other.join();
        assert(context()==&held);
    }assert(!context());
    std::atomic<int> count{0};std::vector<std::thread> workers;
    for(int i=0;i<8;++i)workers.emplace_back([&]{for(int n=0;n<10000;++n){auto value=tracker.observe(sample,103);assert(value.generation>oldGeneration);++count;}});
    for(auto &worker:workers)worker.join();assert(count==80000);
}
int main(){roundTrips();invalidAndRounding();observations();
    puts("G1 portable passed: 1.92M bidirectional transforms, four synthetic orientations, 1x/2x/3x, explicit edge/round/clamp bounds, mismatch/unknown/clock faults, immutable snapshots, nested TLS unwind and 80k concurrent observations. Device mapping remains unverified.");}
