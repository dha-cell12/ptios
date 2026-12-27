#include "../shared/TLinkRecordedReplay.h"
#include "../shared/TLinkRecorder.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string>

using namespace TLinkRecordedReplay;
static Code parseText(const std::string&bytes,size_t count,Plan&plan,int width=100,int height=200){
    return parse(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),width,height,count,plan);
}
static Plan planFor(const std::string&bytes,size_t count,int width=100,int height=200){
    Plan plan;assert(parseText(bytes,count,plan,width,height)==Code::OK);return plan;
}
static const Owner owner{1,2,3};
struct Attempt {TLinkTouchPoint point;bool cleanup;uint64_t now;};
struct Fake {
    Touch::InputBroker broker;
    std::vector<Attempt> calls;
    std::vector<uint64_t> waits;
    uint64_t now=1000000;
    size_t main=0,cleanup=0,rejectAt=0,uncertainAt=0,throwAt=0;
    size_t stopAfter=0;Code stopCode=Code::Cancelled;
    bool cleanupReject=false,waitEarly=false,clockBack=false,denyGate=false,probeContention=false;
    bool gateAfterMain=false;
    Callbacks callbacks(){
        Callbacks cb;
        cb.check=[this]{return stopAfter&&main>=stopAfter?stopCode:Code::OK;};
        cb.dispatchGate=[this]{return denyGate||(gateAfterMain&&main>1)?Code::LicenseRequired:Code::OK;};
        cb.nowNs=[this]{return clockBack&&main?uint64_t(0):now;};
        cb.waitUntil=[this](uint64_t deadline){waits.push_back(deadline);now=waitEarly?deadline-1:deadline;return Code::OK;};
        cb.emit=[this](const TLinkTouchPoint&p,bool isCleanup){
            assert(Touch::inputClaim().broker==&broker&&Touch::same(Touch::inputClaim().owner,owner)&&Touch::inputClaim().lease);
            if(probeContention){
                TLinkTouchPoint foreign{1,0,0,0};
                {Touch::InputClaimScope noClaim(broker,{9,9,9},0);Touch::InputBroker::Frame frame(broker,&foreign,1);assert(!frame);}
                uint64_t lease=0;assert(broker.acquire({9,9,9},1,lease)==Code::Busy&&!lease);
            }
            calls.push_back({p,isCleanup,now});
            if(isCleanup)++cleanup;else ++main;
            Touch::InputBroker::Frame frame(broker,&p,1);
            if(!frame)return false;
            frame.dispatching();
            if(!Touch::permitDispatch()||(isCleanup?cleanupReject:main==rejectAt)){
                frame.notDispatched();Touch::recordDispatch(Touch::Delivery::Rejected);return false;
            }
            if(!isCleanup&&main==throwAt)throw 1;
            if(!isCleanup&&main==uncertainAt){Touch::recordDispatch(Touch::Delivery::Uncertain);return false;}
            Touch::recordDispatch(Touch::Delivery::Accepted);frame.commit();now+=25000;return true;
        };
        return cb;
    }
    void available(){uint64_t lease=0;assert(broker.acquire({9,9,9},1,lease)==Code::OK&&lease);assert(broker.release({9,9,9},lease));}
};
int main(){
    const std::string multi="18100\n1011190100002000\n18101\n1011000001000020\n180\n1012190099901999\n1833\n1010190099901999\n180\n1010000001000020\n";
    const Plan plan=planFor(multi,5);
    assert(plan.fingers==((1u<<19)|1u)&&plan.durationUs==234&&plan.events[0].touch.x==100&&plan.events[0].touch.y==200);
    assert(plan.events[2].touch.x==99&&plan.events[2].touch.y==199);
    Plan parsed;
    assert(parseText("180\r\n1011000000000000\r\n",1,parsed)==Code::OK); // Final hold allowed.
    const std::string held="180\n1011190001000020\n180\n1011000003000040\n";
    const Plan holds=planFor(held,2);
    assert(parseText("182147483647\n181452516353\n1011000000000000\n",1,parsed)==Code::OK);
    assert(parsed.durationUs==MaxDurationUs&&parsed.events[0].splitDelays==1);
    assert(scaledDelayUs(parsed.events[0],7)==uint64_t(std::llround(double(INT_MAX)/7))+uint64_t(std::llround(1452516353.0/7)));
    assert(validateSpeed(parsed,1)==Code::OK&&validateSpeed(parsed,0.5)==Code::OutputLimit);
    const Plan cap=planFor("181800000000\n1011000000000000\n",1);
    assert(validateSpeed(cap,0.5)==Code::OK&&scaledDelayUs(cap.events[0],0.5)==MaxDurationUs);
    const Plan over=planFor("181800000001\n1011000000000000\n",1);
    assert(validateSpeed(over,0.5)==Code::OutputLimit);
    const double tiny=std::numeric_limits<double>::denorm_min();
    assert(validateSpeed(plan,tiny)==Code::OutputLimit&&scaledDelayUs(plan.events[0],tiny)==UINT64_MAX);
    assert(validateSpeed(holds,tiny)==Code::OK&&scaledDelayUs(holds.events[0],tiny)==0);
    {
        TLinkRecorderEncoder encoder;encoder.reset(0);std::string bytes;
        assert(encoder.encode({2147483648000ULL,1,19,1000,2000},[&](const char*p,size_t n){bytes.append(p,n);return true;}));
        assert(parseText(bytes,1,parsed)==Code::OK&&parsed.events[0].delayUs==2147483648ULL&&parsed.events[0].splitDelays==1);
    }
    for(const std::string bad:{
        "", "180\n", "1011000000000000\n", "180\n1011000000000000", "180\r1011000000000000\n",
        "180\n\n1011000000000000\n", "180\n1011000000000000\n\n", "18-1\n1011000000000000\n",
        "18+1\n1011000000000000\n", "1800\n1011000000000000\n", "182147483648\n1011000000000000\n",
        "181\n182\n1011000000000000\n", "180\n1111000000000000\n", "180\n1021000000000000\n",
        "180\n1011200000000000\n", "180\n1013000000000000\n", "180\n1011000100100000\n",
        "180\n1011000000002001\n", "180\n1012000000000000\n", "180\n1010000000000000\n",
        "180\n1011000000000000\n180\n1011000000000000\n", "180\n1011000000000000\n180\n"}) {
        assert(parseText(bad,1,parsed)!=Code::OK&&parsed.events.empty());
    }
    std::string nul=held;nul[2]='\0';assert(parseText(nul,2,parsed)==Code::InvalidArgument);
    assert(parseText(held,1,parsed)==Code::InvalidArgument&&parseText(held,3,parsed)==Code::InvalidArgument);
    assert(parseText("182147483647\n180\n1011000000000000\n",1,parsed)==Code::InvalidArgument);
    assert(parseText("180\n1011000000000000\n180\n1011000000000000\n",2,parsed)==Code::InvalidArgument);
    assert(parseText("180\n1011000000000000\n180\n1010000000000000\n180\n1012000000000000\n",3,parsed)==Code::InvalidArgument);
    assert(parseText(held,2,parsed,0,200)==Code::InvalidArgument);
    assert(parseText(std::string(MaxRawBytes+1,'0'),1,parsed)==Code::OutputLimit);
    assert(parseText(held,MaxEvents+1,parsed)==Code::OutputLimit);
    assert(parseText("182147483647\n181452516354\n1011000000000000\n",1,parsed)==Code::OutputLimit);
    {
        Touch::InputBroker broker;uint64_t lease=0;
        assert(broker.acquire(owner,1u<<19,lease)==Code::InvalidArgument&&!lease);
        assert(broker.acquireRecording(owner,1u<<20,lease)==Code::InvalidArgument&&!lease);
        assert(broker.acquireRecording(owner,1u<<19,lease)==Code::OK&&lease);
        uint64_t foreign=0;assert(broker.acquire({4,5,6},1,foreign)==Code::Busy&&!foreign);
        assert(broker.release(owner,lease));
    }
    {
        Fake f;f.probeContention=true;const auto result=execute(plan,3,owner,f.broker,f.callbacks());
        assert(result.code==Code::OK&&result.started&&result.completed==5&&result.frames==5&&result.cleanupComplete&&f.cleanup==0);
        assert(f.waits.size()==3&&f.waits[0]==1033000&&f.waits[1]==1092000&&f.waits[2]==1153000);
        assert(f.calls[0].point.index==19&&f.calls[1].point.index==0);f.available();
    }
    {
        Fake f;const auto result=execute(plan,0.5,owner,f.broker,f.callbacks());
        assert(result.code==Code::OK&&result.completed==5&&f.waits.size()==3);
        assert(f.waits[0]==1200000&&f.waits[1]==1427000&&f.waits[2]==1543000);f.available();
    }
    {
        Fake f;const auto result=execute(plan,tiny,owner,f.broker,f.callbacks());
        assert(result.code==Code::OutputLimit&&!result.started&&f.calls.empty()&&f.waits.empty());f.available();
    }
    {
        Fake f;const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::OK&&result.completed==2&&result.frames==4&&f.cleanup==2);
        assert(f.calls[2].cleanup&&f.calls[2].point.index==0&&f.calls[3].point.index==19);f.available();
    }
    {
        Fake f;Plan modified=plan;modified.fingers=1;
        assert(execute(modified,1,owner,f.broker,f.callbacks()).code==Code::InvalidArgument&&f.calls.empty());
        assert(execute(plan,0,owner,f.broker,f.callbacks()).code==Code::InvalidArgument&&f.calls.empty());
        assert(execute(plan,std::numeric_limits<double>::infinity(),owner,f.broker,f.callbacks()).code==Code::InvalidArgument&&f.calls.empty());
        assert(execute(plan,1,Owner{},f.broker,f.callbacks()).code==Code::OwnerMismatch&&f.calls.empty());
        f.available();
    }
    {
        Fake f;uint64_t lease=0;assert(f.broker.acquire({4,5,6},1,lease)==Code::OK);
        const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::Busy&&f.calls.empty());assert(f.broker.release({4,5,6},lease));
    }
    for(Code code:{Code::Cancelled,Code::LicenseRequired,Code::ContextChanged,Code::OwnerMismatch,Code::Timeout}){
        Fake f;f.stopAfter=1;f.stopCode=code;
        const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==code&&result.completed==1&&result.cleanupComplete&&f.cleanup==1&&f.calls.back().point.index==19);f.available();
    }
    {
        Fake f;f.denyGate=true;const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::LicenseRequired&&!result.started&&!result.completed&&!f.cleanup);f.available();
    }
    {
        Fake f;f.gateAfterMain=true;const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::LicenseRequired&&result.completed==1&&f.cleanup==1);f.available();
    }
    {
        Fake f;f.uncertainAt=1;const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::OutcomeUncertain&&result.started&&!result.completed&&result.cleanupComplete&&f.cleanup==1);f.available();
    }
    {
        Fake f;f.uncertainAt=4;const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::OutcomeUncertain&&result.completed==3&&f.cleanup==2&&result.cleanupComplete);f.available();
    }
    {
        Fake f;f.throwAt=2;const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::OutcomeUncertain&&result.completed==1&&f.cleanup==2&&result.cleanupComplete);f.available();
    }
    {
        Fake f;f.rejectAt=3;const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::BackendUnavailable&&result.completed==2&&f.cleanup==2&&result.cleanupComplete);
        assert(f.calls.back().point.index==19&&f.calls.back().point.x==100);f.available();
    }
    {
        Fake f;f.cleanupReject=true;const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::OutcomeUncertain&&!result.cleanupComplete&&f.cleanup==2);
        uint64_t lease=0;assert(f.broker.acquireRecording(owner,1,lease)==Code::Busy&&!lease);
    }
    {
        Fake f;f.waitEarly=true;const auto result=execute(plan,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::ContextChanged&&!result.started&&!result.completed&&f.calls.empty());f.available();
    }
    {
        Fake f;f.clockBack=true;const auto result=execute(holds,1,owner,f.broker,f.callbacks());
        assert(result.code==Code::ContextChanged&&result.completed==1&&f.cleanup==1);f.available();
    }
    std::cout<<"recorded replay core: canonical recorder grammar, exact limits/coordinates, all-input exclusive 20-finger ownership, scaled relative waits, strict cleanup and uncertainty PASS\n";
}
