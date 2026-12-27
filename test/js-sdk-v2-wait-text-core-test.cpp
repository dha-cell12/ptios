#include "../shared/jsruntime/TLinkJSWaitTextProbe.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <random>
using namespace TLinkJSSDK::Frame;
static std::string fold(std::string value){for(auto &c:value)if(c>='A'&&c<='Z')c=char(c+'a'-'A');return value;}
static void literalCases(){
    const Stop okay=[] {return Code::OK;};TextPlan search;search.expected="abc";
    assert(matchOCRText({"xabcY",-1},search,okay).matched);
    assert(!matchOCRText({"xABCY",100},search,okay).matched);
    search.casing=TextCaseMode::ASCIIInsensitive;assert(matchOCRText({"xABCY",0},search,okay).matched);
    search.mode=TextMatchMode::Equals;assert(!matchOCRText({"xABCY",100},search,okay).matched&&matchOCRText({"AbC",-1},search,okay).matched);
    search.minConfidence=0;assert(!matchOCRText({"ABC",-1},search,okay).matched&&matchOCRText({"ABC",0},search,okay).matched);
    search.minConfidence=80;assert(!matchOCRText({"ABC",79.99},search,okay).matched&&matchOCRText({"ABC",80},search,okay).matched);search.minConfidence=-1;
    search.expected="\xc4\x91";assert(!matchOCRText({"\xc4\x90",100},search,okay).matched); // Vietnamese case is not ASCII.
    search.expected="\xc3\xa9";assert(!matchOCRText({"e\xcc\x81",100},search,okay).matched); // No normalization.
    search.expected="\xf0\x9f\x99\x82";search.mode=TextMatchMode::Contains;
    assert(matchOCRText({"a\xf0\x9f\x99\x82z",100},search,okay).matched);
    assert(!matchOCRText({"",-1},search,okay).matched);
    for(const auto &bad:std::vector<std::string>{"",std::string("a\0b",3),"\xc0\x80","\xed\xa0\x80",std::string(513,'a')}){
        search.expected=bad;assert(matchOCRText({"abc",100},search,okay).code==Code::InvalidArgument);
    }
    search.expected="abc";assert(matchOCRText({"\xff",0},search,okay).code==Code::BackendUnavailable);
    assert(matchOCRText({std::string(MaxOCRTextBytes+1,'a'),0},search,okay).code==Code::OutputLimit);
    search.expected=std::string(511,'a')+'b';const OCRValue adversarial{std::string(MaxOCRTextBytes,'a'),100};
    unsigned polls=0;auto cancelled=matchOCRText(adversarial,search,[&]{return ++polls>8?Code::Cancelled:Code::OK;});assert(cancelled.code==Code::Cancelled&&!cancelled.matched);
    assert(!matchOCRText(adversarial,search,okay).matched);
    std::mt19937 rng(7123);const std::string alphabet="abAB.x!";
    for(unsigned n=0;n<3000;++n){
        std::string hay,needle;const size_t hn=rng()%200,nn=rng()%32+1;
        for(size_t i=0;i<hn;++i)hay.push_back(alphabet[rng()%alphabet.size()]);
        for(size_t i=0;i<nn;++i)needle.push_back(alphabet[rng()%alphabet.size()]);
        if(n%3==0&&hay.size()>=needle.size())hay.replace((hay.size()-needle.size())/2,needle.size(),needle);
        search.expected=needle;search.mode=n%2?TextMatchMode::Contains:TextMatchMode::Equals;search.casing=n%4?TextCaseMode::ASCIIInsensitive:TextCaseMode::Exact;
        const auto oracleHay=search.casing==TextCaseMode::ASCIIInsensitive?fold(hay):hay;
        const auto oracleNeedle=search.casing==TextCaseMode::ASCIIInsensitive?fold(needle):needle;
        const bool expected=search.mode==TextMatchMode::Contains?oracleHay.find(oracleNeedle)!=std::string::npos:oracleHay==oracleNeedle;
        const auto got=matchOCRText({hay,100},search,okay);assert(got.code==Code::OK&&got.matched==expected);
    }
}
static void lifecycleCases(){
    uint64_t now=100;const Clock clock=[&]{return now;};Code gate=Code::OK,stopped=Code::OK,captureFault=Code::OK,ocrFault=Code::OK;
    const Stop stop=[&]{return stopped;};unsigned captures=0,calls=0,joins=0,releases=0;
    bool failRelease=false,throwOCR=false,evict=false,cancelAfterCapture=false,revokeAfterClose=false;
    std::map<uint32_t,NativeValue> live;auto d=std::make_shared<Driver>();d->platform=Platform::TrollStore;d->authorize=[] {return Code::OK;};d->authorizeOCR=[&]{return gate;};
    d->capture=[&](uint32_t ttl,NativeValue &out,const Stop &admission){
        Code cross=Code::BackendUnavailable;std::thread mainQueue([&]{cross=admission();});mainQueue.join();if(cross!=Code::OK)return cross;
        assert(ttl<=MaxTTL);out={++captures,1000,1000,Format::RGBA};live.emplace(out.id,out);
        if(cancelAfterCapture)stopped=Code::Cancelled;
        return captureFault;
    };
    d->release=[&](uint32_t id){++releases;if(failRelease)return -1;const bool present=live.erase(id)>0;if(revokeAfterClose)gate=Code::LicenseRequired;return present?1:0;};
    d->ocr=[&](const NativeValue &frame,const OCRPlan &plan,OCRValue &out,const Stop &check){
        ++calls;assert(live.count(frame.id)&&validOCRPlan(frame,plan)&&check()==Code::OK);
        if(throwOCR)throw 1;
        out={"foo bar",83};if(evict)live.erase(frame.id);return ocrFault;
    };
    d->validateOCR=[&](const NativeValue &frame,const Stop &check){++joins;const auto code=check();return code!=Code::OK?code:live.count(frame.id)?Code::OK:Code::Expired;};
    OCRPlan plan;plan.region={0,0,50,20};TextPlan search;search.expected="bar";
    assert(validOCRProbePlan(plan));auto huge=plan;huge.region={8191,0,2,1};assert(!validOCRProbePlan(huge));
    huge.region={8190,8190,1,1};assert(!validOCRProbePlan(huge));huge.region={0,0,1001,1000};assert(!validOCRProbePlan(huge));
    Run run(d);const auto retained=run.capture(MaxTTL,stop,clock);assert(retained.code==Code::OK&&live.size()==1);
    auto capture=[&]{return run.capture(MaxTTL,stop,clock);};
    auto observe=[&](uint64_t token){uint64_t expiry=0;assert(run.ocrDeadline(token,expiry,clock)==Code::OK&&expiry==(now+MaxTTL)*1000000);return observeOCRText(run,token,plan,search,stop,clock);};
    auto probe=[&]{return probeText(run,plan,search,stop,capture,observe);};
    auto result=probe();assert(result.code==Code::OK&&result.matched&&live.size()==1&&live.count(retained.value.id)&&captures==2&&calls==1&&releases==1&&joins==2);
    search.expected="missing";result=probe();assert(result.code==Code::OK&&!result.matched&&captures==3&&calls==2&&releases==2&&live.size()==1);
    const auto before=captures;search.expected="";assert(probe().code==Code::InvalidArgument&&captures==before);search.expected="bar";
    auto invalid=plan;invalid.region={8191,0,2,1};assert(probeText(run,invalid,search,stop,capture,observe).code==Code::InvalidArgument&&captures==before);
    gate=Code::LicenseRequired;assert(probe().code==gate&&captures==before);gate=Code::OK;
    stopped=Code::Cancelled;assert(probe().code==stopped&&captures==before);stopped=Code::OK;
    const auto oldCalls=calls;captureFault=Code::BackendUnavailable;assert(probe().code==captureFault&&calls==oldCalls&&live.size()==1);captureFault=Code::OK;
    cancelAfterCapture=true;assert(probe().code==Code::Cancelled&&calls==oldCalls&&live.size()==1);cancelAfterCapture=false;stopped=Code::OK;
    for(Code c:{Code::Busy,Code::Timeout,Code::OutputLimit,Code::LicenseRequired,Code::ContextChanged}){ocrFault=c;result=probe();assert(result.code==c&&!result.matched&&live.size()==1);}ocrFault=Code::OK;
    evict=true;assert(probe().code==Code::Expired&&live.size()==1);evict=false;
    throwOCR=true;assert(probe().code==Code::BackendUnavailable&&live.size()==1);throwOCR=false;
    result=probeText(run,plan,search,stop,capture,[](uint64_t)->TextProbeResult{throw 1;});assert(result.code==Code::BackendUnavailable&&live.size()==1);
    revokeAfterClose=true;assert(probe().code==Code::LicenseRequired&&live.size()==1);revokeAfterClose=false;gate=Code::OK;
    {auto budget=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),3);TLinkNativeBudgetScope scope(budget);
        assert(probe().code==Code::OutputLimit&&live.size()==1);}
    failRelease=true;ocrFault=Code::Timeout;result=probe();assert(result.code==Code::Timeout&&live.size()==2);ocrFault=Code::OK;
    result=probe();assert(result.code==Code::BackendUnavailable&&!result.matched&&live.size()==3);
    assert(probe().code==Code::Busy&&live.size()==3);failRelease=false;run.closeAll();assert(live.empty());
    const auto cap=imageProbeDeadline(0,123000000ULL);assert(cap.code==Code::OK&&cap.ceilingNs==8123000000ULL);
    assert(imageProbeDeadline(124,123000000ULL).ceilingNs==124000000ULL&&imageProbeDeadline(123,123000000ULL).code==Code::Timeout);
}
int main(){literalCases();lifecycleCases();std::puts("SDK v2 wait.text literal/ASCII/UTF-8/confidence 3000-case oracle, native bounded frame/OCR lifecycle, stop/error/cleanup and deadline PASS.");}
