#include "../shared/jsruntime/TLinkJSScreenshotProbe.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <type_traits>
using namespace TLinkJSSDK::Frame;
static std::vector<uint8_t> mockPNG(int w,int h){
    // Minimal shape only for portable ownership tests. Actual ImageIO fixtures decode real files.
    std::vector<uint8_t> out(45,0);const uint8_t head[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    std::copy(head,head+sizeof(head),out.begin());
    for(unsigned i=0;i<4;++i){out[16+i]=uint8_t(uint32_t(w)>>(24-i*8));out[20+i]=uint8_t(uint32_t(h)>>(24-i*8));}
    const uint8_t tail[]={0,0,0,0,73,69,78,68,174,66,96,130};std::copy(tail,tail+sizeof(tail),out.end()-12);return out;
}
int main(){
    static_assert(!std::is_copy_constructible<ScreenshotValue>::value,"encoded payload is move-only");
    const NativeValue frame{1,1080,1920,Format::BGRA};ScreenshotPlan plan;Region r;
    assert(resolveScreenshotRegion(frame,plan,r)&&r.width==1080&&r.height==1920&&screenshotWorkBytes(frame,plan)>8*1024*1024);
    plan.hasRegion=true;plan.region={10,20,335,120};assert(resolveScreenshotRegion(frame,plan,r)&&r.x==10&&r.width==335);
    auto bad=plan;bad.region={1080,0,1,1};assert(!resolveScreenshotRegion(frame,bad,r));bad.region={8191,0,2,1};assert(!validScreenshotProbePlan(bad));
    bad.region={8190,8190,1,1};assert(!validScreenshotProbePlan(bad));bad.region={0,0,8192,8192};assert(!validScreenshotProbePlan(bad));
    bad=plan;bad.quality=70;assert(!validScreenshotProbePlan(bad));bad.format=ScreenshotFormat::JPEG;assert(validScreenshotProbePlan(bad));bad.quality=0;assert(!validScreenshotProbePlan(bad));
    bad={};bad.region.x=1;assert(!validScreenshotProbePlan(bad));const NativeValue oversized{2,2304,2304,Format::BGRA};bad={};assert(!resolveScreenshotRegion(oversized,bad,r));
    TLinkImageMemory memory(96*1024*1024,64*1024*1024,128*1024*1024);const auto work=screenshotWorkBytes(frame,plan);
    ScreenshotValue probe;probe.width=335;probe.height=120;probe.format=ScreenshotFormat::PNG;probe.bytes=mockPNG(335,120);probe.charge=memory.reserve(TLinkImageKind::Image,work);
    assert(validScreenshotValue(frame,plan,probe)&&memory.stats().images==work);
    probe.bytes[16]=1;assert(!validScreenshotValue(frame,plan,probe));probe.bytes=mockPNG(335,120);probe.width=334;assert(!validScreenshotValue(frame,plan,probe));
    probe=ScreenshotValue{};assert(memory.stats().images==0);
    assert(!screenshotSignature(nullptr,0,ScreenshotFormat::PNG,1,1));
    const uint8_t jpeg[]={0xff,0xd8,0x00,0xff,0xd9};assert(screenshotSignature(jpeg,sizeof(jpeg),ScreenshotFormat::JPEG,1,1));
    assert(!screenshotSignature(jpeg,sizeof(jpeg)-1,ScreenshotFormat::JPEG,1,1));
    uint64_t now=100;const Clock clock=[&]{return now;};Code gate=Code::OK,stopped=Code::OK,captureFault=Code::OK,encodeFault=Code::OK;
    unsigned captures=0,calls=0,releases=0,joins=0;bool evict=false,failRelease=false,revokeAfterClose=false,cancelCapture=false,throwEncoder=false;
    const Stop stop=[&]{return stopped;};std::map<uint32_t,NativeValue> live;auto driver=std::make_shared<Driver>();driver->authorize=[] {return Code::OK;};driver->authorizeScreenshot=[&]{return gate;};driver->platform=Platform::Rootfull;
    driver->capture=[&](uint32_t ttl,NativeValue &value,const Stop &check){
        Code observed=Code::BackendUnavailable;std::thread mainQueue([&]{observed=check();});mainQueue.join();if(observed!=Code::OK)return observed;
        assert(ttl==MaxTTL);value=frame;value.id=++captures;live.emplace(value.id,value);if(cancelCapture)stopped=Code::Cancelled;return captureFault;
    };
    driver->release=[&](uint32_t id){++releases;if(failRelease)return -1;const int present=live.erase(id)?1:0;if(revokeAfterClose)gate=Code::LicenseRequired;return present;};
    driver->encodeScreenshot=[&](const NativeValue &value,const ScreenshotPlan &input,ScreenshotValue &out,const Stop &local){
        ++calls;Region roi;assert(live.count(value.id)&&resolveScreenshotRegion(value,input,roi)&&local()==Code::OK);
        if(throwEncoder)throw 1;
        if(encodeFault!=Code::OK)return encodeFault;
        out.width=roi.width;out.height=roi.height;out.format=input.format;out.charge=memory.reserve(TLinkImageKind::Image,screenshotWorkBytes(value,input));
        assert(out.charge);out.bytes=input.format==ScreenshotFormat::PNG?mockPNG(roi.width,roi.height):std::vector<uint8_t>{0xff,0xd8,0xff,0xd9};if(evict)live.erase(value.id);return Code::OK;
    };
    driver->validateScreenshot=[&](const NativeValue &value,const Stop &local){++joins;const auto code=local();return code!=Code::OK?code:live.count(value.id)?Code::OK:Code::Expired;};
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;endpoint.authorize=driver->authorize;endpoint.authorizeScreenshot=driver->authorizeScreenshot;installEndpoint(endpoint);
    assert(availability("rootfull","native",TLinkJSSDK::Operation::ScreenScreenshot)==Code::OK&&availability("rootfull","helper",TLinkJSSDK::Operation::ScreenScreenshot)==Code::Unsupported);
    Run run(driver);const auto initial=run.capture(MaxTTL,stop,clock);assert(initial.code==Code::OK);
    auto capture=[&]{return run.capture(MaxTTL,stop,clock);};auto encode=[&](uint64_t token){return run.encodeScreenshot(token,plan,stop,clock);};
    auto screenshot=[&]{return captureScreenshot(run,plan,stop,capture,encode);};
    auto shot=screenshot();assert(shot.code==Code::OK&&shot.value.width==335&&shot.value.bytes.size()==45&&captures==2&&calls==1&&releases==1&&joins==1&&live.size()==1&&live.count(initial.value.id)&&memory.stats().images==work);
    shot=ScreenshotResult{};assert(memory.stats().images==0);
    auto invalid=plan;invalid.region={8191,0,2,1};assert(captureScreenshot(run,invalid,stop,capture,encode).code==Code::InvalidArgument&&captures==2);
    gate=Code::LicenseRequired;assert(screenshot().code==gate&&captures==2);gate=Code::OK;
    stopped=Code::Cancelled;assert(screenshot().code==stopped&&captures==2);stopped=Code::OK;
    const unsigned oldCalls=calls;cancelCapture=true;assert(screenshot().code==Code::Cancelled&&calls==oldCalls&&live.size()==1);stopped=Code::OK;cancelCapture=false;
    captureFault=Code::BackendUnavailable;assert(screenshot().code==captureFault&&calls==oldCalls&&live.size()==1);captureFault=Code::OK;
    for(Code c:{Code::Busy,Code::Timeout,Code::OutputLimit,Code::BackendUnavailable}){encodeFault=c;auto error=screenshot();assert(error.code==c&&error.value.bytes.empty()&&live.size()==1&&memory.stats().images==0);}encodeFault=Code::OK;
    evict=true;shot=screenshot();assert(shot.code==Code::Expired&&shot.value.bytes.empty()&&live.size()==1&&memory.stats().images==0);evict=false;
    throwEncoder=true;assert(screenshot().code==Code::BackendUnavailable&&live.size()==1);throwEncoder=false;
    revokeAfterClose=true;assert(screenshot().code==Code::LicenseRequired&&live.size()==1&&memory.stats().images==0);revokeAfterClose=false;gate=Code::OK;
    failRelease=true;encodeFault=Code::Timeout;assert(screenshot().code==Code::Timeout&&live.size()==2);encodeFault=Code::OK;
    assert(screenshot().code==Code::BackendUnavailable&&live.size()==3&&memory.stats().images==0);
    assert(screenshot().code==Code::Busy&&live.size()==3);failRelease=false;run.closeAll();assert(live.empty()&&memory.stats().images==0);
    std::puts("SDK v2 screenshot exact ROI/format/signature/move-only charge, native ownership/expiry/cleanup and no recapture PASS.");
}
