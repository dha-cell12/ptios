#ifndef TLINK_DIAGNOSTIC_LOG_STREAM_FIXTURE_COUNTER_H
#define TLINK_DIAGNOSTIC_LOG_STREAM_FIXTURE_COUNTER_H
#include <cstddef>
#include <cstdint>

// Test-only decoder of the public stream's canonical uint64 decimal counters.
// Use a unit reader so the native test can validate NSString UTF-16 directly,
// and the same overflow/grammar logic can be regression-tested portably.
namespace TLinkDiagnosticStreamFixture {
template<class Unit> bool parseCounter(size_t length,Unit unit,uint64_t &out){
    if(!length||length>20)return false;
    uint64_t n=0;
    for(size_t i=0;i<length;++i){
        const auto ch=unit(i);
        if(ch<'0'||ch>'9'||(i==0&&ch=='0'&&length>1))return false;
        const uint64_t digit=uint64_t(ch-'0');
        if(n>(UINT64_MAX-digit)/10)return false;
        n=n*10+digit;
    }
    out=n;return true;
}
}
#endif
