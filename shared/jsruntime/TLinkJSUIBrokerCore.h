#pragma once
#include "TLinkJSUISelectorCompatCore.h"
#include <array>
#include <atomic>
#include <cstring>
#include <thread>

namespace TLinkJSSDK { namespace UIBroker {
namespace U=UIReady;namespace S=UISelectorCompat;
// A peer is sampled by the OS from an already-connected local endpoint.
// None of these fields are accepted from a request or exposed to JavaScript.
// An exact token is NOT consent, a signed entitlement, or an app allowlist.
struct Peer {
    int64_t pid=0;uint32_t uid=0,gid=0;
    std::array<uint8_t,32> audit{};
};
inline bool validPeer(const Peer &p){
    return p.pid>0&&p.pid<=INT32_MAX&&std::any_of(p.audit.begin(),p.audit.end(),[](uint8_t b){return b!=0;});
}
inline bool samePeer(const Peer &a,const Peer &b){
    return validPeer(a)&&validPeer(b)&&a.pid==b.pid&&a.uid==b.uid&&a.gid==b.gid&&a.audit==b.audit;
}
enum class Side {Client,Server};
struct Approval {
    U::Context context;Peer peer;uint64_t channel=0,deadline=0;
    Side side=Side::Client;
};
// The native caller must supply a separately established owner, explicit app
// consent, authority/privacy and scene/process binding. Transport has no
// discovery, permission escalation, self-attestation, or automatic pairing.
using Live=std::function<U::Code(U::Context &,Peer &,uint64_t &)>;
class Lease final {
    const Approval expected_;const Live live_;const U::Stop stop_;const U::Clock clock_;
    const std::thread::id thread_=std::this_thread::get_id();
    std::atomic<U::Code> terminal_{U::Code::OK};bool used_=false;uint64_t last_;
    Lease(Approval approved,Live live,U::Stop stop,U::Clock clock,uint64_t now):
        expected_(std::move(approved)),live_(std::move(live)),stop_(std::move(stop)),clock_(std::move(clock)),last_(now){}
    U::Code local(){
        if(thread_!=std::this_thread::get_id())return U::Code::OwnerMismatch;
        const auto terminal=terminal_.load(std::memory_order_acquire);if(terminal!=U::Code::OK)return terminal;
        const auto stopped=stop_();if(stopped!=U::Code::OK)return stopped;
        const auto now=clock_();
        if(now<last_)return U::Code::BackendUnavailable;
        last_=now;
        return now>=expected_.deadline?U::Code::Timeout:U::Code::OK;
    }
    U::Code reject(U::Code code){
        U::Code prior=U::Code::OK;
        terminal_.compare_exchange_strong(prior,code,std::memory_order_acq_rel,std::memory_order_acquire);
        return terminal_.load(std::memory_order_acquire);
    }
public:
    Lease(const Lease &)=delete;Lease &operator=(const Lease &)=delete;
    ~Lease(){close();}
    static std::unique_ptr<Lease> open(const Approval &approved,const Live &live,const U::Stop &stop,const U::Clock &clock){
        try{
            if(!live||!stop||!clock||!approved.channel||!validPeer(approved.peer)||U::readiness(approved.context)!=U::Code::OK)return {};
            if((approved.side!=Side::Client&&approved.side!=Side::Server)||
                (approved.side==Side::Client&&approved.peer.pid!=approved.context.pid))return {};
            const auto now=clock();
            if(now>=approved.deadline||approved.deadline-now>U::MaxDeadlineMs)return {};
            std::unique_ptr<Lease> result(new Lease(approved,live,stop,clock,now));
            return result->check()==U::Code::OK?std::move(result):std::unique_ptr<Lease>{};
        }catch(...){return {};}
    }
    uint64_t deadline()const{return expected_.deadline;}
    Side side()const{return expected_.side;}
    U::Geometry geometry()const{return expected_.context.geometry;}
    void close(){(void)reject(U::Code::Cancelled);}
    U::Context context()const{return expected_.context;}
    U::Code check(){
        try{
            auto code=local();if(code!=U::Code::OK)return reject(code);
            U::Context context;Peer peer;uint64_t channel=0;
            code=live_(context,peer,channel);if(code!=U::Code::OK)return reject(code);
            if(!samePeer(expected_.peer,peer)||channel!=expected_.channel||
                !U::sameOwner(expected_.context.owner,context.owner))return reject(U::Code::OwnerMismatch);
            code=U::readiness(context);if(code!=U::Code::OK)return reject(code);
            if(!U::sameContext(expected_.context,context))return reject(U::Code::ContextChanged);
            code=local();return code==U::Code::OK?code:reject(code);
        }catch(...){return reject(U::Code::BackendUnavailable);}
    }
    // One request per approved connection. A lost or invalid reply is never
    // replayed on this lease, even if the operation was read-only.
    U::Code begin(){
        if(thread_!=std::this_thread::get_id())return U::Code::OwnerMismatch;
        if(used_)return U::Code::Expired;
        used_=true;return check();
    }
};
constexpr size_t MaxFrame=8192;
constexpr uint8_t Version=1;
static_assert(int(U::Code::OK)==0&&int(U::Code::InvalidArgument)==1&&int(U::Code::Unsupported)==2&&
    int(U::Code::PermissionDenied)==3&&int(U::Code::OwnerMismatch)==4&&int(U::Code::ContextChanged)==5&&
    int(U::Code::Cancelled)==6&&int(U::Code::Timeout)==7&&int(U::Code::OutputLimit)==8&&
    int(U::Code::BackendUnavailable)==9&&int(U::Code::Expired)==10&&int(U::Code::Unverified)==11&&
    int(U::Code::Ambiguous)==12,"broker v1 error ABI");
static_assert(int(U::Role::Invalid)==0&&int(U::Role::Element)==1&&int(U::Role::Button)==2&&int(U::Role::Link)==3&&
    int(U::Role::Image)==4&&int(U::Role::Heading)==5&&int(U::Role::Adjustable)==6&&int(U::Role::SearchField)==7&&
    int(U::Role::StaticText)==8,"broker v1 role ABI");
static_assert(int(S::Mode::Contains)==0&&int(S::Mode::Exact)==1&&int(S::Mode::Prefix)==2,"broker v1 selector ABI");
enum class Op:uint8_t {Snapshot=1,Find=2,At=3,Present=4,Gone=5};
enum class State:uint8_t {Unknown=0,Snapshot=1,Present=2,Absent=3,Ambiguous=4};
inline bool validOp(Op op){return op>=Op::Snapshot&&op<=Op::Gone;}
struct Request {
    uint64_t nonce=0;Op op=Op::Snapshot;S::Selector selector;U::Point point;
};
inline bool selectorOp(Op op){return op==Op::Find||op==Op::Present||op==Op::Gone;}
inline bool emptySelector(const S::Selector &s){
    return s.role==U::Role::Invalid&&s.text.empty()&&s.identifier.empty()&&s.mode==S::Mode::Contains&&
        !s.caseSensitive&&s.visibleOnly&&!s.clickableOnly&&!s.index;
}
inline bool validRequest(const Request &r,const U::Geometry &g){
    if(!r.nonce||!validOp(r.op)||!U::validGeometry(g))return false;
    if(r.op==Op::At)return emptySelector(r.selector)&&U::validPoint(r.point,g);
    if(r.point.x!=0||r.point.y!=0)return false;
    return selectorOp(r.op)?S::valid(r.selector):emptySelector(r.selector);
}
struct Reply {
    uint64_t nonce=0;Op op=Op::Snapshot;U::Code code=U::Code::BackendUnavailable;
    State state=State::Unknown;bool complete=false;std::vector<U::PublicRow> rows;
};
inline Reply error(const Request &request,U::Code code){
    Reply r;r.nonce=request.nonce;r.op=request.op;r.code=code;return r;
}
inline bool validCode(U::Code code){
    return code>=U::Code::OK&&code<=U::Code::Ambiguous;
}
inline bool validReply(const Reply &r,const Request &request,const U::Geometry &g){
    if(!validRequest(request,g)||r.nonce!=request.nonce||r.op!=request.op||!validCode(r.code)||r.rows.size()>U::MaxRows)return false;
    if(r.code!=U::Code::OK)return r.state==State::Unknown&&!r.complete&&r.rows.empty();
    for(const auto &row:r.rows)if(!U::validRow(row,g))return false;
    if(r.op==Op::Snapshot)return r.state==State::Snapshot;
    if(r.state==State::Unknown)return !r.complete&&r.rows.empty();
    if(r.state==State::Absent)return r.complete&&r.rows.empty();
    if(r.op==Op::Present||r.op==Op::Gone)return r.state==State::Present&&r.rows.empty();
    if(r.op==Op::Find)return r.state==State::Present&&r.rows.size()==(r.complete?1U:0U);
    if(r.op==Op::At){
        if(r.state==State::Present)return r.rows.size()==1&&U::contains(r.rows[0].rect,request.point);
        if(r.state==State::Ambiguous){
            if(r.rows.size()<2)return false;
            for(const auto &row:r.rows)if(!U::contains(row.rect,request.point))return false;
            return true;
        }
    }
    return false;
}
// Typed binary encoding: explicit byte order, version, op, nonce and finite
// coordinates; no JSON keys, raw task, script, credential, or native object.
class Writer {
public:
    std::vector<uint8_t> bytes;
    void u8(uint8_t v){bytes.push_back(v);}
    void u16(uint16_t v){u8(uint8_t(v>>8));u8(uint8_t(v));}
    void u64(uint64_t v){for(int shift=56;shift>=0;shift-=8)u8(uint8_t(v>>shift));}
    void number(double v){static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559,"binary64 geometry");uint64_t bits=0;std::memcpy(&bits,&v,8);u64(bits);}
    void text(const std::string &s){u16(uint16_t(s.size()));bytes.insert(bytes.end(),s.begin(),s.end());}
};
class Reader {
    const std::vector<uint8_t> &bytes_;size_t at_=0;bool ok_=true;
public:
    explicit Reader(const std::vector<uint8_t> &b):bytes_(b),ok_(!b.empty()&&b.size()<=MaxFrame){}
    uint8_t u8(){if(!ok_||at_>=bytes_.size()){ok_=false;return 0;}return bytes_[at_++];}
    uint16_t u16(){const uint16_t a=u8();return uint16_t((a<<8)|u8());}
    uint64_t u64(){uint64_t v=0;for(unsigned i=0;i<8;++i)v=(v<<8)|u8();return v;}
    double number(){const uint64_t bits=u64();double v=0;std::memcpy(&v,&bits,8);return v;}
    std::string text(){
        const size_t n=u16();
        if(!ok_||n>S::MaxPublicFieldBytes||n>bytes_.size()-at_){ok_=false;return {};}
        std::string out(bytes_.begin()+ptrdiff_t(at_),bytes_.begin()+ptrdiff_t(at_+n));at_+=n;
        if(!S::boundedText(out))ok_=false;
        return out;
    }
    bool done()const{return ok_&&at_==bytes_.size();}
};
inline std::vector<uint8_t> encodeRequest(const Request &r,const U::Geometry &g){
    if(!validRequest(r,g))return {};
    Writer w;w.u8(Version);w.u8(uint8_t(r.op));w.u64(r.nonce);
    if(selectorOp(r.op)){
        const auto &s=r.selector;
        w.u8(uint8_t(s.role));w.u8(uint8_t(s.mode));w.u8(uint8_t((s.caseSensitive?1:0)|(s.visibleOnly?2:0)|(s.clickableOnly?4:0)));
        w.u16(uint16_t(s.index));w.text(s.text);w.text(s.identifier);
    }else if(r.op==Op::At){w.number(r.point.x);w.number(r.point.y);}
    return w.bytes.size()<=MaxFrame?std::move(w.bytes):std::vector<uint8_t>{};
}
inline bool decodeRequest(const std::vector<uint8_t> &bytes,const U::Geometry &g,Request &out){
    Reader r(bytes);if(r.u8()!=Version)return false;
    Request v;v.op=Op(r.u8());v.nonce=r.u64();
    if(selectorOp(v.op)){
        auto &s=v.selector;s.role=U::Role(r.u8());s.mode=S::Mode(r.u8());const auto flags=r.u8();
        if(flags&~uint8_t(7))return false;
        s.caseSensitive=(flags&1)!=0;s.visibleOnly=(flags&2)!=0;s.clickableOnly=(flags&4)!=0;
        s.index=r.u16();s.text=r.text();s.identifier=r.text();
    }else if(v.op==Op::At){v.point.x=r.number();v.point.y=r.number();}
    if(!r.done()||!validRequest(v,g))return false;
    out=std::move(v);return true;
}
inline std::vector<uint8_t> encodeReply(const Reply &r,const Request &request,const U::Geometry &g){
    if(!validReply(r,request,g))return {};
    Writer w;w.u8(Version);w.u8(uint8_t(r.op));w.u64(r.nonce);w.u8(uint8_t(r.code));w.u8(uint8_t(r.state));
    w.u8(r.complete?1:0);w.u16(uint16_t(r.rows.size()));
    for(const auto &row:r.rows){w.u8(uint8_t(row.role));w.number(row.rect.x);w.number(row.rect.y);w.number(row.rect.width);w.number(row.rect.height);}
    return w.bytes.size()<=MaxFrame?std::move(w.bytes):std::vector<uint8_t>{};
}
inline bool decodeReply(const std::vector<uint8_t> &bytes,const Request &request,const U::Geometry &g,Reply &out){
    Reader r(bytes);if(r.u8()!=Version)return false;
    Reply v;v.op=Op(r.u8());v.nonce=r.u64();v.code=U::Code(r.u8());v.state=State(r.u8());
    const auto complete=r.u8();if(complete>1)return false;v.complete=complete==1;
    const size_t n=r.u16();if(n>U::MaxRows)return false;
    for(size_t i=0;i<n;++i){
        U::PublicRow row;row.role=U::Role(r.u8());row.rect.x=r.number();row.rect.y=r.number();row.rect.width=r.number();row.rect.height=r.number();
        v.rows.push_back(row);
    }
    if(!r.done()||!validReply(v,request,g))return false;
    out=std::move(v);return true;
}
}}
