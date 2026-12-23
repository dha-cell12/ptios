#include "../shared/TLinkTouchProfile.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <stdexcept>
namespace T=TLinkTouchProfile;
int main(){
    for(unsigned n=0;n<100000;++n){
        T::Plan plan;plan.task=n%2?63:62;plan.duration=int(n%60001);plan.finger=int(n%20);
        const size_t size=plan.task==62?1:2+n%119;plan.frames.resize(size);
        for(size_t i=0;i<size;++i){plan.frames[i].points[0].x=20+double(i);plan.frames[i].points[0].y=30+n%400;}
        assert(T::valid(plan,1000,2000));
        T::State state;unsigned down=0,moves=0,up=0;uint64_t previous=0;
        const bool ok=T::run(plan,state,[&](int phase,const T::Frame &){if(phase==0)++down;else ++moves;},
            [&](uint64_t offset){assert(offset>=previous);previous=offset;return true;},[]{return false;});
        if(state.down)++up;
        assert(ok&&down==1&&up==1&&moves==size-1&&previous==uint64_t(plan.duration)*1000000);
        assert(state.last.points[0].x==plan.frames.back().points[0].x);
        auto invalid=plan;invalid.frames[0].points[0].x=-1;assert(!T::valid(invalid,1000,2000));
        invalid=plan;invalid.count=4;assert(!T::valid(invalid,1000,2000));
    }
    T::Plan plan;plan.task=63;plan.duration=100;plan.frames.resize(10);
    for(auto &frame:plan.frames){frame.points[0].x=100;frame.points[0].y=200;}
    for(unsigned fail=0;fail<10;++fail){
        T::State state;unsigned frames=0,ups=0;
        try{T::run(plan,state,[&](int,const T::Frame &){if(frames++==fail)throw std::runtime_error("emit");},[](uint64_t){return true;},[]{return false;});}
        catch(const std::runtime_error &){}
        if(state.down)++ups;assert(ups==1&&frames==fail+1);
        state=T::State{};frames=0;
        const bool ok=T::run(plan,state,[&](int,const T::Frame &){++frames;},[](uint64_t){return true;},[&]{return frames>fail;});
        assert(!ok&&state.down&&frames<=fail+1);
    }
    T::State stopped;assert(!T::run(plan,stopped,[](int,const T::Frame &){assert(false);},[](uint64_t){return true;},[]{return true;})&&!stopped.down);
    for(int fingers:{2,3}){plan.task=64;plan.zoom=true;plan.count=fingers;plan.finger=20-fingers;
        for(auto &frame:plan.frames)for(int n=0;n<fingers;++n){frame.points[n].x=100+n;frame.points[n].y=200;}
        assert(T::valid(plan,1000,2000));plan.finger++;assert(!T::valid(plan,1000,2000));}
    plan.frames[0].points[0].x=std::numeric_limits<double>::infinity();assert(!T::valid(plan,1000,2000));
    puts("Touch profile core passed: 100k complete timelines/endpoints/owned-down plans, bounds/finger/zoom checks, pre-stop and every-frame throw/cancel cleanup state.");
}
