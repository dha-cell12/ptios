#include "../shared/jsruntime/TLinkJSWaitImageProbe.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <stdexcept>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
int main(){
    const uint64_t nowNs=100250000;
    const auto zero=imageProbeDeadline(0,nowNs),one=imageProbeDeadline(101,nowNs),longWait=imageProbeDeadline(10000,nowNs);
    assert(zero.code==Code::OK&&zero.ceilingNs==nowNs+8000000000ULL);
    assert(one.code==Code::OK&&one.ceilingNs==101000000);
    assert(longWait.code==Code::OK&&longWait.ceilingNs==zero.ceilingNs);
    assert(imageProbeDeadline(100,nowNs).code==Code::Timeout);
    assert(imageProbeDeadline(300101,nowNs).code==Code::InvalidArgument);
    assert(imageProbeDeadline(UINT64_MAX,nowNs).code==Code::InvalidArgument);
    const auto saturated=imageProbeDeadline(0,uint64_t(INT64_MAX)-10);assert(saturated.code==Code::OK&&saturated.ceilingNs==uint64_t(INT64_MAX));
    Code stopped=Code::OK,imageAuth=Code::OK,matchAuth=Code::OK;
    const Stop stop=[&]{return stopped;};
    auto imageDriver=std::make_shared<Image::Driver>();imageDriver->authorize=[&]{return imageAuth;};
    unsigned decoded=0;imageDriver->decode=[&](const uint8_t *,size_t,Image::Encoding,Image::Payload &out,const Image::Stop &){
        ++decoded;auto p=std::make_shared<std::vector<uint8_t>>(4,uint8_t(255));
        out={1,1,Image::Format::RGBA,p,p->data(),4,4};return Code::OK;
    };
    auto images=std::make_shared<Image::Run>(imageDriver),foreignImages=std::make_shared<Image::Run>(imageDriver);
    const auto produce=[](const Image::Driver &driver,Image::Payload &out,const Image::Stop &check){
        uint8_t b=0;return driver.decode(&b,1,Image::Encoding::PNG,out,check);
    };
    const auto nativeImage=images->open(produce,stop),foreignImage=foreignImages->open(produce,stop);
    assert(nativeImage.code==Code::OK&&foreignImage.code==Code::OK);
    Image::Lease lease,foreign;assert(images->acquire(nativeImage.token,lease,stop)==Code::OK&&foreignImages->acquire(foreignImage.token,foreign,stop)==Code::OK);
    auto driver=std::make_shared<Driver>();driver->authorize=[]{return Code::OK;};driver->authorizeMatch=[&]{return matchAuth;};
    std::set<uint32_t> live;uint32_t next=0,failRelease=0;unsigned captures=0,matches=0,releases=0;uint64_t now=100;
    const Clock clock=[&]{return now;};
    Code captureFault=Code::OK,matchFault=Code::OK;bool visible=false,evictOnMatch=false;
    uint8_t screen[16]={0};
    driver->capture=[&](uint32_t ttl,NativeValue &out,const Stop &check){
        assert(ttl==MaxTTL);++captures;
        const auto code=check();if(code!=Code::OK)return code;
        if(captureFault!=Code::OK)return captureFault;
        const uint32_t id=++next;live.insert(id);out={id,2,2,Format::RGBA};return Code::OK;
    };
    driver->release=[&](uint32_t id){++releases;if(id==failRelease)return -1;return live.erase(id)?1:0;};
    driver->matchImage=[&](const NativeValue &frame,const Image::Payload &image,const ImagePlan &plan,ImageMatch &out,const Stop &check){
        ++matches;assert(live.count(frame.id));
        if(matchFault!=Code::OK)return matchFault;
        if(evictOnMatch)live.erase(frame.id);
        for(auto &b:screen)b=visible?255:0;
        return matchPixels(frame,screen,8,sizeof(screen),image,plan,out,check);
    };
    driver->validateMatch=[&](const NativeValue &frame,const Stop &check){
        Code code=check();return code!=Code::OK?code:live.count(frame.id)?Code::OK:Code::Expired;
    };
    Run frames(driver,images);const auto unrelated=frames.capture(5000,stop,clock);assert(unrelated.code==Code::OK&&live.size()==1);
    ImagePlan plan;plan.region={0,0,2,2};plan.minScorePermille=1000;
    uint64_t lastToken=0;bool stopAfterCapture=false,throwMatch=false,closeImageAfterCapture=false;
    const auto capture=[&](){
        auto frame=frames.capture(MaxTTL,stop,clock);lastToken=frame.token;
        if(stopAfterCapture)stopped=Code::Timeout;
        if(closeImageAfterCapture)assert(images->close(nativeImage.token).code==Code::OK);
        return frame;
    };
    const auto match=[&](uint64_t token){
        if(throwMatch)throw std::runtime_error("fixture");
        return frames.matchImage(token,lease,plan,stop,clock);
    };
    auto probe=[&]{return probeImage(frames,lease,plan,stop,capture,match);};
    const auto prior=captures;
    assert(probeImage(frames,foreign,plan,stop,capture,match).code==Code::OwnerMismatch&&captures==prior);
    matchAuth=Code::LicenseRequired;assert(probe().code==Code::LicenseRequired&&captures==prior);matchAuth=Code::OK;
    imageAuth=Code::LicenseRequired;assert(probe().code==Code::LicenseRequired&&captures==prior);imageAuth=Code::OK;
    plan.region={8191,8191,1,1};assert(probe().code==Code::InvalidArgument&&captures==prior);plan.region={0,0,2,2};
    plan.region={0,0,0,0};assert(probe().code==Code::InvalidArgument&&captures==prior);plan.region={0,0,2,2};
    assert(probe().code==Code::OK&&captures==prior+1&&matches==1&&releases==1&&live.size()==1);
    visible=true;auto hit=probe();assert(hit.code==Code::OK&&hit.matched&&live.size()==1&&releases==2&&decoded==2);
    captureFault=Code::Busy;const unsigned oldMatches=matches,oldReleases=releases;
    assert(probe().code==Code::Busy&&matches==oldMatches&&releases==oldReleases);captureFault=Code::OK;
    stopAfterCapture=true;assert(probe().code==Code::Timeout&&matches==oldMatches&&releases==oldReleases+1&&live.size()==1);
    stopped=Code::OK;stopAfterCapture=false;
    matchFault=Code::Cancelled;assert(probe().code==Code::Cancelled&&live.size()==1);matchFault=Code::OK;
    throwMatch=true;assert(probe().code==Code::BackendUnavailable&&live.size()==1);throwMatch=false;
    evictOnMatch=true;assert(probe().code==Code::Expired&&live.size()==1);evictOnMatch=false;
    failRelease=next+1;const auto failed=probe();assert(failed.code==Code::BackendUnavailable&&!failed.matched&&live.size()==2);
    failRelease=0;assert(frames.close(lastToken).code==Code::OK&&live.size()==1);
    failRelease=next+1;matchFault=Code::ContextChanged;
    assert(probe().code==Code::ContextChanged&&live.size()==2);failRelease=0;matchFault=Code::OK;
    assert(frames.close(lastToken).code==Code::OK&&live.size()==1);
    closeImageAfterCapture=true;assert(probe().code==Code::Expired&&live.size()==1);closeImageAfterCapture=false;
    const unsigned closedCaptures=captures;assert(probe().code==Code::Expired&&captures==closedCaptures);
    assert(frames.close(unrelated.token).code==Code::OK&&live.empty());
    lease=Image::Lease{};foreign=Image::Lease{};images->closeAll();foreignImages->closeAll();assert(Image::objectCount().load()==0);
    std::puts("SDK owned image wait probe: exact absolute deadline, pre-capture owner/ROI/license, one capture/match/cleanup, miss/error/exception, held image and unrelated frame PASS.");
}
