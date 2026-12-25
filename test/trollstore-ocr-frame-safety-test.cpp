#include "../shared/TLinkOCRFrameTransport.h"
#include "../shared/TLinkOCRThreshold.h"
#include "../shared/TLinkFrameLifecycle.h"
#include <cassert>
#include <cstdio>
#include <random>
using namespace TLinkOCRFrameTransport;
int main(){
    Header h;h.width=32;h.height=16;h.stride=32;h.pixels=512;h.metadata=80;h.ageMs=47;h.prepareNs=123456;
    uint8_t bytes[HeaderBytes];encode(h,bytes);Header decoded;
    const uint64_t total=HeaderBytes+h.metadata+h.pixels;
    assert(decode(bytes,sizeof(bytes),total,decoded)&&decoded.ageMs==47&&decoded.prepareNs==123456);
    assert(bytes[0]=='O'&&bytes[1]=='C'&&bytes[2]=='F'&&bytes[3]=='1');
    for(size_t i=0;i<sizeof(bytes);++i)assert(!decode(bytes,i,total,decoded));
    assert(!decode(bytes,sizeof(bytes),total-1,decoded));assert(!decode(bytes,sizeof(bytes),total+1,decoded));
    for(unsigned offset: {0U,4U,20U}){bytes[offset]^=0x80;assert(!decode(bytes,sizeof(bytes),total,decoded));bytes[offset]^=0x80;}
    for(unsigned offset: {8U,12U,16U,24U,28U}){uint8_t saved[HeaderBytes];std::memcpy(saved,bytes,sizeof(bytes));put(bytes+offset,UINT32_MAX,4);assert(!decode(bytes,sizeof(bytes),UINT64_MAX,decoded));std::memcpy(bytes,saved,sizeof(bytes));}
    int64_t value=0;
    assert(integer("2147483647",INT_MIN,INT_MAX,value)&&value==INT_MAX);
    assert(integer("-2147483648",INT_MIN,INT_MAX,value)&&value==INT_MIN);
    assert(integer("9223372036854775807",0,INT64_MAX,value)&&value==INT64_MAX);
    for(const char *s: {"2147483648","-2147483649","1x","1.0","nan","inf","","+1"," 1","1 ","99999999999999999999999"})assert(!integer(s,INT_MIN,INT_MAX,value));
    assert(!integer("-1",0,INT64_MAX,value));
    Region roi;assert(region(100,80,2,true,4,3,10,12,roi)&&roi.x==8&&roi.y==6&&roi.width==20&&roi.height==24);
    assert(region(100,80,2,false,-4,99,INT_MAX,-1,roi)&&roi.x==0&&roi.y==79&&roi.width==100&&roi.height==1);
    assert(!region(100,80,2,true,INT_MAX,0,1,1,roi));assert(!region(100,80,INFINITY,false,0,0,1,1,roi));
    std::mt19937 rng(91);
    for(unsigned i=0;i<100000;++i){
        const int fw=1+int(rng()%2000),fh=1+int(rng()%2000),scale=1+int(rng()%3);
        const int x=int(rng()%10000)-5000,y=int(rng()%10000)-5000,w=int(rng()%10000)-5000,hh=int(rng()%10000)-5000;
        assert(region(fw,fh,scale,true,x,y,w,hh,roi));
        const int xx=std::max(0,std::min(fw-1,x*scale)),yy=std::max(0,std::min(fh-1,y*scale));
        assert(roi.x==xx&&roi.y==yy);
        assert(roi.width==(w<=0||int64_t(xx)+w*scale>fw?fw-xx:w*scale));
        assert(roi.height==(hh<=0||int64_t(yy)+hh*scale>fh?fh-yy:hh*scale));
        h.width=uint32_t(roi.width);h.height=uint32_t(roi.height);h.stride=h.width;h.pixels=h.width*h.height;h.metadata=1+rng()%MaxMetadata;
        encode(h,bytes);assert(decode(bytes,sizeof(bytes),HeaderBytes+uint64_t(h.metadata)+h.pixels,decoded));
    }
    uint8_t split[]={10,10,20,20,200,200,240,240};assert(TLinkOCRThreshold(split,8,1,1));
    for(unsigned i=0;i<8;++i)assert(split[i]==(i<4?0:255));
    std::vector<uint8_t> constant(10000,65);assert(TLinkOCRThreshold(constant.data(),100,100,2));for(auto v:constant)assert(v==255);
    assert(!TLinkOCRThreshold(nullptr,1,1,0));assert(!TLinkOCRThreshold(split,8,1,3));
    // Snapshot and its ledger owner survive eviction/release until the reader
    // retires. These are the same store/charge types used by the daemon.
    TLinkImageMemory ledger(1024,1024,1024);
    using Payload=std::pair<std::shared_ptr<TLinkImageCharge>,std::vector<uint8_t>>;
    TLinkFrameLifecycle::Store<std::shared_ptr<Payload>> store(1);
    TLinkFrameLifecycle::Owner owner;owner.session="a";owner.run="1";owner.runtime="trollstore";
    auto payload=std::make_shared<Payload>(ledger.reserve(TLinkImageKind::Frame,32),std::vector<uint8_t>(16,65));
    auto identifier=store.publish(payload,owner,1,5000,1);payload.reset();auto held=store.snapshot(identifier,2);assert(held);
    store.release(identifier,false);assert(ledger.stats().total==32&&held->second[0]==65);held.reset();assert(!ledger.stats().total);
    puts("A1 portable passed: 100k checked stored-scale ROI/transport cases, strict integers, bounded versioned Gray8 header, malformed/truncated/overflow rejection, threshold options, held snapshot ledger.");
}
