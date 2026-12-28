#include "../shared/jsruntime/TLinkJSDescribeProbe.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <limits>
using namespace TLinkJSSDK::Frame;
using namespace TLinkScreenGeometry;
static Snapshot geometry(int width,int height){
    Snapshot g;g.captured=true;g.pixels={double(width),double(height)};g.generation=12;g.observedMs=100;g.contextStable=true;
    g.sample.ui={10,20};g.sample.fixed={20,10};g.sample.nativePixels={200,300};g.sample.scale=2;g.sample.nativeScale=3;g.sample.valid=true;return g;
}
static void metadataCases(){
    NativeValue frame{1,100,80,Format::RGBA};auto g=geometry(100,80);
    assert(validStoredGeometry(frame,g)&&sameStoredGeometry(g,g));
    auto bad=g;bad.pixels.width=99;assert(!validStoredGeometry(frame,bad));
    bad=g;bad.uiMappingVerified=true;assert(!validStoredGeometry(frame,bad));
    bad=g;bad.captureOrientation=Orientation::Portrait;assert(!validStoredGeometry(frame,bad));
    bad=g;bad.sample.scale=std::numeric_limits<double>::quiet_NaN();assert(!validStoredGeometry(frame,bad));
    bad=g;bad.sample.nativePixels.width=100.5;assert(!validStoredGeometry(frame,bad));
    bad=g;bad.generation++;assert(!sameStoredGeometry(g,bad));
    bad=g;bad.sample.valid=false;assert(!validStoredGeometry(frame,bad));bad.contextStable=false;
    assert(validStoredGeometry(frame,bad)&&!sameStoredGeometry(g,bad));
    bad.sample.ui.width=std::numeric_limits<double>::quiet_NaN();assert(validStoredGeometry(frame,bad)&&sameStoredGeometry(bad,bad));
}
static void lifecycle(){
    uint64_t now=100;const Clock clock=[&]{return now;};Code gate=Code::OK,ocrGate=Code::OK,stopped=Code::OK,ocrFault=Code::OK,captureFault=Code::OK;
    const Stop stop=[&]{return stopped;};unsigned captures=0,observes=0,ocrCalls=0,joins=0,releases=0;
    bool failRelease=false,releaseOnce=false,evict=false,change=false,invalid=false,unstable=false,cancelCapture=false,revokeClose=false,advance=false;
    std::map<uint32_t,NativeValue> live;auto d=std::make_shared<Driver>();d->platform=Platform::Rootfull;
    d->authorize=[] {return Code::OK;};d->authorizeDescribe=[&]{return gate;};d->authorizeOCR=[&]{return ocrGate;};
    d->capture=[&](uint32_t ttl,NativeValue &out,const Stop &admission){
        assert(ttl==MaxTTL);Code checked=Code::BackendUnavailable;
        std::thread mainQueue([&]{checked=admission();});mainQueue.join();if(checked!=Code::OK)return checked;
        out={++captures,100,80,Format::BGRA};live.emplace(out.id,out);
        if(cancelCapture)stopped=Code::Cancelled;
        return captureFault;
    };
    d->release=[&](uint32_t id){++releases;if(failRelease)return -1;if(releaseOnce){releaseOnce=false;return -1;}
        const bool present=live.erase(id)>0;if(revokeClose)gate=Code::LicenseRequired;return present?1:0;};
    d->describeGeometry=[&](const NativeValue &frame,Snapshot &out,const Stop &check){
        ++observes;const auto code=check();if(code!=Code::OK)return code;
        if(!live.count(frame.id))return Code::Expired;
        out=geometry(frame.width,frame.height);
        if(invalid)out.pixels.width++;
        if(unstable){out.sample.valid=false;out.contextStable=false;}
        if(change&&observes%2==0)out.observedMs++;
        return Code::OK;
    };
    d->ocr=[&](const NativeValue &frame,const OCRPlan &plan,OCRValue &out,const Stop &check){
        ++ocrCalls;assert(live.count(frame.id)&&validOCRPlan(frame,plan)&&check()==Code::OK);
        out={"test text",92.5};if(evict)live.erase(frame.id);if(advance)now+=3000;
        return ocrFault;
    };
    d->validateOCR=[&](const NativeValue &frame,const Stop &check){++joins;const auto code=check();return code!=Code::OK?code:live.count(frame.id)?Code::OK:Code::Expired;};
    Run run(d);auto kept=run.capture(MaxTTL,stop,clock);assert(kept.code==Code::OK);DescribePlan plan;
    auto capture=[&]{return run.capture(MaxTTL,stop,clock);};auto ocr=[&](uint64_t token){return run.ocr(token,plan.text,stop,clock);};
    auto probe=[&]{TLinkScreenDescribe::Admission admission;return describeObservation(run,plan,stop,capture,ocr,admission,clock);};
    auto r=probe();assert(r.code==Code::OK&&r.geometry.contextStable&&r.frame.width==100&&observes==2&&captures==2&&ocrCalls==0&&releases==1&&live.size()==1&&live.count(kept.value.id));
    unstable=true;r=probe();assert(r.code==Code::OK&&!r.geometry.sample.valid&&!r.geometry.contextStable);unstable=false;
    plan.ocr=true;plan.text.region={0,0,40,20};r=probe();assert(r.code==Code::OK&&r.ocrCode==Code::OK&&r.ocr.text=="test text"&&joins==2&&ocrCalls==1&&live.size()==1);
    for(auto c:{Code::Busy,Code::Timeout,Code::BackendUnavailable,Code::OutputLimit,Code::OCRModelMissing,Code::OCRModelCorrupt,
        Code::OCRLanguageUnsupported,Code::OCREngineInitFailed}){
        ocrFault=c;r=probe();assert(r.code==Code::OK&&r.ocrCode==c&&r.ocr.text.empty()&&live.size()==1);
    }
    for(auto c:{Code::LicenseRequired,Code::PermissionDenied,Code::Cancelled,Code::Expired,Code::OwnerMismatch,Code::ContextChanged}){
        ocrFault=c;r=probe();assert(r.code==c&&r.frame.id==0&&live.size()==1);
    }ocrFault=Code::OK;
    const auto count=captures;gate=Code::LicenseRequired;assert(probe().code==gate&&captures==count);gate=Code::OK;
    ocrGate=Code::PermissionDenied;assert(probe().code==ocrGate&&captures==count);ocrGate=Code::OK;
    stopped=Code::Cancelled;assert(probe().code==stopped&&captures==count);stopped=Code::OK;
    plan.timeoutMs=49;assert(probe().code==Code::InvalidArgument&&captures==count);plan.timeoutMs=3000;
    plan.text.region={8191,0,2,1};assert(probe().code==Code::InvalidArgument&&captures==count);
    plan.text.region={99,0,2,1};assert(probe().code==Code::InvalidArgument&&captures==count+1&&live.size()==1);plan.text.region={0,0,40,20};
    {TLinkScreenDescribe::Admission one,two;assert(one&&two);assert(probe().code==Code::Busy&&captures==count+1);}
    captureFault=Code::BackendUnavailable;assert(probe().code==captureFault&&live.size()==1);captureFault=Code::OK;
    cancelCapture=true;assert(probe().code==Code::Cancelled&&live.size()==1);cancelCapture=false;stopped=Code::OK;
    invalid=true;assert(probe().code==Code::BackendUnavailable&&live.size()==1);invalid=false;
    if(observes%2)observes++;change=true;assert(probe().code==Code::ContextChanged&&live.size()==1);change=false;
    evict=true;assert(probe().code==Code::Expired&&live.size()==1);evict=false;
    revokeClose=true;assert(probe().code==Code::LicenseRequired&&live.size()==1);revokeClose=false;gate=Code::OK;
    releaseOnce=true;assert(probe().code==Code::BackendUnavailable&&live.size()==1);
    advance=true;assert(probe().code==Code::Timeout&&live.size()==1);advance=false;
    failRelease=true;assert(probe().code==Code::BackendUnavailable&&live.size()==2);failRelease=false;
    run.closeAll();assert(live.empty());
}
int main(){metadataCases();lifecycle();std::puts("SDK v2 screen.describe exact stored geometry, one owned capture, optional OCR failures, admission/deadline/cancellation and cleanup PASS.");}
