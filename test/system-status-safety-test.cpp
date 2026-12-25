#include "../shared/TLinkSystemStatus.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
using namespace TLinkSystemStatus;
int main(){
    uint64_t out=19;assert(!multiply(UINT64_MAX,2,out)&&out==19);
    assert(multiply(UINT64_MAX,1,out)&&out==UINT64_MAX);
    assert(multiply(UINT64_MAX,0,out)&&!out);
    assert(!disk(0,0,0,4096).valid&&!disk(100,101,0,4096).valid);
    assert(!disk(100,99,100,4096).valid&&!disk(UINT64_MAX,0,0,2).valid);
    assert(!disk(100,1,1,0).valid);
    assert(!strcmp(spaceCondition(disk(100,0,0,4096)),"full"));
    assert(!strcmp(spaceCondition(disk(100,99,5,4096)),"low"));
    assert(!strcmp(spaceCondition(disk(100,99,6,4096)),"normal"));
    assert(!strcmp(spaceCondition(Disk{}),"unknown"));
    for(uint64_t i=1;i<=100000;++i){const auto value=disk(i,i,i/2,4096);
        assert(value.valid&&value.total==i*4096&&value.free==i*4096&&value.available==i/2*4096);}
    assert(uptime(0)&&uptime(123.5)&&!uptime(-1));
    assert(!uptime(std::nan(""))&&!uptime(std::numeric_limits<double>::infinity()));
    assert(!uptime(std::numeric_limits<double>::max()));
    assert(cpu(1)&&cpu(65536)&&!cpu(0)&&!cpu(65537));
    Battery b;assert(levelState(b)==State::Unsupported&&chargingState(b)==State::Unsupported);
    b.support=State::Available;b.level=0.5;b.state=2;
    assert(levelState(b)==State::Unknown&&chargingState(b)==State::Unknown);
    b.monitoring=true;assert(levelState(b)==State::Available&&chargingState(b)==State::Available);
    b.level=0;b.state=3;assert(levelState(b)==State::Available&&chargingState(b)==State::Available);
    b.level=-1;b.state=0;assert(levelState(b)==State::Unknown&&chargingState(b)==State::Unknown);
    for(double bad:{-2.0,1.01,std::nan(""),std::numeric_limits<double>::infinity()}){b.level=bad;assert(levelState(b)==State::Unavailable);}
    b.state=4;assert(chargingState(b)==State::Unavailable);
    b.support=State::Unavailable;assert(levelState(b)==State::Unavailable);
    assert(!strcmp(runtime(Runtime::Unknown),"unknown"));
    assert(!strcmp(runtime(Runtime::SpringBoard),"springboard_bridge"));
    assert(!strcmp(runtime(Runtime::TrollStore),"streamd"));
    {Admission a,b1,c,d,e;assert(a&&b1&&c&&d&&!e&&pending()==4);}
    assert(!pending());
    std::vector<std::thread> workers;
    for(unsigned i=0;i<8;++i)workers.emplace_back([]{for(unsigned j=0;j<10000;++j){Admission a;assert(pending()<=4);if(a)std::this_thread::yield();}});
    for(auto &worker:workers)worker.join();assert(!pending());
    puts("S1 portable passed: 100k checked disk/unit cases, full/low/overflow, uptime/CPU validation, battery unknown/disabled/invalid, runtime unknown and 80k concurrent admission attempts; zero final admissions.");
}
