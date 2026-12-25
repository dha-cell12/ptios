#include "../shared/TLinkDiagnosticLogQuery.h"
#include "../shared/TLinkConsoleLogBudget.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <thread>
#include <vector>
using namespace TLinkDiagnosticLogQuery;
int main(){
    Options o;assert(o.valid());
    assert(match(o,Severity::Unknown,false,0));
    o.sinceMs=10;o.untilMs=20;assert(!match(o,Severity::Unknown,false,0));
    assert(match(o,Severity::Unknown,true,10)&&match(o,Severity::Unknown,true,20));
    assert(!match(o,Severity::Unknown,true,9)&&!match(o,Severity::Unknown,true,21));
    o.severity=Severity::Error;assert(!match(o,Severity::Unknown,true,15)&&match(o,Severity::Error,true,15));
    for(unsigned bad=0;bad<12;++bad){Options value;
        if(bad==0)value.maxLines=0;if(bad==1)value.maxLines=201;if(bad==2)value.maxBytes=2047;if(bad==3)value.maxBytes=65537;
        if(bad==4)value.maxScanLines=0;if(bad==5)value.maxScanLines=513;if(bad==6)value.timeoutMs=0;if(bad==7)value.timeoutMs=251;
        if(bad==8)value.sinceMs=value.untilMs+1;if(bad==9)value.untilMs=MaxEpoch+1;
        if(bad==10)value.maxBytes=SIZE_MAX;if(bad==11)value.maxLines=SIZE_MAX;assert(!value.valid());
    }
    uint64_t total=UINT64_MAX-1;add(total);assert(total==UINT64_MAX);add(total);assert(total==UINT64_MAX);
    std::mt19937 random(731);
    for(unsigned n=0;n<100000;++n){Options value;value.maxLines=1+random()%200;value.maxBytes=2048+random()%(65536-2048+1);
        Output output(value);size_t used=2048,rows=0;
        for(unsigned j=0;j<32;++j){const size_t bytes=j==0&&n%7==0?SIZE_MAX:random()%8193;
            const bool expected=rows<value.maxLines&&bytes<value.maxBytes-used;
            assert(output.admit(bytes)==expected);if(expected){used+=bytes+1;++rows;}
            assert(output.used()==used&&output.rows()==rows&&used<=value.maxBytes);
        }
        value.maxBytes=2048;Output empty(value);assert(!empty.admit(1)&&empty.used()==2048&&!empty.rows());
    }
    const char16_t emoji[]={u'x',0xd83d,0xdea6,u'y'};
    assert(TLinkConsoleLogPrefix(4,2,[&](size_t i){return emoji[i];})==1);
    assert(TLinkConsoleLogPrefix(4,3,[&](size_t i){return emoji[i];})==3);
    {Admission a,b,c;assert(a&&b&&!c&&pending()==2);}assert(!pending());
    std::vector<std::thread> workers;
    for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i){Admission lease;assert(pending()<=2);if(lease)std::this_thread::yield();}});
    for(auto &worker:workers)worker.join();assert(!pending());
    puts("L2a portable passed: strict numeric policy ranges, inclusive time/unknown severity, 100k independent byte/row quotas including SIZE_MAX, saturating dropped counters, UTF16 scalar boundary and 80k concurrent query admissions; zero final admissions.");
}
