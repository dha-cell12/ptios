#include "../shared/jsruntime/TLinkJSImageCore.h"
#include <cassert>
#include <cstdio>
#include <thread>
using namespace TLinkJSSDK::Image;
int main(){
    Code authorization=Code::OK,stopped=Code::OK;
    const Stop stop=[&]{return stopped;};
    auto driver=std::make_shared<Driver>();
    driver->authorize=[&]{return authorization;};
    size_t live=0,calls=0;
    TLinkImageMemory memory(1,256,256);
    driver->decode=[&](const uint8_t *bytes,size_t length,Encoding format,Payload &out,const Stop &check){
        ++calls;assert(bytes&&length==1&&format==Encoding::PNG);
        const Code code=check();if(code!=Code::OK)return code;
        auto charge=memory.reserve(TLinkImageKind::Image,4);if(!charge)return Code::Busy;
        ++live;
        auto *pixels=new uint8_t[4]{1,2,3,255};
        out=Payload{1,1,Format::RGBA,std::shared_ptr<const void>(pixels,[&live,charge](const void *p){(void)charge;delete[] static_cast<const uint8_t *>(p);--live;}),pixels,4,4};
        return Code::OK;
    };
    const Run::Producer produce=[](const Driver &d,Payload &out,const Stop &check){
        const uint8_t byte=0;return d.decode(&byte,1,Encoding::PNG,out,check);
    };
    Run a(driver),b(driver);Run helper({});
    assert(helper.open(produce,stop).code==Code::Unsupported);
    authorization=Code::LicenseRequired;assert(a.open(produce,stop).code==Code::LicenseRequired&&calls==0);
    authorization=Code::OK;
    bool entered=false;
    const Stop reentrant=[&]{if(!entered){entered=true;assert(a.open(produce,stop).code==Code::Busy);}return Code::OK;};
    const auto first=a.open(produce,reentrant);assert(first.code==Code::OK&&first.width==1&&first.height==1&&live==1);
    assert(a.admitPublication(first.token,stop)==Code::OK);
    assert(b.close(first.token).code==Code::OwnerMismatch);
    std::thread foreign([&]{assert(a.close(first.token).code==Code::OwnerMismatch);assert(a.open(produce,stop).code==Code::OwnerMismatch);});foreign.join();
    assert(a.close(first.token+1).code==Code::OwnerMismatch&&live==1);
    auto afterCancel=a.open([&](const Driver &d,Payload &out,const Stop &check){
        const Code code=produce(d,out,check);stopped=Code::Cancelled;return code;
    },stop);
    assert(afterCancel.code==Code::Cancelled&&live==1&&memory.stats().images==4);stopped=Code::OK;
    assert(a.open([&](const Driver &d,Payload &out,const Stop &check){
        const Code code=produce(d,out,check);out.width=8193;return code;
    },stop).code==Code::BackendUnavailable&&live==1);
    assert(a.open([&](const Driver &d,Payload &out,const Stop &check){
        assert(a.open(produce,stop).code==Code::Busy);return produce(d,out,check);
    },stop).code==Code::OK&&live==2);
    while(live<MaxHandles)assert(a.open(produce,stop).code==Code::OK);
    const size_t before=calls;assert(a.open(produce,stop).code==Code::Busy&&calls==before);
    authorization=Code::LicenseRequired;
    assert(a.admitPublication(first.token,stop)==Code::LicenseRequired);
    const auto close=a.close(first.token);assert(close.code==Code::OK&&!close.already&&live==MaxHandles-1);
    assert(a.close(first.token).already);
    authorization=Code::OK;assert(a.admitPublication(first.token,stop)==Code::Expired);
    const auto later=a.open(produce,stop);assert(later.code==Code::OK&&later.token!=first.token);
    a.closeAll();assert(live==0&&memory.stats().images==0&&objectCount().load()==0);
    assert(a.open(produce,stop).code==Code::Cancelled&&a.close(later.token).already);
    Run c(driver),d(driver),e(driver),f(driver),g(driver);
    for(Run *run:{&b,&c,&d,&e})for(size_t i=0;i<MaxHandles;++i)assert(run->open(produce,stop).code==Code::OK);
    assert(live==64&&objectCount().load()==64&&g.open(produce,stop).code==Code::Busy);
    b.closeAll();assert(g.open(produce,stop).code==Code::OK);
    c.closeAll();d.closeAll();e.closeAll();g.closeAll();
    assert(live==0&&objectCount().load()==0&&memory.stats().total==0);
    std::puts("SDK private image handles, admission/charge, owner, cancellation, cleanup PASS");
}
