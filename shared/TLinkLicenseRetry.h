#pragma once
#include <cstdint>
#include <limits>

namespace TLinkLicenseRetry {
inline std::int64_t FailureCount(std::int64_t previous) {
    // Preserve the historical negative/default behavior without overflowing
    // before applying the existing cap of sixteen failures.
    return previous >= 15 ? 16 : previous + 1;
}
inline std::uint64_t Deadline(std::uint64_t now,std::uint64_t delay) {
    const auto maximum=std::numeric_limits<std::uint64_t>::max();
    return delay>maximum-now?maximum:now+delay;
}

// Caller serializes this process-local supplement. The persisted epoch remains
// the identity and restart fallback; it never substitutes for a fresh read.
class Window {
    std::uint64_t epoch_=0,started_=0,delay_=0;
    bool valid_=false;
public:
    static constexpr std::uint64_t Invalid=std::numeric_limits<std::uint64_t>::max();
    void clear(){epoch_=started_=delay_=0;valid_=false;}
    void start(std::uint64_t epoch,std::uint64_t monotonic,std::uint64_t delay){
        if(!epoch||monotonic==Invalid){clear();return;}
        epoch_=epoch;started_=monotonic;delay_=delay;valid_=true;
    }
    bool allows(std::uint64_t epoch,std::uint64_t wall,std::uint64_t monotonic){
        if(!epoch){clear();return true;}
        if(monotonic==Invalid||(valid_&&monotonic<started_)){
            clear();return epoch<=wall;
        }
        if(!valid_||epoch_!=epoch){
            // Learn a new persisted deadline once. Keep the expired observation
            // too, so a later backward wall jump cannot resurrect its delay.
            start(epoch,monotonic,epoch>wall?epoch-wall:0);
        }
        return monotonic-started_>=delay_;
    }
};
}
