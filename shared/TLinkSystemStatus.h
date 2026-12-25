#ifndef TLINK_SYSTEM_STATUS_H
#define TLINK_SYSTEM_STATUS_H
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>
namespace TLinkSystemStatus {
enum class Runtime {Unknown,SpringBoard,TrollStore};
enum class State {Available,Unknown,Unavailable,Unsupported,Stale};
inline const char *name(State state){switch(state){case State::Available:return "available";case State::Unavailable:return "unavailable";
    case State::Unsupported:return "unsupported";case State::Stale:return "stale";default:return "unknown";}}
inline const char *runtime(Runtime value){switch(value){case Runtime::SpringBoard:return "springboard_bridge";case Runtime::TrollStore:return "streamd";default:return "unknown";}}
inline bool multiply(uint64_t a,uint64_t b,uint64_t &out){if(b&&a>UINT64_MAX/b)return false;out=a*b;return true;}
struct Disk {bool valid=false;uint64_t total=0,free=0,available=0;};
inline Disk disk(uint64_t blocks,uint64_t freeBlocks,uint64_t availableBlocks,uint64_t blockBytes){
    Disk value;
    if(!blocks||!blockBytes||freeBlocks>blocks||availableBlocks>freeBlocks)return value;
    if(!multiply(blocks,blockBytes,value.total)||!multiply(freeBlocks,blockBytes,value.free)||!multiply(availableBlocks,blockBytes,value.available))return Disk{};
    value.valid=true;return value;
}
inline const char *spaceCondition(const Disk &value){return !value.valid?"unknown":!value.available?"full":value.available<=value.total/20?"low":"normal";}
inline bool uptime(double seconds){return std::isfinite(seconds)&&seconds>=0&&seconds<=double(UINT64_MAX/1000);}
inline bool cpu(uint64_t count){return count>0&&count<=65536;}
struct Battery {
    State support=State::Unsupported;
    bool monitoring=false;
    double level=-1;
    int state=0; // UIDevice: 0 unknown, 1 unplugged, 2 charging, 3 full.
};
inline State levelState(const Battery &b){return b.support!=State::Available?b.support:!b.monitoring||b.level==-1?State::Unknown:
    std::isfinite(b.level)&&b.level>=0&&b.level<=1?State::Available:State::Unavailable;}
inline State chargingState(const Battery &b){return b.support!=State::Available?b.support:!b.monitoring||b.state==0?State::Unknown:
    b.state>=1&&b.state<=3?State::Available:State::Unavailable;}
struct Raw {
    bool os=false,machine=false,processors=false,memory=false,uptimeKnown=false;
    int64_t major=0,minor=0,patch=0;
    char hardwareMachine[65]={};
    uint64_t processorsTotal=0,processorsActive=0,physicalMemory=0;
    double uptimeSeconds=0;
    Disk storage;
    Battery battery;
    State lowPower=State::Unsupported;bool lowPowerEnabled=false;
};
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> count{0};return count;}
class Admission {
    bool active_=false;
public:
    Admission(){unsigned count=pending().load();while(count<4){if(pending().compare_exchange_weak(count,count+1)){active_=true;break;}}}
    ~Admission(){if(active_)pending().fetch_sub(1);}
    explicit operator bool()const{return active_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
}
#endif
