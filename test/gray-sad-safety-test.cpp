#include "../shared/TLinkGraySAD.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

struct Event {
    char owner,operation;size_t value;
    bool operator==(const Event &other)const{return owner==other.owner&&operation==other.operation&&value==other.value;}
};
struct Audit {
    std::vector<Event> events;unsigned reads=0,throwRead=0;
    void add(char owner,char operation,size_t value){events.push_back(Event{owner,operation,value});}
};
struct Probe {
    Audit &audit;char owner;unsigned stopCalls=0,consumeCalls=0,stopAt=0,throwStop=0,throwConsume=0,cancelAt=0;
    uint64_t remaining=1000000;bool cancelled=false,exhausted=false;
    Probe(Audit &a,char who):audit(a),owner(who){}
    bool stopped(){
        audit.add(owner,'S',++stopCalls);
        if(stopCalls==throwStop)throw std::runtime_error("stop");
        return cancelled||exhausted||(stopAt&&stopCalls>=stopAt);
    }
    bool consume(size_t bytes){
        audit.add(owner,'C',bytes);++consumeCalls;
        if(consumeCalls==throwConsume)throw std::runtime_error("consume");
        if(stopped())return false;
        if(bytes>remaining){exhausted=true;return false;}
        remaining-=bytes;if(consumeCalls==cancelAt)cancelled=true;
        return true;
    }
};
static std::shared_ptr<Probe> nativeProbe,requestProbe;
static std::shared_ptr<Probe> SADNative(){return nativeProbe;}
static std::shared_ptr<Probe> SADModern(){return requestProbe;}
static std::shared_ptr<Probe> SADTemplate(){return requestProbe;}
struct Mat {
    int cols,rows;size_t stride;std::vector<unsigned char> bytes;Audit *audit=nullptr;char owner='I';
    Mat(int width,int height,size_t padding=0):cols(width),rows(height),stride(size_t(width)+padding+1),bytes(stride*height,0xee){}
    template<class T>const T *ptr(int row)const{
        assert(row>=0&&row<rows);
        if(audit){audit->add(owner,'R',size_t(row));if(++audit->reads==audit->throwRead)throw std::runtime_error("row");}
        return reinterpret_cast<const T *>(bytes.data()+size_t(row)*stride);
    }
};
#include "GraySADAdaptersBefore.inc"
#include "GraySADAdaptersUnderTest.inc"
struct Scenario {
    int x0=0,y0=0,x1=INT_MAX,y1=INT_MAX,step=1;
    unsigned providers=3,pointers=0,nativeStop=0,requestStop=0,throwStop=0,throwConsume=0,throwRead=0,cancelAt=0;
    uint64_t work=1000000;
};
struct Outcome {
    long long score=-1;int x=71,y=72;bool threw=false;
    uint64_t remaining=0;bool exhausted=false,cancelled=false;
    std::vector<Event> events;
};
static Outcome invoke(bool before,bool templated,Mat image,Mat needle,const Scenario &s){
    Audit audit;audit.throwRead=s.throwRead;image.audit=needle.audit=&audit;needle.owner='T';
    if(s.providers&1){nativeProbe=std::make_shared<Probe>(audit,'N');nativeProbe->stopAt=s.nativeStop;nativeProbe->throwStop=s.throwStop;}
    if(s.providers&2){
        requestProbe=std::make_shared<Probe>(audit,'Q');requestProbe->stopAt=s.requestStop;requestProbe->throwConsume=s.throwConsume;
        requestProbe->remaining=s.work;requestProbe->cancelAt=s.cancelAt;
    }
    std::weak_ptr<Probe> nativeOwner=nativeProbe,requestOwner=requestProbe;
    Outcome out;int *x=s.pointers==2||s.pointers==3?nullptr:&out.x,*y=s.pointers==1||s.pointers==3?nullptr:&out.y;
    if(s.pointers==4)y=x;
    try{
        if(before)out.score=templated?PriorGraySAD::templateSad(image,needle,s.x0,s.y0,s.x1,s.y1,s.step,x,y):PriorGraySAD::imageSad(image,needle,s.x0,s.y0,s.x1,s.y1,s.step,x,y);
        else out.score=templated?CurrentGraySAD::templateSad(image,needle,s.x0,s.y0,s.x1,s.y1,s.step,x,y):CurrentGraySAD::imageSad(image,needle,s.x0,s.y0,s.x1,s.y1,s.step,x,y);
    }catch(const std::runtime_error &){out.threw=true;}
    if(requestProbe){out.remaining=requestProbe->remaining;out.exhausted=requestProbe->exhausted;out.cancelled=requestProbe->cancelled;}
    nativeProbe.reset();requestProbe.reset();assert(nativeOwner.expired()&&requestOwner.expired());
    out.events=std::move(audit.events);return out;
}
static size_t compared=0;
static void compare(const Mat &image,const Mat &needle,const Scenario &s){
    for(bool templated:{false,true}){
        const Outcome old=invoke(true,templated,image,needle,s),now=invoke(false,templated,image,needle,s);
        const bool matches=old.score==now.score&&old.x==now.x&&old.y==now.y&&old.threw==now.threw&&
            old.events==now.events&&old.remaining==now.remaining&&old.exhausted==now.exhausted&&old.cancelled==now.cancelled;
        if(!matches){
            size_t event=0;while(event<old.events.size()&&event<now.events.size()&&old.events[event]==now.events[event])++event;
            printf("SAD parity failure: case=%zu adapter=%s image=%dx%d template=%dx%d window=%d,%d..%d,%d step=%d providers=%u pointers=%u old=%lld/%d/%d new=%lld/%d/%d first trace difference=%zu (%zu/%zu events)\n",
                compared,templated?"template":"image",image.cols,image.rows,needle.cols,needle.rows,s.x0,s.y0,s.x1,s.y1,s.step,s.providers,s.pointers,
                old.score,old.x,old.y,now.score,now.x,now.y,event,old.events.size(),now.events.size());
            fflush(stdout);
        }
        assert(matches);
        ++compared;
    }
}
static void frozenCases(){
    uint32_t random=77693;const int steps[]={-7,0,1,2,4,16};
    for(unsigned trial=0;trial<12000;++trial){
        const int width=int(trial%23)+2,height=int(trial%17)+2;
        const int tw=trial%37==0?width+1:int(trial%7),th=int(trial%5);
        Mat image(width,height,trial%5),needle(tw,th,trial%3);
        for(auto &byte:image.bytes){random=random*1664525U+1013904223U;byte=uint8_t(random>>24);}
        for(auto &byte:needle.bytes){random=random*1664525U+1013904223U;byte=uint8_t(random>>24);}
        if(trial%5==0){std::fill(image.bytes.begin(),image.bytes.end(),uint8_t(0));std::fill(needle.bytes.begin(),needle.bytes.end(),uint8_t(0));}
        Scenario s;s.x0=int(trial%7)-2;s.y0=int(trial%5)-2;s.x1=width-int(trial%3);s.y1=height-int(trial%3);
        s.step=steps[trial%6];s.providers=trial%4;s.pointers=trial%5;s.work=trial%11?trial%127:1000000;
        if(trial%13==0)s.nativeStop=trial%6+1;
        if(trial%17==0)s.requestStop=trial%7+1;
        if(trial%19==0)s.throwStop=trial%4+1;
        if(trial%23==0)s.throwConsume=trial%5+1;
        if(trial%29==0)s.throwRead=trial%9+1;
        if(trial%31==0)s.cancelAt=trial%5+1;
        compare(image,needle,s);
    }
}
static void boundaryCases(){
    // Both 32-row stop cadence and 4096-byte request chunks remain visible.
    for(int width:{1,4095,4096,4097,8191,8192})for(int height:{1,33,65}){
        if(width>1&&height>1)continue;
        Mat image(width+1,height+1,13),needle(width,height,7);
        for(unsigned fault=0;fault<7;++fault){
            Scenario s;s.x1=s.y1=0;
            if(fault==1)s.nativeStop=3;
            if(fault==2)s.work=4096;
            if(fault==3)s.throwConsume=2;
            if(fault==4)s.cancelAt=1;
            if(fault==5)s.throwRead=3;
            if(fault==6)s.requestStop=3;
            compare(image,needle,s);
        }
    }
    Mat uniform(5,5,3),needle(2,2,9);Scenario tied;tied.x0=tied.y0=1;
    compare(uniform,needle,tied);
    for(bool templated:{false,true}){
        const Outcome first=invoke(false,templated,uniform,needle,tied);
        assert(first.score==0&&first.x==1&&first.y==1);
        Scenario invalid;invalid.x0=9;invalid.nativeStop=1;
        const Outcome empty=invoke(false,templated,uniform,needle,invalid);
        assert(empty.score==LLONG_MAX&&empty.x==0&&empty.y==0&&empty.events.empty());
        Scenario cancelled;cancelled.nativeStop=1;
        const Outcome stopped=invoke(false,templated,uniform,needle,cancelled);
        assert(stopped.score==LLONG_MAX&&stopped.x==71&&stopped.y==72&&stopped.events.size()==1);
        // The preceding int counters could overflow after this sole candidate.
        // Use an independent expected result for that previously undefined case.
        Scenario large;large.x0=large.y0=1;large.step=INT_MAX;
        const Outcome done=invoke(false,templated,uniform,needle,large);
        assert(!done.threw&&done.score==0&&done.x==1&&done.y==1);
    }
}
int main(){
    frozenCases();boundaryCases();
    printf("Grayscale SAD passed: %zu complete frozen adapter/result/row/stop/work/fault traces, padded rows, tie/prune/output/alias/null policy, 32-row/4096-byte boundaries, released callback owners and INT_MAX steps.\n",compared);
}
