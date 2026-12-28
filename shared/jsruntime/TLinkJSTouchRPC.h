#pragma once
#include "TLinkJSTouchCore.h"
#include "../TLinkHelperSocketIO.h"
#include <string>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <thread>
#include <mutex>
#include <chrono>
#include <utility>
namespace TLinkJSSDK { namespace Touch { namespace RPC {
constexpr uint64_t WindowMs=5000,ReplyReserveMs=250,MaxTime=9007199254740991ULL;
struct Window {
    uint64_t issued=0,expires=0;
    bool valid()const{return issued<=MaxTime&&expires<=MaxTime&&expires>issued&&expires-issued<=WindowMs;}
    bool live(uint64_t now)const{return valid()&&now>=issued&&now<expires;}
    uint64_t executionEnd()const{return valid()&&expires-issued>ReplyReserveMs?expires-ReplyReserveMs:0;}
    bool admits(uint64_t now,uint32_t duration)const{
        return live(now)&&now<executionEnd()&&uint64_t(duration)<executionEnd()-now;
    }
};
inline Result failure(Code code,bool unknown=false){Result r;r.code=code;r.started=unknown;r.cleanupComplete=!unknown;return r;}
inline bool stableCode(const char *value,Code &out){
    if(!value)return false;
    for(Code code:{Code::OK,Code::InvalidArgument,Code::Unsupported,Code::PermissionDenied,Code::LicenseRequired,Code::Busy,
        Code::Cancelled,Code::Timeout,Code::OwnerMismatch,Code::ContextChanged,Code::GeometryTransformUnsupported,Code::OutputLimit,Code::BackendUnavailable,Code::OutcomeUncertain}){
        if(std::string(value)==name(code)){out=code;return true;}
    }return false;
}
// Metadata-only peer monitor. Its cadence is independent of the number of HID
// frames; it never dispatches/retries a native operation or changes its ID.
class PeerWatch {
    std::function<Code()> poll_;
    std::atomic<Code> status_{Code::BackendUnavailable};
    std::mutex mutex_;std::condition_variable changed_;bool closing_=false;
    std::thread worker_;
public:
    explicit PeerWatch(std::function<Code()> poll):poll_(std::move(poll)){
        Code initial=Code::BackendUnavailable;try{if(poll_)initial=poll_();}catch(...){}
        status_.store(initial,std::memory_order_release);
        if(initial!=Code::OK)return;
        try{worker_=std::thread([this]{
            for(;;){
                {std::unique_lock<std::mutex> lock(mutex_);if(changed_.wait_for(lock,std::chrono::milliseconds(50),[&]{return closing_;}))return;}
                Code code=Code::BackendUnavailable;try{code=poll_();}catch(...){}
                status_.store(code,std::memory_order_release);if(code!=Code::OK)return;
            }
        });}catch(...){status_.store(Code::BackendUnavailable,std::memory_order_release);}
    }
    Code status()const{return status_.load(std::memory_order_acquire);}
    ~PeerWatch(){
        {std::lock_guard<std::mutex> lock(mutex_);closing_=true;}changed_.notify_all();if(worker_.joinable())worker_.join();
    }
    PeerWatch(const PeerWatch &)=delete;PeerWatch &operator=(const PeerWatch &)=delete;
};
}}}
