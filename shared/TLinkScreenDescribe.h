#ifndef TLINK_SCREEN_DESCRIBE_H
#define TLINK_SCREEN_DESCRIBE_H
#include "TLinkNativeBudget.h"
#include <functional>
#include <string>
namespace TLinkScreenDescribe {
static const size_t MaxOutput=128*1024,MaxWork=512*1024;
struct Options {
    uint64_t timeoutMs=3000,ocrTimeoutMs=1500;
    size_t outputBytes=64*1024,maxElements=64;
    bool ax=true,ocr=false,retainFrame=false;
};
inline bool valid(const Options &v){return v.timeoutMs>=50&&v.timeoutMs<=4000&&v.ocrTimeoutMs>=25&&v.ocrTimeoutMs<=3000&&
    v.outputBytes>=8192&&v.outputBytes<=MaxOutput&&v.maxElements>=1&&v.maxElements<=128;}
class Work {
    size_t bytes_=0;
public:
    bool admit(size_t bytes){if(bytes>MaxWork-bytes_)return false;bytes_+=bytes;return true;}
    size_t used()const{return bytes_;}
};
// Process-local bounded observations, in addition to existing image/AX admission.
inline std::atomic<unsigned> &pending(){static std::atomic<unsigned> value{0};return value;}
class Admission {
    bool admitted_=false;
public:
    Admission(){unsigned count=pending().load();while(count<2){if(pending().compare_exchange_weak(count,count+1)){admitted_=true;break;}}}
    ~Admission(){if(admitted_)pending().fetch_sub(1);}
    explicit operator bool()const{return admitted_;}
    Admission(const Admission &)=delete;Admission &operator=(const Admission &)=delete;
};
class FrameLease {
    uint32_t value_=0;std::shared_ptr<const void> snapshot_;std::function<bool(uint32_t)> release_;
public:
    explicit FrameLease(std::function<bool(uint32_t)> release):release_(std::move(release)){}
    ~FrameLease(){reset();}
    void set(uint32_t value){value_=value;}
    uint32_t value()const{return value_;}
    const std::shared_ptr<const void> &snapshot()const{return snapshot_;}
    void snapshot(std::shared_ptr<const void> value){snapshot_=std::move(value);}
    void transfer(){value_=0;snapshot_.reset();}
    bool reset()noexcept{if(!value_){snapshot_.reset();return true;}try{if(!release_(value_))return false;value_=0;snapshot_.reset();return true;}catch(...){return false;}}
    FrameLease(const FrameLease &)=delete;FrameLease &operator=(const FrameLease &)=delete;
};
inline FrameLease *&captureSlot(){static thread_local FrameLease *value=nullptr;return value;}
using CaptureScope=TLinkScopedSlot<FrameLease *,captureSlot>;
inline FrameLease *takeCapture(){auto value=captureSlot();captureSlot()=nullptr;return value;}
struct AdoptPublished {
    FrameLease *lease;uint32_t &published;
    ~AdoptPublished(){if(lease&&published)lease->set(published);}
};
inline const char *stopCode(const TLinkNativeBudgetPtr &budget){
    if(!budget)return nullptr;
    switch(budget->reason()){case TLinkNativeStop::Cancelled:return "cancelled";case TLinkNativeStop::Deadline:return "timeout";
        case TLinkNativeStop::OutputLimit:return "response_too_large";default:return nullptr;}
}
struct Context {
    std::string bundle,generation;int64_t pid=0;
    bool valid=false,changed=false;
};
enum class Consistency {Unknown,EndpointsEqual,Changed};
inline Consistency compare(const Context &before,const Context &after,bool geometryKnown,bool geometryChanged){
    if(before.changed||after.changed||geometryChanged)return Consistency::Changed;
    if(!before.valid||!after.valid)return Consistency::Unknown;
    if(before.bundle!=after.bundle||before.pid!=after.pid||
       (!before.generation.empty()&&!after.generation.empty()&&before.generation!=after.generation))return Consistency::Changed;
    return geometryKnown?Consistency::EndpointsEqual:Consistency::Unknown;
}
}
#endif
