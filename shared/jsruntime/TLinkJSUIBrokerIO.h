#pragma once
#include "TLinkJSUIBrokerCore.h"
#include "../TLinkHelperSocketIO.h"
#include <condition_variable>
#include <mutex>

namespace TLinkJSSDK { namespace UIBroker {
namespace IO=TLinkHelperIO;
// Fixed length-prefix framing, much smaller than the legacy helper frame.
// Reads never treat timeout/EOF as a complete frame; no legacy newline mode.
inline U::Code ioCode(IO::Result r){
    return r.code==IO::Code::Timeout?U::Code::Timeout:r.error==ECANCELED?U::Code::Cancelled:U::Code::BackendUnavailable;
}
inline IO::Result readExact(const IO::Ops &ops,int fd,uint8_t *out,size_t size,const IO::Deadline &deadline){
    while(size){
        if(!deadline.remaining(ops.now(ops.context)))return {IO::Code::Timeout};
        int errorValue=0;const auto n=ops.receive(ops.context,fd,out,size,errorValue);
        if(n>0){
            if(size_t(n)>size)return {IO::Code::Read,EIO};
            out+=size_t(n);size-=size_t(n);continue;
        }
        if(n==0)return {IO::Code::Read,EIO};
        if(errorValue==EINTR)continue;
        if(!IO::wouldBlock(errorValue))return {IO::Code::Read,errorValue};
        const auto ready=IO::waitReady(ops,fd,false,deadline);if(!ready.ok())return ready;
    }
    return deadline.remaining(ops.now(ops.context))?IO::Result{IO::Code::Ok}:IO::Result{IO::Code::Timeout};
}
inline IO::Result writeMessage(const IO::Ops &ops,int fd,const std::vector<uint8_t> &body,const IO::Deadline &deadline){
    if(body.empty()||body.size()>MaxFrame)return {IO::Code::TooLarge};
    const auto n=uint32_t(body.size());
    const uint8_t prefix[]={uint8_t(n>>24),uint8_t(n>>16),uint8_t(n>>8),uint8_t(n)};
    const auto status=IO::writeBytes(ops,fd,prefix,sizeof(prefix),deadline);
    return status.ok()?IO::writeBytes(ops,fd,body.data(),body.size(),deadline):status;
}
inline IO::Result readMessage(const IO::Ops &ops,int fd,std::vector<uint8_t> &body,const IO::Deadline &deadline){
    body.clear();uint8_t prefix[4]={};
    const auto first=readExact(ops,fd,prefix,sizeof(prefix),deadline);if(!first.ok())return first;
    const uint32_t n=(uint32_t(prefix[0])<<24)|(uint32_t(prefix[1])<<16)|(uint32_t(prefix[2])<<8)|prefix[3];
    if(!n||n>MaxFrame)return {IO::Code::TooLarge};
    std::vector<uint8_t> next(n);
    const auto status=readExact(ops,fd,next.data(),next.size(),deadline);if(status.ok())body=std::move(next);
    return status;
}
inline U::Code ioFailure(Lease &lease,IO::Result r){
    const auto stopped=lease.check();return stopped==U::Code::OK?ioCode(r):stopped;
}
inline bool validOps(const IO::Ops &ops){return ops.now&&ops.wait&&ops.receive&&ops.send;}
inline IO::Deadline deadlineFor(const IO::Ops &ops,const Lease &lease){
    IO::Deadline result(ops.now(ops.context),1);result.end=lease.deadline();return result;
}
using Handle=std::function<Reply(const Request &)>;
using Post=std::function<bool(const std::function<void()> &)>;
// Worker-to-app read handoff. Posting is native-only and the app callback
// rechecks its own consent/context. Cancellation before claim prevents any
// provider read; cancellation during already-admitted read drops the result.
// Never call this waiting function on the UIKit main thread.
inline Reply handoff(const Request &request,uint64_t deadline,const U::Stop &stop,const U::Clock &clock,
    const Post &post,const Handle &read){
    if(!stop||!clock||!post||!read)return error(request,U::Code::InvalidArgument);
    struct Work {
        enum class Phase {Pending,Reading,Done,Retired};
        std::mutex mutex;std::condition_variable wake;
        Phase phase=Phase::Pending;Reply result;
    };
    std::shared_ptr<Work> state;
    try{state=std::make_shared<Work>();}catch(...){return error(request,U::Code::BackendUnavailable);}
    auto retire=[&](U::Code code){
        std::lock_guard<std::mutex> lock(state->mutex);state->phase=Work::Phase::Retired;
        return error(request,code);
    };
    try{
        const auto before=stop();if(before!=U::Code::OK)return retire(before);
        const uint64_t start=clock();if(start>=deadline||deadline-start>U::MaxDeadlineMs)return retire(U::Code::Timeout);
        const auto hardEnd=std::chrono::steady_clock::now()+std::chrono::milliseconds(deadline-start);
        if(!post([state,request,deadline,clock,read]{
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if(state->phase!=Work::Phase::Pending)return;
                try{if(clock()>=deadline){state->phase=Work::Phase::Done;state->result=error(request,U::Code::Timeout);state->wake.notify_one();return;}}
                catch(...){state->phase=Work::Phase::Done;state->result=error(request,U::Code::BackendUnavailable);state->wake.notify_one();return;}
                state->phase=Work::Phase::Reading;
            }
            Reply result=error(request,U::Code::BackendUnavailable);
            try{result=read(request);}catch(...){}
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if(state->phase!=Work::Phase::Reading)return;
                state->result=std::move(result);state->phase=Work::Phase::Done;
            }
            state->wake.notify_one();
        }))return retire(U::Code::BackendUnavailable);
        uint64_t previous=start;
        for(;;){
            const auto cancelled=stop();if(cancelled!=U::Code::OK)return retire(cancelled);
            const auto now=clock();if(now<previous)return retire(U::Code::BackendUnavailable);
            previous=now;
            if(now>=deadline||std::chrono::steady_clock::now()>=hardEnd)return retire(U::Code::Timeout);
            std::unique_lock<std::mutex> lock(state->mutex);
            if(state->phase==Work::Phase::Done){
                Reply result=std::move(state->result);state->phase=Work::Phase::Retired;lock.unlock();
                const auto after=stop();if(after!=U::Code::OK)return error(request,after);
                const auto final=clock();
                if(final<previous)return error(request,U::Code::BackendUnavailable);
                if(final>=deadline||std::chrono::steady_clock::now()>=hardEnd)return error(request,U::Code::Timeout);
                return result;
            }
            state->wake.wait_for(lock,std::chrono::milliseconds(std::min<uint64_t>(20,deadline-now)));
        }
    }catch(...){return retire(U::Code::BackendUnavailable);}
}
inline Reply exchange(Lease &lease,const IO::Ops &raw,int fd,const Request &request){
    struct Retire{Lease &lease;~Retire(){lease.close();}} retire{lease};
    try{
        if(fd<0||lease.side()!=Side::Client||!validOps(raw)||!validRequest(request,lease.geometry()))return error(request,U::Code::InvalidArgument);
        auto code=lease.begin();if(code!=U::Code::OK)return error(request,code);
        IO::CancellableOps guarded(raw,&lease,[](void *opaque){
            return static_cast<Lease *>(opaque)->check()!=U::Code::OK;
        });
        auto ops=guarded.ops();const auto deadline=deadlineFor(ops,lease);
        const auto sent=writeMessage(ops,fd,encodeRequest(request,lease.geometry()),deadline);
        if(!sent.ok())return error(request,ioFailure(lease,sent));
        code=lease.check();if(code!=U::Code::OK)return error(request,code);
        std::vector<uint8_t> bytes;const auto read=readMessage(ops,fd,bytes,deadline);
        if(!read.ok())return error(request,ioFailure(lease,read));
        Reply response;if(!decodeReply(bytes,request,lease.geometry(),response))return error(request,U::Code::Unverified);
        code=lease.check();return code==U::Code::OK?response:error(request,code);
    }catch(...){return error(request,U::Code::BackendUnavailable);}
}
// Server counterpart: one already-approved connected fd; no listen/connect,
// no user-controlled target/context, no script execution, no input effect.
// The caller owns the descriptor and closes it after this exchange.
inline U::Code serveOne(Lease &lease,const IO::Ops &raw,int fd,const Handle &handle){
    struct Retire{Lease &lease;~Retire(){lease.close();}} retire{lease};
    try{
        if(fd<0||lease.side()!=Side::Server||!validOps(raw)||!handle)return U::Code::InvalidArgument;
        auto code=lease.begin();if(code!=U::Code::OK)return code;
        IO::CancellableOps guarded(raw,&lease,[](void *opaque){
            return static_cast<Lease *>(opaque)->check()!=U::Code::OK;
        });
        auto ops=guarded.ops();const auto deadline=deadlineFor(ops,lease);
        std::vector<uint8_t> bytes;const auto read=readMessage(ops,fd,bytes,deadline);
        if(!read.ok())return ioFailure(lease,read);
        Request request;if(!decodeRequest(bytes,lease.geometry(),request))return U::Code::InvalidArgument;
        code=lease.check();if(code!=U::Code::OK)return code;
        const Reply reply=handle(request);
        code=lease.check();if(code!=U::Code::OK)return code;
        const auto encoded=encodeReply(reply,request,lease.geometry());if(encoded.empty())return U::Code::Unverified;
        const auto sent=writeMessage(ops,fd,encoded,deadline);if(!sent.ok())return ioFailure(lease,sent);
        return lease.check();
    }catch(...){return U::Code::BackendUnavailable;}
}
}}
