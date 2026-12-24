// Complete preceding adapters from 8834eb8f; includes remain outside namespaces.
namespace PriorSaturatedTime {
namespace Gesture {
class TLinkGestureTimeline {
    uint64_t start_, duration_;
public:
    TLinkGestureTimeline(uint64_t start, uint64_t duration):start_(start),duration_(duration){}
    uint64_t target(unsigned step, unsigned intervals) const {
        if (!intervals) return start_;
        const uint64_t index = std::min(step, intervals);
        const uint64_t offset = (duration_ / intervals) * index + (duration_ % intervals) * index / intervals;
        return offset > UINT64_MAX - start_ ? UINT64_MAX : start_ + offset;
    }
    uint64_t remaining(uint64_t now, unsigned step, unsigned intervals) const {
        const uint64_t at = target(step, intervals);return now < at ? at - now : 0;
    }
    bool wait(unsigned step, unsigned intervals) const {
        if (TLinkNativeStopped()) return false;
        const uint64_t delay = remaining(TLinkNativeNowNs(), step, intervals);
        return (!delay || TLinkNativeWaitNs(delay)) && !TLinkNativeStopped();
    }
};
}
namespace Image {
inline uint64_t TLinkImageExpiry(uint64_t now, uint64_t ttl) {
    return ttl > UINT64_MAX - now ? UINT64_MAX : now + ttl;
}
}
namespace Socket {
struct Deadline {
    uint64_t end=0;bool valid=false;
    Deadline(uint64_t now,int timeout){if(timeout<=0)return;valid=true;const uint64_t span=static_cast<uint64_t>(timeout>30000?30000:timeout);end=now>UINT64_MAX-span?UINT64_MAX:now+span;}
    int remaining(uint64_t now)const{return !valid||now>=end?0:static_cast<int>(std::min<uint64_t>(end-now,30000));}
};
}
namespace Runtime {
class TLinkHelperRuntimeWindow {
    uint64_t end_;
public:
    TLinkHelperRuntimeWindow(uint64_t now,uint64_t duration){duration=std::min<uint64_t>(300000,duration);end_=now>UINT64_MAX-duration?UINT64_MAX:now+duration;}
    int budget(uint64_t now,int maximum)const{return maximum<=0||now>=end_?0:static_cast<int>(std::min<uint64_t>(static_cast<uint64_t>(maximum),end_-now));}
    bool expired(uint64_t now)const{return now>=end_;}
};
}
namespace Retry {
inline std::uint64_t Deadline(std::uint64_t now,std::uint64_t delay) {
    const auto maximum=std::numeric_limits<std::uint64_t>::max();
    return delay>maximum-now?maximum:now+delay;
}
}
}
