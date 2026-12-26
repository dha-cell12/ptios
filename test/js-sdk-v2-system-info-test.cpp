#include "../shared/jsruntime/TLinkJSSystemInfoCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <initializer_list>
using namespace TLinkJSSDK::SystemInfo;
int main(){
    Sample sample;sample.major=26;sample.minor=1;sample.logicalCPUs=8;sample.activeCPUs=6;
    sample.physicalMemoryBytes=std::numeric_limits<uint64_t>::max();
    assert(valid(sample)); // Physical bytes need not fit a JavaScript number.
    for(int64_t value:{int64_t(-1),int64_t(65536),std::numeric_limits<int64_t>::max()}){
        auto invalid=sample;invalid.major=value;assert(!valid(invalid));
        invalid=sample;invalid.minor=value;assert(!valid(invalid));
        invalid=sample;invalid.patch=value;assert(!valid(invalid));
    }
    auto invalid=sample;invalid.major=0;assert(!valid(invalid));
    invalid=sample;invalid.physicalMemoryBytes=0;assert(!valid(invalid));
    invalid=sample;invalid.logicalCPUs=0;assert(!valid(invalid));
    invalid=sample;invalid.logicalCPUs=1048577;assert(!valid(invalid));
    invalid=sample;invalid.activeCPUs=0;assert(!valid(invalid));
    invalid=sample;invalid.activeCPUs=9;assert(!valid(invalid));
    assert(validObservation(0,0)&&validObservation(1,MaxExactJSInteger));
    assert(!validObservation(2,1)&&!validObservation(0,MaxExactJSInteger+1));
    assert(!validObservation(std::numeric_limits<uint64_t>::max(),0));
    puts("SDK v2 system.info field/precision/clock validation PASS; Foundation/device not claimed.");
}
