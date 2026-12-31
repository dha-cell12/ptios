#pragma once
#include "TLinkJSUIBrokerIO.h"
#if defined(__APPLE__)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <mach/message.h>

namespace TLinkJSSDK { namespace UIBroker {
// OS-only observation of an already-connected Unix stream. No PID from wire,
// no UID-only fallback. Unsupported on SDKs/kernels without LOCAL_PEERTOKEN.
// This is identity evidence, not an app-signing requirement or authorization.
inline U::Code peerFromSocket(int fd,Peer &out){
    out={};
#if defined(LOCAL_PEERPID) && defined(LOCAL_PEERTOKEN) && defined(SOL_LOCAL)
    if(fd<0)return U::Code::InvalidArgument;
    int type=0;socklen_t size=sizeof(type);
    if(::getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&size)!=0||size!=sizeof(type)||type!=SOCK_STREAM)
        return U::Code::Unverified;
    sockaddr_storage address{};size=sizeof(address);
    if(::getpeername(fd,reinterpret_cast<sockaddr *>(&address),&size)!=0||address.ss_family!=AF_UNIX)
        return U::Code::Unverified;
    pid_t pid=0;size=sizeof(pid);
    if(::getsockopt(fd,SOL_LOCAL,LOCAL_PEERPID,&pid,&size)!=0||size!=sizeof(pid)||pid<=0)
        return U::Code::Unverified;
    uid_t uid=0;gid_t gid=0;
    if(::getpeereid(fd,&uid,&gid)!=0)return U::Code::Unverified;
    audit_token_t token{};size=sizeof(token);
    if(::getsockopt(fd,SOL_LOCAL,LOCAL_PEERTOKEN,&token,&size)!=0||size!=sizeof(token))
        return U::Code::Unsupported;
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
}}
#endif
