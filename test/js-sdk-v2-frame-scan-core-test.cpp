#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include <cassert>
#include <cstdio>
#include <map>
using namespace TLinkJSSDK::Frame;
static std::vector<uint8_t> pixels(Format format){
    std::vector<uint8_t> v(8*36,0xee);
    for(int y=0;y<8;++y){
        for(int x=0;x<8;++x){
            const size_t at=size_t(y)*36+size_t(x)*4;const auto r=uint8_t(x+y),g=uint8_t(y),b=uint8_t(x);
            v[at]=format==Format::BGRA?b:r;v[at+1]=g;v[at+2]=format==Format::BGRA?r:b;v[at+3]=255;
        }
    }
    return v;
}
static FindPlan plan(){FindPlan q;q.region={1,1,5,5};q.color={4,2,2};q.tolerance=1;q.step=2;return q;}
static ColorsPlan points(){ColorsPlan q;q.points={{3,1,4,1,3},{1,3,4,3,1},{3,1,4,1,3}};return q;}
static void pure(Format format){
    NativeValue frame;frame.id=1;frame.width=8;frame.height=8;frame.format=format;
    const auto data=pixels(format);const Stop stop=[] {return Code::OK;};
    auto find=plan();Match value;
    assert(findSamples(find)==9&&findPixels(frame,data.data(),36,data.size(),find,value,stop)==Code::OK);
    assert(value.matched&&value.point.x==3&&value.point.y==1&&value.point.red==4&&value.point.green==1&&value.point.blue==3);
    find.step=1024;find.color={2,1,1};find.tolerance=0;
    assert(findSamples(find)==1&&findPixels(frame,data.data(),36,data.size(),find,value,stop)==Code::OK&&value.matched&&value.point.x==1&&value.point.y==1);
    find=plan();find.color={0,0,255};find.tolerance=0;assert(findPixels(frame,data.data(),36,data.size(),find,value,stop)==Code::OK&&!value.matched);
    find.color={255,0,255};find.tolerance=255;assert(findPixels(frame,data.data(),36,data.size(),find,value,stop)==Code::OK&&value.matched&&value.point.x==1&&value.point.y==1);
    find=plan();auto bad=find;bad.region.x=-1;assert(!validFindPlan(frame,bad));bad=find;bad.region.width=8;assert(!validFindPlan(frame,bad));
    bad=find;bad.region.height=0;assert(!validFindPlan(frame,bad));bad=find;bad.step=1025;assert(!validFindPlan(frame,bad));
    bad=find;bad.tolerance=256;assert(!validFindPlan(frame,bad));bad=find;bad.color.red=-1;assert(!validFindPlan(frame,bad));
    Match unchanged;unchanged.matched=true;unchanged.point={7,7,14,7,7};
    assert(findPixels(frame,data.data(),36,data.size()-1,find,unchanged,stop)==Code::BackendUnavailable&&unchanged.point.x==7);
    unsigned polls=0;const Stop cancel=[&]{return ++polls>=2?Code::Cancelled:Code::OK;};
    assert(findPixels(frame,data.data(),36,data.size(),find,unchanged,cancel)==Code::Cancelled&&unchanged.point.x==7);
    auto check=points();bool matched=false;assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::OK&&matched);
    check.points[0].red=5;assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::OK&&!matched);
    check.tolerance=1;assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::OK&&matched);
    check.tolerance=0;check.points.back().x=8;matched=true;
    assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::InvalidArgument&&matched);
    check=points();check.points[0].red=255;polls=0;const Stop terminal=[&]{return ++polls>=3?Code::Cancelled:Code::OK;};
    assert(testPixels(frame,data.data(),36,data.size(),check,matched,terminal)==Code::Cancelled&&matched);
    check.points.assign(512,{0,0,0,0,0});assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::OK&&matched);
    check.points.push_back({0,0,0,0,0});assert(testPixels(frame,data.data(),36,data.size(),check,matched,stop)==Code::InvalidArgument);
}
static void leases(Platform platform){
    uint64_t now=100;uint32_t next=0;unsigned captures=0,queries=0,rejoins=0;
    bool removeAfterRead=false,badMatch=false;Code stopped=Code::OK,licensed=Code::OK;
    std::map<uint32_t,NativeValue> live;
    auto driver=std::make_shared<Driver>();driver->platform=platform;driver->authorize=[] {return Code::OK;};
    driver->authorizePick=[] {return Code::OK;};driver->authorizeScan=[&] {return licensed;};
    driver->capture=[&](uint32_t,NativeValue &frame,const Stop &check){
        assert(check()==Code::OK);++captures;frame.id=++next;frame.width=8;frame.height=8;frame.format=platform==Platform::Rootfull?Format::BGRA:Format::RGBA;live[frame.id]=frame;return Code::OK;
    };
    driver->release=[&](uint32_t id){return int(live.erase(id));};
    driver->pick=[](const NativeValue &,const std::vector<Point> &,std::vector<Color> &,const Stop &){return Code::Unsupported;};
    driver->validatePick=[&](const NativeValue &frame,const Stop &check){
        ++rejoins;const auto code=check();if(code!=Code::OK)return code;return live.count(frame.id)?Code::OK:Code::Expired;
    };
    const auto data=pixels(platform==Platform::Rootfull?Format::BGRA:Format::RGBA);
    driver->find=[&](const NativeValue &frame,const FindPlan &q,Match &out,const Stop &check){
        ++queries;if(!live.count(frame.id))return Code::Expired;
        const auto code=findPixels(frame,data.data(),36,data.size(),q,out,check);
        if(removeAfterRead)live.erase(frame.id);
        if(badMatch){out.matched=true;out.point={0,0,0,0,0};}
        return code;
    };
    driver->testColors=[&](const NativeValue &frame,const ColorsPlan &q,bool &matched,const Stop &check){
        ++queries;if(!live.count(frame.id))return Code::Expired;
        const auto code=testPixels(frame,data.data(),36,data.size(),q,matched,check);
        if(removeAfterRead)live.erase(frame.id);
        return code;
    };
    Run run(driver);const Stop stop=[&]{return stopped;};const Clock clock=[&]{return now;};
    const auto shot=run.capture(1000,stop,clock);assert(shot.code==Code::OK);
    auto query=plan();auto r=run.findColor(shot.token,query,stop,clock);assert(r.code==Code::OK&&r.value.matched&&r.value.point.x==3);
    assert(run.isColors(shot.token,points(),stop,clock).value.matched&&queries==2&&captures==1&&rejoins==2);
    assert(run.admitScanPublication(TLinkJSSDK::Operation::FrameFindColor,shot.token,stop,clock)==Code::OK);
    query.region.width=8;assert(run.findColor(shot.token,query,stop,clock).code==Code::InvalidArgument&&queries==2);
    query=plan();auto check=points();check.points[0].red=255;check.points.back().x=8;
    assert(run.isColors(shot.token,check,stop,clock).code==Code::InvalidArgument&&queries==2);
    badMatch=true;r=run.findColor(shot.token,query,stop,clock);assert(r.code==Code::BackendUnavailable&&!r.value.matched);badMatch=false;
    licensed=Code::LicenseRequired;assert(run.findColor(shot.token,query,stop,clock).code==Code::LicenseRequired);licensed=Code::OK;
    Run other(driver);const auto foreign=other.capture(1000,stop,clock);assert(foreign.code==Code::OK);
    assert(run.isColors(foreign.token,points(),stop,clock).code==Code::OwnerMismatch);
    ScanResult cross;std::thread worker([&]{cross=run.findColor(shot.token,query,stop,clock);});worker.join();assert(cross.code==Code::OwnerMismatch);
    removeAfterRead=true;r=run.findColor(shot.token,query,stop,clock);assert(r.code==Code::Expired&&!r.value.matched);
    removeAfterRead=false;assert(run.admitScanPublication(TLinkJSSDK::Operation::FrameFindColor,shot.token,stop,clock)==Code::Expired);
    now+=1000;assert(other.isColors(foreign.token,points(),stop,clock).code==Code::Expired);
    assert(other.close(foreign.token).code==Code::OK&&run.close(shot.token).already&&captures==2&&live.empty());
}
int main(){
    pure(Format::BGRA);pure(Format::RGBA);leases(Platform::Rootfull);leases(Platform::TrollStore);
    std::puts("SDK v2 bounded owned frame scan PASS: padded BGRA/RGBA, row-major step, saturated tolerance, true/false/no-match, full prevalidation, cancellation/eviction/final owner checks.");
}
