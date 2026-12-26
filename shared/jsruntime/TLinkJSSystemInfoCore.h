#pragma once
#include <cstdint>

namespace TLinkJSSDK { namespace SystemInfo {
// Process-local Foundation metadata only. No device/user identifiers, available
// memory estimate, peer state, battery side effects or privileged discovery.
constexpr uint64_t MaxExactJSInteger=9007199254740991ULL;
struct Sample {
    int64_t major=0,minor=0,patch=0;
    uint64_t logicalCPUs=0,activeCPUs=0,physicalMemoryBytes=0;
};
inline bool valid(const Sample &sample){
    return sample.major>0&&sample.major<=65535&&sample.minor>=0&&sample.minor<=65535&&
        sample.patch>=0&&sample.patch<=65535&&sample.logicalCPUs>0&&sample.logicalCPUs<=1048576&&
        sample.activeCPUs>0&&sample.activeCPUs<=sample.logicalCPUs&&sample.physicalMemoryBytes>0;
}
inline bool validObservation(uint64_t start,uint64_t finish){
    return start<=finish&&finish<=MaxExactJSInteger;
}
}}
