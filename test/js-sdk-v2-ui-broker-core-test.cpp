#include "js-sdk-v2-own-app-read-fixture.h"
#include "../shared/jsruntime/TLinkJSUIBrokerIO.h"
#include "../shared/jsruntime/TLinkJSUIBrokerApp.h"
#include <cassert>
#include <cstdio>
namespace B=TLinkJSSDK::UIBroker;
namespace U=TLinkJSSDK::UIReady;
namespace R=TLinkJSSDK::OwnAppRead;
namespace S=TLinkJSSDK::UISelectorCompat;
namespace IO=TLinkHelperIO;
using U::Code;
struct Host {
    FixtureOwnApp::Fixture app;
    U::Context context;B::Peer peer;uint64_t channel=55,tick=100;
    unsigned checks=0;bool stopped=false;
    explicit Host(bool mixed=false):app(mixed),context(app.registry->context()){
        peer.pid=context.pid;peer.uid=501;peer.gid=501;peer.audit[0]=9;peer.audit[31]=7;
    }
    B::Live live(){return [this](U::Context &c,B::Peer &p,uint64_t &id){++checks;c=context;p=peer;id=channel;return Code::OK;};}
    std::unique_ptr<B::Lease> open(B::Side side=B::Side::Client){return B::Lease::open({context,peer,channel,900,side},live(),
        [this]{return stopped?Code::Cancelled:Code::OK;},[this]{return tick;});}
};
static B::Request query(B::Op op){
    B::Request r;r.nonce=12345;r.op=op;
    if(B::selectorOp(op)){
        r.selector.role=U::Role::Button;r.selector.text="Public";r.selector.identifier="button";
        r.selector.mode=S::Mode::Exact;
    }else if(op==B::Op::At)r.point={5,6};
    return r;
}
static B::Reply respond(Host &h,const B::Request &request){
    auto session=h.app.open();assert(session);
    R::DeclaredFields approved;approved.token=h.app.buttonToken;approved.visible=U::Proof::Verified;
    approved.label={true,"Public"};approved.value={true,""};approved.identifier={true,"button"};
    std::vector<R::DeclaredFields> declared{approved};
    return B::respond(*session,request,h.context,declared,[&](S::Criterion c,const std::string &candidate){
        return (c==S::Criterion::Text?request.selector.text:request.selector.identifier)==candidate;
    });
}
static void wireAndApp(){
    for(bool mixed:{false,true}){
        Host h(mixed);
        for(B::Op op:{B::Op::Snapshot,B::Op::Find,B::Op::At,B::Op::Present,B::Op::Gone}){
            auto q=query(op);auto input=B::encodeRequest(q,h.context.geometry);B::Request parsed;
            assert(!input.empty()&&B::decodeRequest(input,h.context.geometry,parsed));
            assert(parsed.nonce==q.nonce&&parsed.op==q.op&&B::encodeRequest(parsed,h.context.geometry)==input);
            auto reply=respond(h,q);assert(reply.code==Code::OK);
            assert(reply.rows.size()==(op==B::Op::Snapshot||op==B::Op::At||(op==B::Op::Find&&!mixed)?1U:0U));
            auto bytes=B::encodeReply(reply,q,h.context.geometry);B::Reply decoded;
            assert(!bytes.empty()&&B::decodeReply(bytes,q,h.context.geometry,decoded));
            assert(decoded.complete==!mixed&&decoded.state==(op==B::Op::Snapshot?B::State::Snapshot:B::State::Present));
            // These are public geometry and the discriminant only.
            const std::string result(bytes.begin(),bytes.end());
            assert(result.find("Public")==std::string::npos&&result.find("button")==std::string::npos&&result.find("CANARY")==std::string::npos);
            for(size_t n=0;n<input.size();++n){
                const std::vector<uint8_t> cut(input.begin(),input.begin()+ptrdiff_t(n));
                assert(!B::decodeRequest(cut,h.context.geometry,parsed));
            }
            for(size_t n=0;n<bytes.size();++n){
                const std::vector<uint8_t> cut(bytes.begin(),bytes.begin()+ptrdiff_t(n));
                assert(!B::decodeReply(cut,q,h.context.geometry,decoded));
            }
            input.push_back(0);bytes.push_back(0);
            assert(!B::decodeRequest(input,h.context.geometry,parsed)&&!B::decodeReply(bytes,q,h.context.geometry,decoded));
        }
        auto missing=query(B::Op::Gone);missing.selector.text="missing";
        const auto absent=respond(h,missing);
        assert(absent.code==Code::OK&&absent.complete==!mixed&&absent.state==(mixed?B::State::Unknown:B::State::Absent));
        auto forged=absent;forged.state=B::State::Absent;forged.complete=false;
        assert(B::encodeReply(forged,missing,h.context.geometry).empty());
        auto wrongContext=h.context;wrongContext.owner.run="foreign";auto session=h.app.open();
        assert(B::respond(*session,missing,wrongContext,{},{}).code==Code::OwnerMismatch);
        assert(h.app.privateReads==0);
    }
    Host h;auto q=query(B::Op::At);q.point.x=3000;assert(B::encodeRequest(q,h.context.geometry).empty());
    q=query(B::Op::Find);q.selector.index=128;assert(B::encodeRequest(q,h.context.geometry).empty());
    q=query(B::Op::Find);auto encoded=B::encodeRequest(q,h.context.geometry);encoded[12]=255;
    B::Request parsed;assert(!B::decodeRequest(encoded,h.context.geometry,parsed));
    encoded=B::encodeRequest(q,h.context.geometry);encoded[1]=99;assert(!B::decodeRequest(encoded,h.context.geometry,parsed));
    q=query(B::Op::Find);auto reply=respond(h,q);++reply.nonce;assert(B::encodeReply(reply,q,h.context.geometry).empty());
}
static void mutationOracle(){
    Host h;const auto q=query(B::Op::Find);
    const auto request=B::encodeRequest(q,h.context.geometry);
    const auto reply=B::encodeReply(respond(h,q),q,h.context.geometry);
    uint32_t random=0x12abcde9;
    const auto next=[&](){random=random*1664525U+1013904223U;return random;};
    for(size_t i=0;i<10000;++i){
        auto a=request,b=reply;const size_t ai=next()%a.size(),bi=next()%b.size();
        a[ai]^=uint8_t(1U<<(next()%8U));b[bi]^=uint8_t(1U<<(next()%8U));
        B::Request parsed;B::Reply read;
        if(B::decodeRequest(a,h.context.geometry,parsed))assert(B::encodeRequest(parsed,h.context.geometry)==a);
        if(B::decodeReply(b,q,h.context.geometry,read))assert(B::encodeReply(read,q,h.context.geometry)==b);
    }
}
static void leases(){
    for(unsigned fault=0;fault<11;++fault){
        Host h;auto lease=h.open();assert(lease&&lease->begin()==Code::OK);
        Code expected=Code::OwnerMismatch;
        switch(fault){
            case 0:++h.peer.pid;break;case 1:++h.peer.uid;break;case 2:++h.peer.audit[31];break;
            case 3:++h.channel;break;case 4:h.context.owner.run="other";break;
            case 5:++h.context.privacyEpoch;expected=Code::ContextChanged;break;
            case 6:++h.context.sceneGeneration;expected=Code::ContextChanged;break;
            case 7:h.context.authorized=U::Proof::Denied;expected=Code::PermissionDenied;break;
            case 8:h.tick=899;assert(lease->check()==Code::OK);h.tick=900;expected=Code::Timeout;break;
            case 9:h.tick=99;expected=Code::BackendUnavailable;break;
            case 10:h.stopped=true;expected=Code::Cancelled;break;
        }
        assert(lease->check()==expected&&lease->check()==expected);
        assert(lease->begin()==Code::Expired);
    }
    Host h;auto lease=h.open();assert(lease);const auto before=h.checks;
    std::thread wrong([&]{assert(lease->begin()==Code::OwnerMismatch);});wrong.join();assert(h.checks==before);
    assert(lease->begin()==Code::OK);lease->close();assert(lease->check()==Code::Cancelled);
    ++h.peer.pid;assert(!h.open());h.peer.audit={};assert(!h.open());assert(h.checks>before);
}
struct Transport {
    std::vector<uint8_t> in,out;size_t cursor=0,chunk=3,readCalls=0,writeCalls=0;
    Host *host=nullptr;std::function<void()> onReceive,onSend;
    static uint64_t now(void *p){return static_cast<Transport *>(p)->host->tick;}
    static int wait(void *,int,bool,int,int &){return 1;}
    static ptrdiff_t receive(void *p,int,uint8_t *out,size_t length,int &){
        auto &s=*static_cast<Transport *>(p);++s.readCalls;
        if(s.onReceive)s.onReceive();
        const auto n=std::min(length,std::min(s.chunk,s.in.size()-s.cursor));
        if(n){std::memcpy(out,s.in.data()+s.cursor,n);s.cursor+=n;}
        return ptrdiff_t(n);
    }
    static ptrdiff_t send(void *p,int,const uint8_t *input,size_t length,int &){
        auto &s=*static_cast<Transport *>(p);++s.writeCalls;
        if(s.onSend)s.onSend();
        const auto n=std::min(length,s.chunk);
        s.out.insert(s.out.end(),input,input+n);return ptrdiff_t(n);
    }
    IO::Ops ops(){return {this,now,wait,receive,send};}
};
static std::vector<uint8_t> framed(const std::vector<uint8_t> &body){
    const auto n=uint32_t(body.size());std::vector<uint8_t> out{uint8_t(n>>24),uint8_t(n>>16),uint8_t(n>>8),uint8_t(n)};
    out.insert(out.end(),body.begin(),body.end());return out;
}
static void transport(){
    Host h;auto q=query(B::Op::Find);auto expected=respond(h,q);
    Transport client;client.host=&h;client.in=framed(B::encodeReply(expected,q,h.context.geometry));
    auto lease=h.open();assert(lease);
    bool validated=false;auto actual=B::exchange(*lease,client.ops(),1,q,&validated);
    assert(validated&&actual.code==Code::OK&&actual.state==B::State::Present&&actual.rows.size()==1);
    assert(client.out==framed(B::encodeRequest(q,h.context.geometry))&&client.writeCalls>1&&client.readCalls>1);
    const auto written=client.out.size();assert(B::exchange(*lease,client.ops(),1,q,&validated).code!=Code::OK&&!validated&&client.out.size()==written);
    Transport server;server.host=&h;server.in=framed(B::encodeRequest(q,h.context.geometry));
    auto serverLease=h.open(B::Side::Server);unsigned calls=0;
    assert(B::serveOne(*serverLease,server.ops(),1,[&](const B::Request &request){
        ++calls;return respond(h,request);
    })==Code::OK&&calls==1&&server.out==client.in);
    for(unsigned fault=0;fault<5;++fault){
        Host owner;Transport io;io.host=&owner;auto allowed=owner.open(B::Side::Server);assert(allowed);
        io.in=framed(B::encodeRequest(q,owner.context.geometry));
        if(fault==0)io.in={0,0,0x80,0};
        if(fault==1)io.in.pop_back();
        if(fault==2)io.in[5]=99;
        if(fault==3)io.onReceive=[&]{++owner.context.privacyEpoch;};
        if(fault==4)owner.stopped=true;
        unsigned handled=0;
        auto result=B::serveOne(*allowed,io.ops(),1,[&](const B::Request &r){++handled;return respond(owner,r);});
        assert(result!=Code::OK&&handled==0&&io.out.empty());
        if(fault==3)assert(result==Code::ContextChanged);
        if(fault==4)assert(result==Code::Cancelled&&io.readCalls==0);
    }
    Host owner;Transport io;io.host=&owner;io.in=framed(B::encodeRequest(q,owner.context.geometry));
    auto allowed=owner.open(B::Side::Server);
    assert(B::serveOne(*allowed,io.ops(),1,[&](const B::Request &request){auto r=respond(owner,request);++owner.context.privacyEpoch;return r;})==Code::ContextChanged&&io.out.empty());
    Host other;Transport wrong;wrong.host=&other;B::Request alt=q;++alt.nonce;
    wrong.in=framed(B::encodeReply(respond(other,alt),alt,other.context.geometry));
    auto accepted=other.open();validated=true;assert(B::exchange(*accepted,wrong.ops(),1,q,&validated).code==Code::Unverified&&!validated);
    Transport denied;denied.host=&other;denied.in=framed(B::encodeReply(B::error(q,Code::PermissionDenied),q,other.context.geometry));
    auto deniedLease=other.open();assert(B::exchange(*deniedLease,denied.ops(),1,q,&validated).code==Code::PermissionDenied&&validated);
}
static void closeReceipts(){
    Host owner;const uint64_t nonce=UINT64_C(0x0123456789abcdef);const IO::Deadline limit(owner.tick,100);
    const auto bytes=B::closeReceipt(2,nonce);
    assert(bytes[0]==0xB7&&bytes[1]==B::Version&&bytes[2]==2&&bytes[3]==0&&bytes[4]==1&&bytes[11]==0xef);
    Transport writer;writer.host=&owner;assert(B::writeCloseReceipt(writer.ops(),1,2,nonce,limit).ok());
    assert(writer.out==std::vector<uint8_t>(bytes.begin(),bytes.end())&&writer.writeCalls>1);
    for(size_t n=0;n<bytes.size();++n){
        Transport truncated;truncated.host=&owner;truncated.in.assign(bytes.begin(),bytes.begin()+ptrdiff_t(n));
        assert(!B::readCloseReceipt(truncated.ops(),1,2,nonce,limit).ok());
    }
    for(size_t n=0;n<bytes.size();++n){
        Transport invalid;invalid.host=&owner;invalid.in=writer.out;invalid.in[n]^=1;
        assert(!B::readCloseReceipt(invalid.ops(),1,2,nonce,limit).ok());
    }
    Transport ok;ok.host=&owner;ok.in=writer.out;
    assert(B::readCloseReceipt(ok.ops(),1,2,nonce,limit).ok()&&B::readCloseEOF(ok.ops(),1,limit).ok());
    Transport extra;extra.host=&owner;extra.in=writer.out;extra.in.push_back(0);
    assert(B::readCloseReceipt(extra.ops(),1,2,nonce,limit).ok()&&!B::readCloseEOF(extra.ops(),1,limit).ok());
    Transport wrongPhase;wrongPhase.host=&owner;wrongPhase.in=writer.out;
    assert(!B::readCloseReceipt(wrongPhase.ops(),1,1,nonce,limit).ok());
    Transport cancelled;cancelled.host=&owner;cancelled.in=writer.out;bool stopped=false;
    cancelled.onReceive=[&]{stopped=true;};
    IO::CancellableOps guarded(cancelled.ops(),&stopped,[](void *p){return *static_cast<bool *>(p);});
    assert(!B::readCloseReceipt(guarded.ops(),1,2,nonce,limit).ok());
    owner.tick=200;assert(!B::readCloseEOF(ok.ops(),1,limit).ok());
}
static void handoffCases(){
    Host h;const auto request=query(B::Op::Find);const auto sample=respond(h,request);
    std::atomic<bool> cancelled{false},returned{false};std::atomic<unsigned> reads{0};
    const U::Clock clock=IO::nowMs;const U::Stop stop=[&]{return cancelled.load()?Code::Cancelled:Code::OK;};
    for(unsigned mode=0;mode<3;++mode){
        cancelled=false;returned=false;reads=0;
        std::mutex mutex;std::condition_variable wake;std::function<void()> queued;
        B::Reply result;
        B::Post post=[&](const std::function<void()> &work){
            {std::lock_guard<std::mutex> lock(mutex);queued=work;}wake.notify_one();return true;
        };
        std::thread worker([&]{
            result=B::handoff(request,clock()+3000,stop,clock,post,[&](const B::Request &r){
                ++reads;assert(r.nonce==request.nonce);
                if(mode==2){
                    cancelled=true;
                    while(!returned.load())std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return sample;
            });returned=true;
        });
        std::function<void()> work;
        {std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[&]{return bool(queued);});work=queued;}
        if(mode==1){cancelled=true;worker.join();work();assert(reads==0&&result.code==Code::Cancelled);}
        else{work();worker.join();assert(reads==1&&result.code==(mode==2?Code::Cancelled:Code::OK));}
        work();assert(reads==(mode==1?0U:1U));
    }
    cancelled=false;
    auto refused=B::handoff(request,clock()+100,stop,clock,[](const std::function<void()> &){return false;},
        [&](const B::Request &){assert(false);return sample;});
    assert(refused.code==Code::BackendUnavailable);
}
int main(){
    wireAndApp();mutationOracle();leases();transport();closeReceipts();handoffCases();
    std::puts("UI broker: bounded typed wire, real scoped app responder, exact peer/run/scene/privacy/deadline, one-shot transport and malformed/revoked refusal PASS; no production provider.");
}
