#import <Foundation/Foundation.h>
#include "js-sdk-v2-own-app-read-fixture.h"
#include "../shared/jsruntime/TLinkJSUIBrokerDarwin.h"
#include "../shared/jsruntime/TLinkJSUIBrokerIO.h"
#include "../shared/jsruntime/TLinkJSUIBrokerApp.h"
#include "../shared/jsruntime/TLinkJSUISelectorCompatBindings.h"
#include <cassert>
#include <cstdio>
namespace B=TLinkJSSDK::UIBroker;
namespace U=TLinkJSSDK::UIReady;
namespace R=TLinkJSSDK::OwnAppRead;
namespace S=TLinkJSSDK::UISelectorCompat;
namespace IO=TLinkHelperIO;
int main(){@autoreleasepool{
    B::Peer invalid;assert(B::peerFromSocket(-1,invalid)!=U::Code::OK&&!B::validPeer(invalid));
    const auto local=B::probeLocalPeerToken();
    int sockets[2]={-1,-1};assert(::socketpair(AF_UNIX,SOCK_STREAM,0,sockets)==0);
    IO::Socket left(sockets[0]),right(sockets[1]);assert(left.prepare().ok()&&right.prepare().ok());
    B::Peer lp,rp;const auto lc=B::peerFromSocket(left.fd(),lp),rc=B::peerFromSocket(right.fd(),rp);
    if(lc!=U::Code::OK||rc!=U::Code::OK){
        // SDK/kernel may not expose peer audit tokens for these descriptors.
        // Never substitute UID or a payload assertion to obtain a pass.
        assert((lc==U::Code::Unsupported||lc==U::Code::Unverified||lc==U::Code::OK)&&
            (rc==U::Code::Unsupported||rc==U::Code::Unverified||rc==U::Code::OK));
        std::puts("UI broker actual Unix peer exchange NOT RUN: kernel peer-token observation unavailable; fixture-only portable evidence.");
        return 0;
    }
    assert(local==B::LocalPeerProbe::Verified&&lp.pid==getpid()&&rp.pid==getpid()&&B::samePeer(lp,rp));
    auto leftChannel=B::OwnedChannel::adopt(left.release()),rightChannel=B::OwnedChannel::adopt(right.release());
    assert(leftChannel&&rightChannel&&leftChannel->identity()!=rightChannel->identity());
    const uint64_t deadline=IO::nowMs()+4000;
    FixtureOwnApp::Fixture consumer;auto consumerContext=consumer.registry->context();
    consumerContext.pid=lp.pid; // synthetic owner with real socket identity; not app permission
    const U::Stop stop=[]{return U::Code::OK;};const U::Clock clock=IO::nowMs;
    const B::Approval approval{consumerContext,leftChannel->peer(),leftChannel->identity(),deadline,B::Side::Client};
    const B::CurrentContext current=[&](U::Context &c){c=consumerContext;return U::Code::OK;};
    auto wrong=approval;++wrong.peer.pid;
    assert(!B::openChannelLease(leftChannel,wrong,current,stop,clock));
    auto clientLease=B::openChannelLease(leftChannel,approval,current,stop,clock);
    assert(clientLease&&!B::openChannelLease(leftChannel,approval,current,stop,clock));
    U::Code served=U::Code::BackendUnavailable;
    std::thread worker([&]{@autoreleasepool{
        FixtureOwnApp::Fixture host;auto context=host.registry->context();
        auto lease=B::openChannelLease(rightChannel,{context,rightChannel->peer(),rightChannel->identity(),deadline,B::Side::Server},
            [&](U::Context &c){c=context;return U::Code::OK;},stop,clock);
        assert(lease);
        auto session=host.open();assert(session);
        R::DeclaredFields field;field.token=host.buttonToken;field.visible=U::Proof::Verified;
        field.label={true,"Tiếng Việt"};field.value={true,""};
        served=B::serveOne(*lease,IO::posixOps(),rightChannel->fd(),[&](const B::Request &request){
            return B::respond(*session,request,context,{field},S::nativeMatcher(request.selector));
        });
        assert(host.publicReads==1&&host.privateReads==0);
    }});
    B::Request request;request.nonce=456;request.op=B::Op::Find;request.selector.text="TIẾNG VIỆT";request.selector.mode=S::Mode::Exact;
    const auto result=B::exchange(*clientLease,IO::posixOps(),leftChannel->fd(),request);
    worker.join();
    assert(served==U::Code::OK&&result.code==U::Code::OK&&result.state==B::State::Present&&result.rows.size()==1);
    assert(result.rows[0].role==U::Role::Button&&result.complete);
    std::puts("UI broker actual Unix socket + kernel peer + scoped fixture Unicode query PASS (same process, simulated app consent; no device authorization).");
}return 0;}
