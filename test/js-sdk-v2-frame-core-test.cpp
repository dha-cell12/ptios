#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include <cassert>
#include <map>
#include <cstdio>
using namespace TLinkJSSDK::Frame;
struct Fixture {
    uint64_t now=100;uint32_t next=10;size_t captures=0,releases=0;Code authority=Code::OK,stopped=Code::OK;
    bool failAfterPublish=false,throwAfterPublish=false,badMetadata=false,cancelAfterPublish=false,releaseFailure=false,expireDuringCapture=false;
    std::map<uint32_t,bool> live;
    DriverPtr driver(Platform platform){
        auto value=std::make_shared<Driver>();value->platform=platform;
        value->authorize=[&]{return authority;};
        value->capture=[&](uint32_t ttl,NativeValue &out,const Stop &check){
            assert(check()==Code::OK);++captures;out.id=++next;live[out.id]=true;
            out.width=badMetadata?0:1080;out.height=1920;out.format=Format::BGRA;
            if(expireDuringCapture)now+=ttl;
            if(cancelAfterPublish)stopped=Code::Cancelled;
            if(throwAfterPublish)throw 1;
            return failAfterPublish?Code::BackendUnavailable:Code::OK;
        };
        value->release=[&](uint32_t id)->int{++releases;return releaseFailure?-1:int(live.erase(id));};
        return value;
    }
    Stop stop(){return [&]{return stopped;};}
    Clock clock(){return [&]{return now;};}
};
int main(){
    Fixture f;auto driver=f.driver(Platform::Rootfull);
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;endpoint.authorize=[&]{return f.authority;};
    endpoint.makeRun=[&](const std::string &run){return run=="test"?driver:DriverPtr{};};installEndpoint(std::move(endpoint));
    assert(availability("rootfull","helper")==Code::Unsupported&&!nativeDriver("rootfull","helper","test"));
    assert(availability("trollstore","native")==Code::Unsupported);
    assert(availability("rootfull","native")==Code::OK&&nativeDriver("rootfull","native","test")==driver);
    Run run(driver);auto cap=[&](uint32_t ttl=DefaultTTL){return run.capture(ttl,f.stop(),f.clock());};
    assert(cap(0).code==Code::InvalidArgument&&cap(5001).code==Code::InvalidArgument&&f.captures==0);
    f.authority=Code::LicenseRequired;assert(cap().code==Code::LicenseRequired&&f.captures==0);
    f.authority=Code::OK;
    const auto a=cap(),b=cap(),c=cap();assert(a.code==Code::OK&&b.code==Code::OK&&c.code==Code::OK);
    assert(a.token!=b.token&&a.token!=a.value.id&&f.live.size()==3&&cap().code==Code::Busy);
    assert(run.admitPublication(a.token,f.stop(),f.clock())==Code::OK);
    f.authority=Code::LicenseRequired;assert(run.admitPublication(a.token,f.stop(),f.clock())==Code::LicenseRequired);f.authority=Code::OK;
    Run other(driver);const auto x=other.capture(DefaultTTL,f.stop(),f.clock());assert(x.code==Code::OK&&x.token!=a.token);
    assert(run.close(x.token).code==Code::OwnerMismatch&&other.close(a.token).code==Code::OwnerMismatch);
    CloseResult cross;std::thread thread([&]{cross=run.close(a.token);});thread.join();
    assert(cross.code==Code::OwnerMismatch&&f.live.size()==4);
    assert(run.close(a.token).code==Code::OK&&run.close(a.token).already&&f.live.size()==3);
    f.now+=DefaultTTL;const auto d=cap();assert(d.code==Code::OK&&f.live.size()==2&&!f.live.count(b.value.id));
    f.stopped=Code::Cancelled;assert(cap().code==Code::Cancelled);assert(run.close(d.token).code==Code::OK);
    other.closeAll();assert(f.live.empty());f.stopped=Code::OK;
    for(int mode=0;mode<5;++mode){
        f.failAfterPublish=mode==0;f.throwAfterPublish=mode==1;f.badMetadata=mode==2;f.cancelAfterPublish=mode==3;f.expireDuringCapture=mode==4;
        assert(cap().code!=Code::OK&&f.live.empty());f.stopped=Code::OK;
    }
    f.failAfterPublish=f.throwAfterPublish=f.badMetadata=f.cancelAfterPublish=f.expireDuringCapture=false;
    f.releaseFailure=true;const auto e=cap();assert(e.code==Code::OK&&run.close(e.token).code==Code::BackendUnavailable);
    f.releaseFailure=false;assert(run.close(e.token).code==Code::OK&&f.live.empty());
    const auto g=cap();assert(g.code==Code::OK);f.live.erase(g.value.id);assert(run.close(g.token).already); // external legacy eviction
    assert(cap().code==Code::OK);run.closeAll();assert(f.live.empty()&&cap().code==Code::Cancelled);
    {DriverScope scope(driver);assert(nativeDriver("rootfull","native","ignored")==driver);}
    assert(!nativeDriver("rootfull","native","ignored"));
    std::puts("SDK v2 owned frame core PASS: native identity, cap/TTL, unique tokens, lease cleanup and cancelled/failed publication.");
}
