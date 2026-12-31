#pragma once
#include "TLinkJSUIBrokerIO.h"
#if defined(__APPLE__)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <mach/message.h>
#include <sys/stat.h>
#include <TargetConditionals.h>
#ifdef TLINK_UI_BROKER_ENDPOINT_TEST
#include <cstdio>
#endif
#ifdef __OBJC__
#import <Foundation/Foundation.h>
#endif

namespace TLinkJSSDK { namespace UIBroker {
// Fixture-only numeric diagnostics. No peer values or socket paths are logged.
inline void endpointDiagnostic(const char *stage,int code,int detail=0){
#ifdef TLINK_UI_BROKER_ENDPOINT_TEST
    std::fprintf(stderr,"broker route %s code=%d detail=%d\n",stage,code,detail);
#else
    (void)stage;(void)code;(void)detail;
#endif
}
// OS-only observation of an already-connected Unix stream. No PID from wire,
// no UID-only fallback. Unsupported on SDKs/kernels without LOCAL_PEERTOKEN.
// This is identity evidence, not an app-signing requirement or authorization.
inline U::Code peerFromSocket(int fd,Peer &out){
    out={};
#if defined(LOCAL_PEERPID) && defined(LOCAL_PEERTOKEN) && defined(SOL_LOCAL)
    if(fd<0)return U::Code::InvalidArgument;
    int type=0;socklen_t size=sizeof(type);
    if(::getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&size)!=0||size!=sizeof(type)||type!=SOCK_STREAM){
        endpointDiagnostic("peer-type",int(U::Code::Unverified),errno);return U::Code::Unverified;
    }
    sockaddr_storage address{};size=sizeof(address);
    if(::getpeername(fd,reinterpret_cast<sockaddr *>(&address),&size)!=0||address.ss_family!=AF_UNIX){
        endpointDiagnostic("peer-address",int(U::Code::Unverified),errno);return U::Code::Unverified;
    }
    pid_t pid=0;size=sizeof(pid);
    if(::getsockopt(fd,SOL_LOCAL,LOCAL_PEERPID,&pid,&size)!=0||size!=sizeof(pid)||pid<=0){
        endpointDiagnostic("peer-pid",int(U::Code::Unverified),errno);return U::Code::Unverified;
    }
    uid_t uid=0;gid_t gid=0;
    if(::getpeereid(fd,&uid,&gid)!=0){endpointDiagnostic("peer-eid",int(U::Code::Unverified),errno);return U::Code::Unverified;}
    audit_token_t token{};size=sizeof(token);
    if(::getsockopt(fd,SOL_LOCAL,LOCAL_PEERTOKEN,&token,&size)!=0||size!=sizeof(token)){
        endpointDiagnostic("peer-token",int(U::Code::Unsupported),errno);return U::Code::Unsupported;
    }
    Peer p;p.pid=pid;p.uid=uint32_t(uid);p.gid=uint32_t(gid);
    static_assert(sizeof(token)==32,"unexpected Darwin audit token ABI");
    std::memcpy(p.audit.data(),&token,sizeof(token));
    if(!validPeer(p))return U::Code::Unverified;
    out=p;return U::Code::OK;
#else
    (void)fd;return U::Code::Unsupported;
#endif
}
// Own the connected descriptor throughout the exchange. No borrowed fd,
// arbitrary path, listener, or reconnect fallback. A local unique channel
// identity prevents accidentally rejoining a reused numerical descriptor.
class OwnedChannel final {
    IO::Socket socket_;Peer pinned_;uint64_t identity_=0;std::atomic<bool> claimed_{false};
    explicit OwnedChannel(int fd):socket_(fd){}
    static uint64_t nextIdentity(){
        static std::atomic<uint64_t> next{0};uint64_t old=next.load(std::memory_order_relaxed);
        while(old!=UINT64_MAX){
            if(next.compare_exchange_weak(old,old+1,std::memory_order_relaxed))return old+1;
        }
        return 0;
    }
public:
    OwnedChannel(const OwnedChannel &)=delete;OwnedChannel &operator=(const OwnedChannel &)=delete;
    static std::shared_ptr<OwnedChannel> adopt(int ownedFd){
        IO::Socket incoming(ownedFd);
        try{
            auto result=std::shared_ptr<OwnedChannel>(new OwnedChannel(incoming.release()));
            if(!result->socket_.prepare().ok()||peerFromSocket(result->socket_.fd(),result->pinned_)!=U::Code::OK)return {};
            result->identity_=nextIdentity();if(!result->identity_)return {};
            Peer live;if(result->sample(live)!=U::Code::OK)return {};
            return result;
        }catch(...){return {};}
    }
    uint64_t identity()const{return identity_;}
    bool claim(){
        bool unused=false;return claimed_.compare_exchange_strong(unused,true,std::memory_order_acq_rel);
    }
    int fd()const{return socket_.fd();}
    Peer peer()const{return pinned_;}
    U::Code sample(Peer &out)const{
        out={};Peer live;
        const auto code=peerFromSocket(socket_.fd(),live);if(code!=U::Code::OK)return code;
        if(!identity_||!samePeer(pinned_,live))return U::Code::OwnerMismatch;
        out=live;return U::Code::OK;
    }
};
// Explicit local diagnostics only; never creates a filesystem endpoint,
// opens a listener, contacts another app or exports the token. A successful
// same-process socketpair proves this kernel observation is available,
// not app pairing, authority, or real cross-process access.
enum class LocalPeerProbe {Verified,Unsupported,Unverified};
inline LocalPeerProbe probeLocalPeerToken(){
    int fd[2]={-1,-1};
    if(::socketpair(AF_UNIX,SOCK_STREAM,0,fd)!=0)return LocalPeerProbe::Unverified;
    IO::Socket left(fd[0]),right(fd[1]);Peer a,b;
    const auto ca=peerFromSocket(left.fd(),a),cb=peerFromSocket(right.fd(),b);
    if(ca==U::Code::Unsupported||cb==U::Code::Unsupported)return LocalPeerProbe::Unsupported;
    if(ca!=U::Code::OK||cb!=U::Code::OK||a.pid!=getpid()||!samePeer(a,b))return LocalPeerProbe::Unverified;
    Peer after;return peerFromSocket(left.fd(),after)==U::Code::OK&&samePeer(a,after)?
        LocalPeerProbe::Verified:LocalPeerProbe::Unverified;
}
// Native-only rendezvous for cooperating app processes. No JS-visible path,
// listener registration, network endpoint, or implicit entitlement. The app
// owns the unique socket name and its cleanup; never unlink a preexisting path.
class GroupAddress final {
    std::string path_;
    explicit GroupAddress(std::string path):path_(std::move(path)){}
    static std::unique_ptr<GroupAddress> fromDirectory(const std::string &directory,const std::string &leaf){
        if(directory.empty()||directory.front()!='/'||directory.find('\0')!=std::string::npos||
            (directory.size()>1&&directory.back()=='/')||directory.find("//")!=std::string::npos)return {};
        size_t start=1;
        while(start<directory.size()){
            const size_t end=directory.find('/',start);
            const auto part=directory.substr(start,end==std::string::npos?end:end-start);
            if(part=="."||part=="..")return {};
            if(end==std::string::npos)break;
            start=end+1;
        }
        if(leaf.size()!=18||leaf.compare(0,2,"u-")!=0||
            !std::all_of(leaf.begin()+2,leaf.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))return {};
        struct stat entry{};
        if(::lstat(directory.c_str(),&entry)!=0||!S_ISDIR(entry.st_mode))return {};
        const auto path=directory+(directory=="/"?"":"/")+leaf;
        sockaddr_un address{};if(path.size()>=sizeof(address.sun_path))return {};
        return std::unique_ptr<GroupAddress>(new GroupAddress(path));
    }
public:
    GroupAddress(const GroupAddress &)=delete;GroupAddress &operator=(const GroupAddress &)=delete;
#ifdef __OBJC__
    // iOS resolves the actual provisioned App Group using Foundation. Never
    // invent a group or fall back to /tmp or a daemon-owned/global path.
    static std::unique_ptr<GroupAddress> forAppGroup(NSString *group,const std::string &leaf){
#if TARGET_OS_IOS
        @try{try{
            if(!group||![group hasPrefix:@"group."]||group.length<=6||group.length>128)return {};
            NSCharacterSet *invalid=[[NSCharacterSet characterSetWithCharactersInString:@"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-"] invertedSet];
            if([group rangeOfCharacterFromSet:invalid].location!=NSNotFound)return {};
            NSURL *url=[[NSFileManager defaultManager] containerURLForSecurityApplicationGroupIdentifier:group];
            if(!url||!url.isFileURL)return {};
            NSString *directory=url.path.stringByResolvingSymlinksInPath;
            const char *bytes=directory.fileSystemRepresentation;if(!bytes)return {};
            return fromDirectory(bytes,leaf);
        }catch(...){return {};}}@catch(__unused NSException *e){return {};}
#else
        (void)group;(void)leaf;return {};
#endif
    }
#endif
#ifdef TLINK_UI_BROKER_ENDPOINT_TEST
    // Host test only: independent processes in an owned temporary directory.
    static std::unique_ptr<GroupAddress> fixture(const std::string &directory,const std::string &leaf){return fromDirectory(directory,leaf);}
#endif
    const std::string &path()const{return path_;}
};
struct RouteResult {U::Code code=U::Code::BackendUnavailable;std::shared_ptr<OwnedChannel> channel;};
// The endpoint is not an authentication credential. Compare every kernel
// field with the independent native pairing approval before accepting a
// connection; never establish approval from the newly observed socket alone.
inline RouteResult approvedChannel(IO::Socket &socket,const Peer &expected){
    Peer observed;const auto result=peerFromSocket(socket.fd(),observed);
    if(result!=U::Code::OK)return {result,{}};
    if(!samePeer(expected,observed)){
        const int mismatch=int(expected.pid!=observed.pid)|int(expected.uid!=observed.uid)*2|int(expected.gid!=observed.gid)*4|int(expected.audit!=observed.audit)*8;
        endpointDiagnostic("approved-peer-mismatch",int(U::Code::OwnerMismatch),mismatch);return {U::Code::OwnerMismatch,{}};
    }
    auto channel=OwnedChannel::adopt(socket.release());
    if(!channel)return {U::Code::Unverified,{}};
    return samePeer(channel->peer(),expected)?RouteResult{U::Code::OK,std::move(channel)}:RouteResult{U::Code::OwnerMismatch,{}};
}
// Endpoint creation is separate from a run. A native owner allocates a fresh
// non-reused name inside its authorized group and is responsible for retiring
// the owned name in its controlled directory. There is no unlink/rebind or
// deletion of a possibly replaced path here. A descriptor is transferred once.
class GroupListener final {
    IO::Socket socket_;
    explicit GroupListener(int fd):socket_(fd){}
    friend RouteResult acceptApproved(std::unique_ptr<GroupListener>,const Peer &,uint64_t,const U::Stop &);
public:
    GroupListener(const GroupListener &)=delete;GroupListener &operator=(const GroupListener &)=delete;
    static std::unique_ptr<GroupListener> bind(const GroupAddress &address){
        try{
            auto listener=std::unique_ptr<GroupListener>(new GroupListener(::socket(AF_UNIX,SOCK_STREAM,0)));
            if(!listener->socket_.prepare().ok())return {};
            sockaddr_un native{};native.sun_family=AF_UNIX;
            if(address.path().size()>=sizeof(native.sun_path))return {};
            std::memcpy(native.sun_path,address.path().c_str(),address.path().size()+1);
            const auto length=static_cast<socklen_t>(offsetof(sockaddr_un,sun_path)+address.path().size()+1);
            native.sun_len=static_cast<decltype(native.sun_len)>(length);
            if(::bind(listener->socket_.fd(),reinterpret_cast<sockaddr *>(&native),length)!=0||::listen(listener->socket_.fd(),1)!=0)return {};
            return listener;
        }catch(...){return {};}
    }
};
inline std::unique_ptr<GroupListener> bindGroupListener(const GroupAddress &address){return GroupListener::bind(address);}
class RouteBudget final {
    const U::Stop stop_;uint64_t previous_,deadline_;bool valid_;U::Code terminal_=U::Code::OK;
public:
    RouteBudget(uint64_t deadline,U::Stop stop):stop_(std::move(stop)),previous_(IO::nowMs()),deadline_(deadline),
        valid_(stop_&&(previous_>=deadline_||deadline_-previous_<=U::MaxDeadlineMs)){}
    U::Code check(){
        if(terminal_!=U::Code::OK)return terminal_;
        if(!valid_)return terminal_=U::Code::InvalidArgument;
        const auto stopped=stop_();if(stopped!=U::Code::OK)return terminal_=stopped;
        const auto now=IO::nowMs();if(now<previous_)return terminal_=U::Code::BackendUnavailable;
        previous_=now;return now>=deadline_?(terminal_=U::Code::Timeout):U::Code::OK;
    }
    IO::Deadline ioDeadline()const{IO::Deadline d(previous_,1);d.end=deadline_;return d;}
};
// Worker-only one-attempt connect. No routing based on the requested UI
// selector, filesystem data, wire claims or fallback to a different peer.
inline RouteResult connectApproved(const GroupAddress &address,const Peer &expected,uint64_t deadline,const U::Stop &stop){
    try{
        if(!validPeer(expected))return {U::Code::InvalidArgument,{}};
        RouteBudget budget(deadline,stop);auto code=budget.check();if(code!=U::Code::OK)return {code,{}};
        IO::Socket socket(::socket(AF_UNIX,SOCK_STREAM,0));if(!socket.prepare().ok())return {};
        IO::CancellableOps guarded(IO::posixOps(),&budget,[](void *p){return static_cast<RouteBudget *>(p)->check()!=U::Code::OK;});
        const auto io=IO::connectUnix(socket,address.path().c_str(),budget.ioDeadline(),guarded.ops());
        code=budget.check();if(code!=U::Code::OK)return {code,{}};
        if(!io.ok()){endpointDiagnostic("connect",int(io.code),io.error);return {ioCode(io),{}};}
        auto result=approvedChannel(socket,expected);code=budget.check();return code==U::Code::OK?result:RouteResult{code,{}};
    }catch(...){return {};}
}
// Consume the server listener exactly once. Stop, timeout, wrong peer or an
// invalid listener retires it; never wait for a second peer on this approval.
inline RouteResult acceptApproved(std::unique_ptr<GroupListener> listener,const Peer &expected,uint64_t deadline,const U::Stop &stop){
    try{
        if(!listener||!validPeer(expected))return {U::Code::InvalidArgument,{}};
        RouteBudget budget(deadline,stop);auto code=budget.check();if(code!=U::Code::OK)return {code,{}};
        // Provenance comes from the sealed, owned AF_UNIX/SOCK_STREAM descriptor
        // that actually passed bind/listen. Do not accept arbitrary fds or rely
        // on a platform-dependent SO_ACCEPTCONN value. accept() is authoritative.
        const int fd=listener->socket_.fd();
        int type=0;socklen_t length=sizeof(type);
        if(::getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&length)!=0||length!=sizeof(type)||type!=SOCK_STREAM){
            endpointDiagnostic("listener-type",int(U::Code::Unverified),errno);return {U::Code::Unverified,{}};
        }
        sockaddr_storage address{};socklen_t n=sizeof(address);
        if(::getsockname(fd,reinterpret_cast<sockaddr *>(&address),&n)!=0||address.ss_family!=AF_UNIX){
            endpointDiagnostic("listener-address",int(U::Code::Unverified),errno);return {U::Code::Unverified,{}};
        }
        for(;;){
            code=budget.check();if(code!=U::Code::OK)return {code,{}};
            IO::Socket connected(::accept(fd,nullptr,nullptr));
            if(connected.fd()>=0){listener.reset();code=budget.check();if(code!=U::Code::OK)return {code,{}};
                auto result=approvedChannel(connected,expected);code=budget.check();return code==U::Code::OK?result:RouteResult{code,{}};}
            const int e=errno;if(e==EINTR)continue;if(!IO::wouldBlock(e)){endpointDiagnostic("accept",int(U::Code::BackendUnavailable),e);return {};}
            int failure=0;const auto ready=IO::posixWait(nullptr,fd,false,20,failure);
            if(ready<0&&failure!=EINTR)return {};
        }
    }catch(...){return {};}
}
using CurrentContext=std::function<U::Code(U::Context &)>;
inline std::unique_ptr<Lease> openChannelLease(const std::shared_ptr<OwnedChannel> &channel,const Approval &approved,
    const CurrentContext &current,const U::Stop &stop,const U::Clock &clock){
    // Compare the independently approved identity before consuming the channel.
    // Adopting a socket never supplies the approval or the context observer.
    if(!channel||!current||approved.channel!=channel->identity()||!samePeer(approved.peer,channel->peer())||
        !channel->claim())return {};
    const Live live=[channel,current](U::Context &context,Peer &peer,uint64_t &identity){
        const auto code=current(context);if(code!=U::Code::OK)return code;
        identity=channel->identity();return channel->sample(peer);
    };
    return Lease::open(approved,live,stop,clock);
}
// High-level native entry point: transport and typed exchange share the same
// continuous clock, immutable approved run, revocable context and peer. An
// integrator supplies the actual pairing/consent; neither side infers it.
struct EndpointApproval {U::Context context;Peer peer;uint64_t deadline=0;};
inline U::Code checkEndpointApproval(const EndpointApproval &approval,Side side,const CurrentContext &current,const U::Stop &stop){
    try{
        if(!current||!stop||!validPeer(approval.peer)||
            (side==Side::Client&&approval.peer.pid!=approval.context.pid))return U::Code::InvalidArgument;
        const auto stopped=stop();if(stopped!=U::Code::OK)return stopped;
        const auto now=IO::nowMs();if(now>=approval.deadline)return U::Code::Timeout;
        if(approval.deadline-now>U::MaxDeadlineMs)return U::Code::InvalidArgument;
        auto code=U::readiness(approval.context);if(code!=U::Code::OK)return code;
        U::Context live;code=current(live);if(code!=U::Code::OK)return code;
        if(!U::sameOwner(approval.context.owner,live.owner))return U::Code::OwnerMismatch;
        code=U::readiness(live);if(code!=U::Code::OK)return code;
        if(!U::sameContext(approval.context,live))return U::Code::ContextChanged;
        return stop();
    }catch(...){return U::Code::BackendUnavailable;}
}
inline bool groupWorkerThread(){
#if defined(__OBJC__) && TARGET_OS_IOS
    return !NSThread.isMainThread;
#else
    return true;
#endif
}
// The connected socket stays alive until both sides finish their checks. A
// normal close is then expected; a post-close live-peer sample would be false
// on Darwin, so the client reads only the fixed receipt and EOF under its
// independent native context/deadline (no UI data and no new authority here).
inline U::Stop withPinnedPeer(const std::shared_ptr<OwnedChannel> &channel,const U::Stop &context){
    return [channel,context]{
        const auto code=context();if(code!=U::Code::OK)return code;
        Peer observed;return channel?channel->sample(observed):U::Code::Unverified;
    };
}
inline U::Code settlementCode(RouteBudget &budget,IO::Result result){
    const auto status=budget.check();return status!=U::Code::OK?status:result.ok()?U::Code::OK:ioCode(result);
}
inline U::Code finishClient(const std::shared_ptr<OwnedChannel> &channel,uint64_t nonce,uint64_t deadline,const U::Stop &context){
    if(!channel||!nonce)return U::Code::InvalidArgument;
    RouteBudget authenticated(deadline,withPinnedPeer(channel,context));
    auto code=authenticated.check();if(code!=U::Code::OK)return code;
    IO::CancellableOps guarded(IO::posixOps(),&authenticated,[](void *p){return static_cast<RouteBudget *>(p)->check()!=U::Code::OK;});
    const auto sent=writeCloseReceipt(guarded.ops(),channel->fd(),1,nonce,authenticated.ioDeadline());
    if(!sent.ok())return settlementCode(authenticated,sent);
    // A server may close immediately after writing its authenticated final
    // receipt. The result itself was already validated while its peer was
    // live. Only the nonce-bound receipt and EOF can now arrive.
    RouteBudget closing(deadline,context);code=closing.check();if(code!=U::Code::OK)return code;
    IO::CancellableOps finalOps(IO::posixOps(),&closing,[](void *p){return static_cast<RouteBudget *>(p)->check()!=U::Code::OK;});
    auto received=readCloseReceipt(finalOps.ops(),channel->fd(),2,nonce,closing.ioDeadline());
    code=settlementCode(closing,received);if(code!=U::Code::OK)return code;
    received=readCloseEOF(finalOps.ops(),channel->fd(),closing.ioDeadline());
    return settlementCode(closing,received);
}
inline U::Code finishServer(const std::shared_ptr<OwnedChannel> &channel,uint64_t nonce,uint64_t deadline,const U::Stop &context){
    if(!channel||!nonce)return U::Code::InvalidArgument;
    RouteBudget authenticated(deadline,withPinnedPeer(channel,context));
    auto code=authenticated.check();if(code!=U::Code::OK)return code;
    IO::CancellableOps guarded(IO::posixOps(),&authenticated,[](void *p){return static_cast<RouteBudget *>(p)->check()!=U::Code::OK;});
    const auto received=readCloseReceipt(guarded.ops(),channel->fd(),1,nonce,authenticated.ioDeadline());
    code=settlementCode(authenticated,received);if(code!=U::Code::OK)return code;
    const auto sent=writeCloseReceipt(guarded.ops(),channel->fd(),2,nonce,authenticated.ioDeadline());
    if(!sent.ok())return settlementCode(authenticated,sent);
    RouteBudget closing(deadline,context);return closing.check();
}
inline Reply queryGroup(const GroupAddress &address,const EndpointApproval &approval,const CurrentContext &current,
    const U::Stop &stop,const Request &request){
    try{
        if(!groupWorkerThread())return error(request,U::Code::OwnerMismatch);
        if(!validRequest(request,approval.context.geometry))return error(request,U::Code::InvalidArgument);
        const U::Stop check=[&]{return checkEndpointApproval(approval,Side::Client,current,stop);};
        auto route=connectApproved(address,approval.peer,approval.deadline,check);
        if(route.code!=U::Code::OK)return error(request,route.code);
        if(!route.channel)return error(request,U::Code::Unverified);
        auto lease=openChannelLease(route.channel,{approval.context,approval.peer,route.channel->identity(),approval.deadline,Side::Client},current,check,IO::nowMs);
        if(!lease){const auto code=check();return error(request,code==U::Code::OK?U::Code::Unverified:code);}
        bool validated=false;const auto reply=exchange(*lease,IO::posixOps(),route.channel->fd(),request,&validated);
        if(!validated)return reply;
        const auto settled=finishClient(route.channel,request.nonce,approval.deadline,check);
        return settled==U::Code::OK?reply:error(request,settled);
    }catch(...){return error(request,U::Code::BackendUnavailable);}
}
inline U::Code serveGroup(std::unique_ptr<GroupListener> listener,const EndpointApproval &approval,const CurrentContext &current,
    const U::Stop &stop,const Handle &handle){
    try{
        if(!groupWorkerThread())return U::Code::OwnerMismatch;
        if(!handle)return U::Code::InvalidArgument;
        const U::Stop check=[&]{return checkEndpointApproval(approval,Side::Server,current,stop);};
        auto route=acceptApproved(std::move(listener),approval.peer,approval.deadline,check);
        if(route.code!=U::Code::OK)return route.code;
        if(!route.channel)return U::Code::Unverified;
        auto lease=openChannelLease(route.channel,{approval.context,approval.peer,route.channel->identity(),approval.deadline,Side::Server},current,check,IO::nowMs);
        if(!lease){const auto code=check();return code==U::Code::OK?U::Code::Unverified:code;}
        uint64_t nonce=0;const auto served=serveOne(*lease,IO::posixOps(),route.channel->fd(),[&](const Request &request){
            nonce=request.nonce;return handle(request);
        });
        if(served!=U::Code::OK)return served;
        return finishServer(route.channel,nonce,approval.deadline,check);
    }catch(...){return U::Code::BackendUnavailable;}
}
}}
#endif
