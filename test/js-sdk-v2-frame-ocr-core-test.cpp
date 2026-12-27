#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK::Frame;
int main(){
    const NativeValue v{1,2000,2000,Format::BGRA};
    OCRPlan plan;plan.region={0,0,1000,1000};assert(validOCRPlan(v,plan));
    for(const char *lang:{"eng","vie+eng","chi_sim+jpn+kor","aa","abcdefghijklmnop"}){plan.language=lang;assert(validOCRPlan(v,plan));}
    for(const char *lang:{"a","eng+","+eng","eng++vie","eng+eng","eng+vie+jpn+kor","../eng","eng/lang","Eng","eng\n","eng-foo","abcdefghijklmnopq","_eng"}){plan.language=lang;assert(!validOCRPlan(v,plan));}
    plan.language="eng";plan.region.width=1001;assert(!validOCRPlan(v,plan));plan.region.width=1000;
    for(int psm:{6,7,8}){plan.psm=psm;assert(validOCRPlan(v,plan));}plan.psm=3;assert(!validOCRPlan(v,plan));plan.psm=7;
    plan.scaleUp=0;assert(!validOCRPlan(v,plan));plan.scaleUp=2;plan.thresholdMode=3;assert(!validOCRPlan(v,plan));plan.thresholdMode=2;
    plan.whitelist=std::string(256,'x');assert(validOCRPlan(v,plan));plan.whitelist.push_back('x');assert(!validOCRPlan(v,plan));
    plan.whitelist=std::string("a\0b",3);assert(!validOCRPlan(v,plan));plan.whitelist="\xed\xa0\x80";assert(!validOCRPlan(v,plan));plan.whitelist="0123\xc3\xa9";
    assert(validOCRPlan(v,plan));plan.region={1001,0,1000,1000};assert(!validOCRPlan(v,plan));plan.region={0,0,100,20};
    assert(validOCRValue({"",-1})&&validOCRValue({"hello\n\xef\xbb\xbf\xef\xbf\xbd",100})&&validOCRValue({"x",0}));
    for(double confidence:{-2.0,-0.5,100.01,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})assert(!validOCRValue({"x",confidence}));
    assert(!validOCRValue({std::string("a\0b",3),3})&&!validOCRValue({"\xc0\x80",3})&&!validOCRValue({std::string(MaxOCRTextBytes+1,'a'),3}));
    uint64_t now=100;const Clock clock=[&]{return now;};Code gate=Code::OK,stopCode=Code::OK,recognition=Code::OK,join=Code::OK;
    const Stop stop=[&]{return stopCode;};unsigned captures=0,calls=0,joins=0,releases=0;bool live=false,late=false,throwing=false;
    OCRValue engine{"hello",88.5};auto d=std::make_shared<Driver>();d->platform=Platform::Rootfull;
    d->authorize=[] {return Code::OK;};d->authorizeOCR=[&]{return gate;};
    d->capture=[&](uint32_t,NativeValue &out,const Stop &){++captures;live=true;out=v;return Code::OK;};
    d->release=[&](uint32_t id){assert(id==v.id);++releases;bool prior=live;live=false;return prior?1:0;};
    d->ocr=[&](const NativeValue &expected,const OCRPlan &input,OCRValue &out,const Stop &local){
        ++calls;assert(live&&expected.id==v.id&&validOCRPlan(expected,input)&&local()==Code::OK);
        if(throwing)throw 1;
        out=engine;if(late)now+=5000;return recognition;
    };
    d->validateOCR=[&](const NativeValue &expected,const Stop &local){++joins;assert(expected.id==v.id);
        const auto check=local();return check!=Code::OK?check:!live?Code::Expired:join;};
    Endpoint ep;ep.platform=Platform::Rootfull;ep.authorize=d->authorize;ep.authorizeOCR=d->authorizeOCR;
    installEndpoint(ep);assert(availability("rootfull","native",TLinkJSSDK::Operation::FrameOCR)==Code::OK);
    assert(availability("rootfull","helper",TLinkJSSDK::Operation::FrameOCR)==Code::Unsupported);
    Run run(d);const auto f=run.capture(5000,stop,clock);assert(f.code==Code::OK&&captures==1);
    uint64_t deadline=0;assert(run.ocrDeadline(f.token,deadline,clock)==Code::OK&&deadline==5100000000ULL);
    deadline=123;assert(run.ocrDeadline(f.token+(1ULL<<29),deadline,clock)==Code::OwnerMismatch&&deadline==123);
    Code cross=Code::OK;std::thread worker([&]{cross=run.ocr(f.token,plan,stop,clock).code;});worker.join();assert(cross==Code::OwnerMismatch&&calls==0);
    auto got=run.ocr(f.token,plan,stop,clock);assert(got.code==Code::OK&&got.value.text=="hello"&&got.value.confidence==88.5&&calls==1&&joins==1&&captures==1);
    assert(run.admitOCRPublication(f.token,stop,clock)==Code::OK&&joins==2);
    auto bad=plan;bad.region.x=INT_MAX;assert(run.ocr(f.token,bad,stop,clock).code==Code::InvalidArgument&&calls==1);
    gate=Code::LicenseRequired;assert(run.ocr(f.token,plan,stop,clock).code==gate&&calls==1);gate=Code::OK;
    stopCode=Code::Cancelled;assert(run.ocr(f.token,plan,stop,clock).code==stopCode&&calls==1);stopCode=Code::OK;
    for(Code c:{Code::Busy,Code::Timeout,Code::BackendUnavailable,Code::ContextChanged,Code::OutputLimit}){recognition=c;got=run.ocr(f.token,plan,stop,clock);assert(got.code==c&&got.value.text.empty());}recognition=Code::OK;
    join=Code::ContextChanged;got=run.ocr(f.token,plan,stop,clock);assert(got.code==join&&got.value.text.empty());join=Code::OK;
    engine={std::string(MaxOCRTextBytes+1,'x'),100};assert(run.ocr(f.token,plan,stop,clock).code==Code::OutputLimit);
    engine={"x",101};assert(run.ocr(f.token,plan,stop,clock).code==Code::BackendUnavailable);engine={"x",-1};
    throwing=true;assert(run.ocr(f.token,plan,stop,clock).code==Code::BackendUnavailable);throwing=false;
    late=true;got=run.ocr(f.token,plan,stop,clock);assert(got.code==Code::Expired&&got.value.text.empty());
    deadline=456;assert(run.ocrDeadline(f.token,deadline,clock)==Code::Expired&&deadline==456);assert(run.close(f.token).code==Code::OK&&!live&&releases==1&&captures==1);
    auto missing=std::make_shared<Driver>(*d);missing->ocr={};Run unsupported(missing);auto g=unsupported.capture(5000,stop,clock);assert(g.code==Code::OK);
    assert(unsupported.ocr(g.token,plan,stop,clock).code==Code::Unsupported);unsupported.closeAll();
    assert(!live&&captures==2&&releases==2);
    std::puts("SDK v2 OCR exact ROI/languages/UTF-8, owner/TTL, admission/output and final live-store join PASS.");
}
