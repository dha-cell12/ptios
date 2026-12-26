#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace TLinkJSSDK::Frame;
struct Fixture {
    uint64_t now=100;uint32_t next=0;unsigned captures=0,picks=0,checks=0;
    Code stop=Code::OK,license=Code::OK;bool staleOnPick=false,badShape=false,cancelOnPick=false;
    std::map<uint32_t,NativeValue> live;
    const std::vector<uint8_t> bgra={30,20,10,255,60,50,40,255,9,9,9,9,90,80,70,255,120,110,100,255,9,9,9,9};
    const std::vector<uint8_t> rgba={10,20,30,255,40,50,60,255,9,9,9,9,70,80,90,255,100,110,120,255,9,9,9,9};
    DriverPtr driver(Platform platform){
        auto d=std::make_shared<Driver>();d->platform=platform;
        d->authorize=[] {return Code::OK;};d->authorizePick=[&]{return license;};
        d->capture=[&,platform](uint32_t,NativeValue &v,const Stop &check){
            assert(check()==Code::OK);++captures;v.id=++next;v.width=2;v.height=2;
            v.format=platform==Platform::Rootfull?Format::BGRA:Format::RGBA;live[v.id]=v;return Code::OK;
        };
        d->release=[&](uint32_t id){return int(live.erase(id));};
        d->validatePick=[&](const NativeValue &v,const Stop &check){
            ++checks;const Code code=check();if(code!=Code::OK)return code;
            const auto it=live.find(v.id);if(it==live.end())return Code::Expired;
            return it->second.width==v.width&&it->second.height==v.height&&it->second.format==v.format?Code::OK:Code::ContextChanged;
        };
        d->pick=[&](const NativeValue &v,const std::vector<Point> &points,std::vector<Color> &colors,const Stop &check){
            ++picks;if(!live.count(v.id))return Code::Expired;
            const auto &bytes=v.format==Format::BGRA?bgra:rgba;
            if(cancelOnPick){stop=Code::Cancelled;return check();}
            const auto code=readPixels(v,bytes.data(),12,bytes.size(),points,colors,check);
            if(staleOnPick)live.erase(v.id);
            if(badShape&&!colors.empty())colors[0].red=256;
            return code;
        };return d;
    }
};
int main(){
    for(auto platform:{Platform::Rootfull,Platform::TrollStore}){
        Fixture f;auto d=f.driver(platform);Run run(d);Stop stop=[&]{return f.stop;};Clock clock=[&]{return f.now;};
        auto captured=run.capture(1000,stop,clock);assert(captured.code==Code::OK);
        std::vector<Point> points={{1,1},{0,0},{1,1},{1,0}};
        auto colors=run.pick(captured.token,points,stop,clock);assert(colors.code==Code::OK&&validColors(points,colors.colors));
        assert(colors.colors[0].red==100&&colors.colors[0].green==110&&colors.colors[0].blue==120);
        assert(colors.colors[1].red==10&&colors.colors[1].green==20&&colors.colors[1].blue==30);
        assert(colors.colors[2].red==100&&colors.colors[3].red==40&&f.picks==1&&f.captures==1);
        assert(run.admitPickPublication(captured.token,stop,clock)==Code::OK);
        for(const auto &bad:std::vector<std::vector<Point>>{{},{Point{-1,0}},{Point{2,0}},{Point{0,2}},std::vector<Point>(513,Point{0,0})})
            assert(run.pick(captured.token,bad,stop,clock).code==Code::InvalidArgument);
        assert(f.picks==1);auto max=run.pick(captured.token,std::vector<Point>(512,Point{1,0}),stop,clock);
        assert(max.code==Code::OK&&max.colors.size()==512&&max.colors.back().red==40);
        f.license=Code::LicenseRequired;assert(run.pick(captured.token,points,stop,clock).code==Code::LicenseRequired);f.license=Code::OK;
        f.badShape=true;auto malformed=run.pick(captured.token,points,stop,clock);assert(malformed.code==Code::BackendUnavailable&&malformed.colors.empty());f.badShape=false;
        f.cancelOnPick=true;auto cancelled=run.pick(captured.token,points,stop,clock);assert(cancelled.code==Code::Cancelled&&cancelled.colors.empty());f.cancelOnPick=false;f.stop=Code::OK;
        Run other(d);auto foreign=other.capture(1000,stop,clock);assert(foreign.code==Code::OK);
        assert(run.pick(foreign.token,points,stop,clock).code==Code::OwnerMismatch);
        ColorResult cross;std::thread worker([&]{cross=run.pick(captured.token,points,stop,clock);});worker.join();assert(cross.code==Code::OwnerMismatch);
        f.staleOnPick=true;auto stale=run.pick(captured.token,points,stop,clock);assert(stale.code==Code::Expired&&stale.colors.empty());f.staleOnPick=false;
        assert(run.admitPickPublication(captured.token,stop,clock)==Code::Expired);
        f.now+=1000;assert(other.pick(foreign.token,points,stop,clock).code==Code::Expired);
        assert(other.close(foreign.token).code==Code::OK&&other.pick(foreign.token,points,stop,clock).code==Code::Expired);
        assert(run.close(captured.token).already&&f.captures==2);run.closeAll();other.closeAll();assert(f.live.empty());
        std::vector<Color> sentinel={{99,99,1,2,3}};NativeValue sample;sample.id=1;sample.width=2;sample.height=2;sample.format=platform==Platform::Rootfull?Format::BGRA:Format::RGBA;
        const auto &bytes=sample.format==Format::BGRA?f.bgra:f.rgba;
        assert(readPixels(sample,bytes.data(),7,bytes.size(),points,sentinel,stop)==Code::BackendUnavailable&&sentinel[0].x==99);
        assert(readPixels(sample,bytes.data(),12,23,points,sentinel,stop)==Code::BackendUnavailable&&sentinel[0].x==99);
        unsigned polls=0;assert(readPixels(sample,bytes.data(),12,bytes.size(),points,sentinel,[&]{return ++polls>=3?Code::Cancelled:Code::OK;})==Code::Cancelled&&sentinel[0].x==99);
    }
    std::puts("SDK v2 stored frame RGB reader PASS: BGRA/RGBA padded bytes, exact channel/order/bounds, 512 cap, foreign/closed/expired, revoke/cancel/eviction, no partial output.");
}
