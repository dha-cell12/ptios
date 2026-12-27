#include "../shared/jsruntime/TLinkJSDescribeProbe.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>
using namespace TLinkJSSDK::Frame;
namespace A=TLinkJSSDK::App;
namespace G=TLinkScreenGeometry;
static G::Snapshot geometry(){
    G::Snapshot out;out.captured=true;out.pixels={100,80};out.generation=7;out.observedMs=100;
    out.contextStable=true;out.sample.valid=true;out.sample.ui={50,40};out.sample.fixed={40,50};
    out.sample.nativePixels={100,80};out.sample.scale=2;out.sample.nativeScale=2;return out;
}
static DescribeForegroundEndpoint success(uint64_t now,const char *bundle="com.example.a"){
    DescribeForegroundEndpoint value;value.code=Code::OK;
    value.sample={A::FrontmostSource::RootSpringBoard,true,bundle};
    value.startedMs=now;value.firstObservedMs=now+1;value.observedMs=now+2;value.completedMs=now+3;return value;
}
static void failedEndpoint(const DescribeForegroundEndpoint &v,Code code){
    assert(v.code==code&&!v.sample.observed&&v.sample.bundleId.empty()&&v.sample.source==A::FrontmostSource::Unknown&&
        !v.startedMs&&!v.firstObservedMs&&!v.observedMs&&!v.completedMs);
}
static void failure(const DescribeResult &r,Code code){
    assert(r.code==code&&!r.frame.id&&!r.geometry.captured&&r.ocr.text.empty()&&!r.startedMs&&!r.completedMs);
    failedEndpoint(r.context.before,Code::Unsupported);failedEndpoint(r.context.after,Code::Unsupported);
    assert(!r.context.captureStartedMs&&!r.context.captureCompletedMs&&r.context.consistency==DescribeContextConsistency::Unknown);
}
struct Fixture {
    uint64_t now=100;unsigned issued=0,captures=0,reads=0,ocrCalls=0,releases=0,appAdmissions=0;
    Code runGate=Code::OK,appGate=Code::OK,ocrGate=Code::OK,stopCode=Code::OK,ocrFault=Code::OK;
    bool failClose=false,evictAfter=false,revokeClose=false,regressClose=false,throwClockAfterCapture=false,throwClock=false;
    DescribePlan plan;
    std::map<uint32_t,NativeValue> live;
    std::vector<std::string> events;
    std::function<DescribeForegroundEndpoint(uint64_t,DescribeForegroundEndpoint)> alter;
    std::shared_ptr<Driver> driver=std::make_shared<Driver>();
    Run run{driver};
    Fixture(){
        driver->platform=Platform::Rootfull;driver->authorize=[] {return Code::OK;};
        driver->authorizeDescribe=[this]{return runGate;};driver->authorizeOCR=[this]{return ocrGate;};
        driver->capture=[this](uint32_t ttl,NativeValue &out,const Stop &check){
            assert(ttl==MaxTTL);const auto code=check();if(code!=Code::OK)return code;
            ++captures;events.push_back("capture");now+=5;out={++issued,100,80,Format::BGRA};live.emplace(out.id,out);return Code::OK;
        };
        driver->release=[this](uint32_t id){
            ++releases;events.push_back("close");if(failClose)return -1;
            const bool found=live.erase(id)>0;if(revokeClose)appGate=Code::LicenseRequired;if(regressClose)now-=3;return found?1:0;
        };
        driver->describeGeometry=[this](const NativeValue &frame,G::Snapshot &out,const Stop &check){
            events.push_back("geometry");const auto code=check();if(code!=Code::OK)return code;
            if(!live.count(frame.id))return Code::Expired;
            out=geometry();++now;return Code::OK;
        };
        driver->ocr=[this](const NativeValue &frame,const OCRPlan &,OCRValue &out,const Stop &check){
            events.push_back("ocr");++ocrCalls;
            const Code code=check();if(code!=Code::OK)return code;
            if(!live.count(frame.id))return Code::Expired;
            ++now;out={"ocr text",75};return ocrFault;
        };
        driver->validateOCR=[this](const NativeValue &frame,const Stop &check){
            const Code code=check();if(code!=Code::OK)return code;return live.count(frame.id)?Code::OK:Code::Expired;
        };
    }
    DescribeResult probe(bool provide=true){
        now=100;events.clear();const Stop stop=[this]{return stopCode;};
        const Clock clock=[this]{if(throwClock){throwClock=false;throw std::runtime_error("clock");}return now;};
        const auto capture=[&]{
            auto captured=run.capture(MaxTTL,stop,clock);if(throwClockAfterCapture&&captured.code==Code::OK)throwClock=true;
            return captured;
        };
        const auto ocr=[&](uint64_t token){return run.ocr(token,plan.text,stop,clock);};
        DescribeForegroundRead foreground;Stop admit;
        if(provide){
            foreground=[&](uint64_t token){
                ++reads;events.push_back(token?"after":"before");
                assert(token?!live.empty():live.empty());
                auto value=success(now);now+=4;
                if(token&&evictAfter)live.clear();
                return alter?alter(token,std::move(value)):value;
            };
            admit=[&]{++appAdmissions;return appGate;};
        }
        TLinkScreenDescribe::Admission admission;
        return describeObservation(run,plan,stop,capture,ocr,admission,clock,foreground,admit);
    }
};
static void conversion(){
    A::Result result;result.code=Code::OK;result.foreground.sample={A::FrontmostSource::RootSpringBoard,true,"com.example.a"};
    result.startedMs=10;result.foreground.firstMs=11;result.foreground.lastMs=12;result.completedMs=13;
    auto endpoint=describeForegroundFromResult(result);assert(validDescribeForegroundEndpoint(endpoint)&&endpoint.sample.bundleId=="com.example.a"&&endpoint.firstObservedMs==11);
    result.foreground.sample.bundleId="bad..bundle";failedEndpoint(describeForegroundFromResult(result),Code::BackendUnavailable);
    result.foreground.sample.bundleId="com.example.a";result.foreground.lastMs=9;failedEndpoint(describeForegroundFromResult(result),Code::BackendUnavailable);
    result.foreground.lastMs=12;result.completedMs=MaxToken+1;failedEndpoint(describeForegroundFromResult(result),Code::BackendUnavailable);
    result.code=Code::PermissionDenied;failedEndpoint(describeForegroundFromResult(result),result.code);
    result.code=Code::OK;result.completedMs=13;result.foreground.sample.observed=false;result.foreground.sample.bundleId.clear();
    endpoint=describeForegroundFromResult(result);assert(validDescribeForegroundEndpoint(endpoint)&&!endpoint.sample.observed);
}
int main(){
    conversion();Fixture f;
    auto value=f.probe();assert(value.code==Code::OK&&f.reads==0&&f.appAdmissions==0&&f.captures==1&&f.live.empty());
    assert((f.events==std::vector<std::string>{"capture","geometry","geometry","close"}));
    failedEndpoint(value.context.before,Code::Unsupported);failedEndpoint(value.context.after,Code::Unsupported);
    f.plan.foreground=true;f.plan.ocr=true;f.plan.text.region={0,0,10,10};
    value=f.probe();assert(value.code==Code::OK&&value.context.consistency==DescribeContextConsistency::EndpointsEqual&&f.captures==2&&f.live.empty());
    assert((f.events==std::vector<std::string>{"before","capture","geometry","after","ocr","geometry","close"}));
    assert(value.startedMs==100&&value.context.before.startedMs==100&&value.context.before.completedMs==103&&
        value.context.captureStartedMs==104&&value.context.captureCompletedMs==109&&value.context.after.startedMs==110&&
        value.context.after.completedMs==113&&value.completedMs==116);
    assert(value.ocrCode==Code::OK&&value.ocr.text=="ocr text");
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.sample.bundleId="com.example.b";return v;};
    value=f.probe();assert(value.code==Code::OK&&value.context.consistency==DescribeContextConsistency::Changed&&f.live.empty());
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.sample.source=A::FrontmostSource::TrollSBSCopy;return v;};
    value=f.probe();assert(value.code==Code::OK&&value.context.consistency==DescribeContextConsistency::Unknown);
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token){v.sample.observed=false;v.sample.bundleId.clear();}return v;};
    value=f.probe();assert(value.code==Code::OK&&value.context.consistency==DescribeContextConsistency::Unknown&&!value.context.after.sample.observed);
    for(const Code code:{Code::Busy,Code::Timeout,Code::BackendUnavailable,Code::OutputLimit,Code::Unsupported}){
        f.alter=[code](uint64_t,DescribeForegroundEndpoint v){v.code=code;return v;};
        value=f.probe();assert(value.code==Code::OK&&value.context.consistency==DescribeContextConsistency::Unknown&&f.live.empty());
        failedEndpoint(value.context.before,code);failedEndpoint(value.context.after,code);
    }
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.code=Code::Busy;return v;};
    value=f.probe();assert(value.code==Code::OK&&value.context.before.sample.observed&&value.context.consistency==DescribeContextConsistency::Unknown);failedEndpoint(value.context.after,Code::Busy);
    for(const auto code:{Code::ContextChanged,Code::Cancelled,Code::LicenseRequired,Code::PermissionDenied,Code::Expired,Code::OwnerMismatch,Code::InvalidArgument}){
        const auto prior=f.captures;
        f.alter=[code](uint64_t token,DescribeForegroundEndpoint v){if(!token)v.code=code;return v;};
        failure(f.probe(),code);assert(f.captures==prior&&f.live.empty());
        f.alter=[code](uint64_t token,DescribeForegroundEndpoint v){if(token)v.code=code;return v;};
        failure(f.probe(),code);assert(f.captures==prior+1&&f.live.empty());
    }
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(!token)v.sample.bundleId="bad..id";return v;};failure(f.probe(),Code::BackendUnavailable);
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(!token)v.completedMs+=500;return v;};failure(f.probe(),Code::BackendUnavailable);
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.startedMs=0;return v;};failure(f.probe(),Code::BackendUnavailable);assert(f.live.empty());
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.completedMs=MaxToken+1;return v;};failure(f.probe(),Code::BackendUnavailable);assert(f.live.empty());
    f.alter=[](uint64_t token,DescribeForegroundEndpoint v){if(token)v.sample.source=A::FrontmostSource::Unknown;return v;};failure(f.probe(),Code::BackendUnavailable);
    f.alter={};const auto before=f.captures;
    f.appGate=Code::PermissionDenied;failure(f.probe(),Code::PermissionDenied);assert(f.captures==before);f.appGate=Code::OK;
    f.runGate=Code::LicenseRequired;failure(f.probe(),Code::LicenseRequired);assert(f.captures==before);f.runGate=Code::OK;
    f.ocrGate=Code::PermissionDenied;failure(f.probe(),Code::PermissionDenied);assert(f.captures==before);f.ocrGate=Code::OK;
    failure(f.probe(false),Code::Unsupported);assert(f.captures==before);
    f.alter=[&](uint64_t token,DescribeForegroundEndpoint v){if(token){f.appGate=Code::PermissionDenied;v.code=Code::Busy;}return v;};
    failure(f.probe(),Code::PermissionDenied);assert(f.live.empty());f.appGate=Code::OK;
    f.alter=[&](uint64_t token,DescribeForegroundEndpoint v){if(token)f.stopCode=Code::Cancelled;return v;};
    failure(f.probe(),Code::Cancelled);assert(f.live.empty());f.stopCode=Code::OK;f.alter={};
    f.evictAfter=true;failure(f.probe(),Code::Expired);assert(f.live.empty());f.evictAfter=false;
    f.revokeClose=true;failure(f.probe(),Code::LicenseRequired);assert(f.live.empty());f.revokeClose=false;f.appGate=Code::OK;
    f.regressClose=true;failure(f.probe(),Code::BackendUnavailable);assert(f.live.empty());f.regressClose=false;
    f.throwClockAfterCapture=true;failure(f.probe(),Code::BackendUnavailable);assert(f.live.empty());f.throwClockAfterCapture=false;
    f.failClose=true;failure(f.probe(),Code::BackendUnavailable);assert(f.live.size()==1);f.failClose=false;f.run.closeAll();assert(f.live.empty());
    std::puts("SDK v2 describe foreground core PASS: one capture bracket, typed before/after ordering, exact timestamps, partial/terminal semantics, no leakage, authority/eviction/cleanup.");
}
