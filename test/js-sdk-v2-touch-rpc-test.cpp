#include "../shared/jsruntime/TLinkJSTouchRPC.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <atomic>
using namespace TLinkJSSDK::Touch;
int main(){
    using RPC::Window;
    Window window{100,5100};
    assert(window.valid()&&window.live(100)&&!window.live(99)&&!window.live(5100));
    assert(window.executionEnd()==4850&&window.admits(100,4749)&&!window.admits(100,4750));
    assert(window.admits(4848,1)&&!window.admits(4849,1)&&!window.admits(4850,0));
    assert(!(Window{100,5101}.valid())&&!(Window{100,100}.valid())&&!(Window{RPC::MaxTime,RPC::MaxTime+1}.valid()));
    assert(!(Window{100,349}.admits(100,1)));
    auto uncertain=RPC::failure(Code::OutcomeUncertain,true);assert(uncertain.started&&!uncertain.cleanupComplete&&uncertain.completed==0&&uncertain.frames==0);
    auto denied=RPC::failure(Code::PermissionDenied);assert(!denied.started&&denied.cleanupComplete);
    Code parsed=Code::OK;assert(RPC::stableCode("outcome_uncertain",parsed)&&parsed==Code::OutcomeUncertain);
    assert(RPC::stableCode("geometry_transform_unsupported",parsed)&&parsed==Code::GeometryTransformUnsupported);
    assert(!RPC::stableCode("raw_task",parsed)&&!RPC::stableCode(nullptr,parsed));
    {std::atomic<unsigned> calls{0};RPC::PeerWatch peer([&]{return ++calls==1?Code::OK:Code::Cancelled;});
        assert(peer.status()==Code::OK);for(unsigned n=0;n<100&&peer.status()==Code::OK;++n)std::this_thread::sleep_for(std::chrono::milliseconds(10));
        assert(peer.status()==Code::Cancelled&&calls==2);}
    {RPC::PeerWatch peer([]()->Code{throw std::runtime_error("fixture");});assert(peer.status()==Code::BackendUnavailable);}
    puts("SDK v2 helper touch RPC window/uncertainty/peer-stop C++ fixtures PASS.");
}
