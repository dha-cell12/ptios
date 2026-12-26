#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace TLinkJSSDK::Frame;
static MultiPlan plan(){MultiPlan p;p.region={2,2,3,3};p.points={{0,0,4,2,2},{-1,0,3,2,1},{1,1,6,3,3}};return p;}
static std::vector<uint8_t> pixels(Format format){
    std::vector<uint8_t> bytes(36*8,0xee);
    for(int y=0;y<8;++y)for(int x=0;x<8;++x){const size_t n=size_t(y)*36+size_t(x)*4;
        bytes[n]=uint8_t(format==Format::BGRA?x:x+y);bytes[n+1]=uint8_t(y);bytes[n+2]=uint8_t(format==Format::BGRA?x+y:x);bytes[n+3]=255;}
    return bytes;
}
static void pure(Format format){
    const NativeValue frame{1,8,8,format};const auto bytes=pixels(format);const Stop stop=[]{return Code::OK;};
    MultiMatch out;auto p=plan();assert(validMultiPlan(frame,p)&&multiSamples(p)==27);
    assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop)==Code::OK&&out.matched&&out.point.x==2&&out.point.y==2);
    p.points[1].red=255;assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop)==Code::OK&&!out.matched);
    p.tolerance=255;assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop)==Code::OK&&out.matched);
    p=plan();p.region={1,1,4,4};p.step=2;p.points={{0,0,6,3,3},{4,4,14,7,7}};
    assert(validMultiPlan(frame,p));assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop)==Code::OK&&out.matched&&out.point.x==3&&out.point.y==3);
    auto bad=p;bad.points.back().dx=5;assert(!validMultiPlan(frame,bad));bad=p;bad.points.back().dx=-2;assert(!validMultiPlan(frame,bad));
    bad=p;bad.points[0].dx=1;assert(!validMultiPlan(frame,bad));bad=p;bad.points.back().blue=256;assert(!validMultiPlan(frame,bad));
    bad=p;bad.points.back().dy=INT_MAX;assert(!validMultiPlan(frame,bad));bad=p;bad.points.back().dx=-INT_MAX;assert(!validMultiPlan(frame,bad));
    bad=p;bad.points.clear();assert(!validMultiPlan(frame,bad));bad=p;bad.points.assign(513,{});assert(!validMultiPlan(frame,bad));
    const NativeValue large{2,256,256,format};bad=plan();bad.region={0,0,128,128};bad.points.assign(512,{});
    assert(validMultiPlan(large,bad)&&multiSamples(bad)==MaxFindSamples);bad.region.width=129;assert(!validMultiPlan(large,bad));
    out.matched=true;out.point={7,7};bad=plan();bad.points.back().dy=8;
    assert(multiPixels(frame,bytes.data(),36,bytes.size(),bad,out,stop)==Code::InvalidArgument&&out.point.x==7);
    p=plan();assert(multiPixels(frame,bytes.data(),36,bytes.size()-1,p,out,stop)==Code::BackendUnavailable&&out.point.x==7);
    unsigned polls=0;const Stop cancel=[&]{return ++polls>=2?Code::Cancelled:Code::OK;};
    assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,cancel)==Code::Cancelled&&out.point.x==7);
    {TLinkColorRequest work(nullptr,TLinkNativeNowNs(),1);assert(work.admitted());
        assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop,&work)==Code::Timeout&&out.point.x==7);}
    // Scalar oracle covers both channels, signed offsets, tolerance and step on
    // the same padded storage; no implementation scan kernel in the oracle.
    for(int seed=0;seed<1000;++seed){
        p=plan();p.region={1,1,4,4};p.step=1+seed%3;p.tolerance=seed%4;
        p.points={{0,0,seed%12,(seed/3)%7,(seed/5)%7},{-1,1,(seed+3)%12,(seed/7)%7,(seed/11)%7}};
        bool matched=false;Point expected;
        for(int y=1;y<5&&!matched;y+=p.step)for(int x=1;x<5;x+=p.step){bool all=true;
            for(const auto &q:p.points){const int a=x+q.dx,b=y+q.dy;
                if(std::abs(a+b-q.red)>p.tolerance||std::abs(b-q.green)>p.tolerance||std::abs(a-q.blue)>p.tolerance){all=false;break;}}
            if(all){matched=true;expected={x,y};break;}}
        assert(multiPixels(frame,bytes.data(),36,bytes.size(),p,out,stop)==Code::OK&&out.matched==matched);
        if(matched)assert(out.point.x==expected.x&&out.point.y==expected.y);
    }
}
static void lifecycle(Platform platform){
    uint64_t now=100;unsigned captures=0,queries=0;bool evict=false,badResult=false;Code stopped=Code::OK,licensed=Code::OK;
    std::map<uint32_t,NativeValue> live;const auto bytes=pixels(platform==Platform::Rootfull?Format::BGRA:Format::RGBA);
    auto d=std::make_shared<Driver>();d->platform=platform;d->authorize=[]{return Code::OK;};d->authorizePick=d->authorize;d->authorizeScan=[&]{return licensed;};
    d->capture=[&](uint32_t,NativeValue &v,const Stop &){v={++captures,8,8,platform==Platform::Rootfull?Format::BGRA:Format::RGBA};live[v.id]=v;return Code::OK;};
    d->release=[&](uint32_t id){return int(live.erase(id));};
    d->pick=[](const NativeValue &,const std::vector<Point> &,std::vector<Color> &,const Stop &){return Code::Unsupported;};
    d->validatePick=[&](const NativeValue &v,const Stop &check){const auto c=check();return c!=Code::OK?c:live.count(v.id)?Code::OK:Code::Expired;};
    d->findMulti=[&](const NativeValue &v,const MultiPlan &p,MultiMatch &out,const Stop &check){++queries;
        const auto c=multiPixels(v,bytes.data(),36,bytes.size(),p,out,check);if(evict)live.erase(v.id);if(badResult){out.matched=true;out.point={0,0};}return c;};
    Run run(d);const Stop stop=[&]{return stopped;};const Clock clock=[&]{return now;};const auto shot=run.capture(1000,stop,clock);assert(shot.code==Code::OK);
    auto p=plan();auto result=run.findMultiColor(shot.token,p,stop,clock);assert(result.code==Code::OK&&result.value.matched&&captures==1&&queries==1);
    p.points.back().dy=100;assert(run.findMultiColor(shot.token,p,stop,clock).code==Code::InvalidArgument&&queries==1);p=plan();
    licensed=Code::LicenseRequired;assert(run.findMultiColor(shot.token,p,stop,clock).code==Code::LicenseRequired&&queries==1);licensed=Code::OK;
    stopped=Code::Cancelled;assert(run.findMultiColor(shot.token,p,stop,clock).code==Code::Cancelled&&queries==1);stopped=Code::OK;
    badResult=true;assert(run.findMultiColor(shot.token,p,stop,clock).code==Code::BackendUnavailable);badResult=false;
    Run foreign(d);const auto other=foreign.capture(1000,stop,clock);assert(run.findMultiColor(other.token,p,stop,clock).code==Code::OwnerMismatch);
    MultiResult cross;std::thread worker([&]{cross=run.findMultiColor(shot.token,p,stop,clock);});worker.join();assert(cross.code==Code::OwnerMismatch);
    evict=true;result=run.findMultiColor(shot.token,p,stop,clock);assert(result.code==Code::Expired&&!result.value.matched);evict=false;
    now+=1000;assert(foreign.findMultiColor(other.token,p,stop,clock).code==Code::Expired);
    assert(run.close(shot.token).already&&foreign.close(other.token).code==Code::OK&&live.empty()&&captures==2);
}
int main(){pure(Format::BGRA);pure(Format::RGBA);lifecycle(Platform::Rootfull);lifecycle(Platform::TrollStore);
    puts("SDK v2 bounded owned multi-color scan PASS: signed prevalidated offsets, stride/order/tolerance oracle, work cap, stop and native lease lifecycle; device unqualified.");}
