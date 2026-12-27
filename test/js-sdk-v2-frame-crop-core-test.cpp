#include "../shared/jsruntime/TLinkJSFrameCrop.h"
#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include <cassert>
#include <cstdio>
#include <thread>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
static Image::Payload allocate(TLinkImageMemory &memory,int width,int height,Image::Format format){
    const size_t row=size_t(width)*4,length=row*size_t(height);
    auto charge=memory.reserve(TLinkImageKind::Image,length);if(!charge)return {};
    struct Resource {std::shared_ptr<TLinkImageCharge> charge;std::vector<uint8_t> pixels;};
    auto resource=std::make_shared<Resource>();resource->charge=std::move(charge);resource->pixels.resize(length);
    return {width,height,format,resource,resource->pixels.data(),row,length};
}
int main(){
    const Stop ok=[]{return Code::OK;};
    unsigned cases=0;
    for(Format format:{Format::BGRA,Format::RGBA}){
        const NativeValue frame{1,7,6,format};const int stride=32;
        std::vector<uint8_t> source(size_t(stride)*6);
        for(size_t i=0;i<source.size();++i)source[i]=uint8_t(i%251);
        for(int y=0;y<6;++y)for(int x=0;x<7;++x)for(int h=1;h<=6-y;++h)for(int w=1;w<=7-x;++w){
            Region region{x,y,w,h};std::vector<uint8_t> output(size_t(w)*size_t(h)*4,255);
            assert(copyCropPixels(frame,source.data(),stride,source.size(),region,output.data(),output.size(),ok)==Code::OK);
            for(int j=0;j<h;++j)for(int i=0;i<w*4;++i)
                assert(output[size_t(j)*size_t(w)*4+size_t(i)]==source[size_t(y+j)*size_t(stride)+size_t(x)*4+size_t(i)]);
            ++cases;
        }
        std::vector<uint8_t> small(16);
        for(const auto &invalid:std::vector<Region>{{-1,0,2,2},{0,0,0,2},{6,0,2,2},{0,5,2,2},{0,0,INT_MAX,2}})
            assert(copyCropPixels(frame,source.data(),stride,source.size(),invalid,small.data(),small.size(),ok)==Code::InvalidArgument);
        assert(copyCropPixels(frame,source.data(),stride,source.size(),{0,0,2,2},small.data(),15,ok)==Code::BackendUnavailable);
        assert(copyCropPixels(frame,source.data(),stride,source.size()-1,{0,0,2,2},small.data(),16,ok)==Code::BackendUnavailable);
        assert(copyCropPixels(frame,source.data(),stride,source.size(),{0,0,2,2},source.data()+1,16,ok)==Code::BackendUnavailable);
    }
    NativeValue wide{2,2048,2,Format::BGRA};std::vector<uint8_t> src(16384,42),dst(16384,0);
    unsigned polls=0;assert(copyCropPixels(wide,src.data(),8192,src.size(),{0,0,2048,2},dst.data(),dst.size(),
        [&]{return ++polls==3?Code::Cancelled:Code::OK;})==Code::Cancelled);
    assert(dst[4095]==42&&dst[4096]==0);
    NativeValue large{3,4096,2048,Format::BGRA};
    assert(validCrop(large,{0,0,2048,2048})&&!validCrop(large,{0,0,2049,2048}));
    large.height=4096;assert(!validCrop(large,{0,0,1,1}));

    TLinkImageMemory ledger(1,1024,1024);
    auto idriver=std::make_shared<Image::Driver>();idriver->authorize=ok;
    idriver->decode=[&](const uint8_t *,size_t,Image::Encoding,Image::Payload &out,const Image::Stop &){
        out=allocate(ledger,1,1,Image::Format::BGRA);return out.native?Code::OK:Code::Busy;
    };
    auto images=std::make_shared<Image::Run>(idriver);
    auto driver=std::make_shared<Driver>();driver->authorize=ok;driver->authorizeMatch=ok;driver->authorizeCrop=ok;
    NativeValue frame{0,4,4,Format::BGRA};std::vector<uint8_t> pixels(20*4);
    for(size_t i=0;i<pixels.size();++i)pixels[i]=uint8_t(i);
    uint64_t now=100;const Clock clock=[&]{return now;};
    uint32_t next=0;bool validLive=true,expireAtFinal=false,closeDuring=false,malformed=false,denyCrop=false;unsigned captures=0,copies=0;
    driver->capture=[&](uint32_t,NativeValue &out,const Stop &){out=frame;out.id=++next;++captures;return Code::OK;};
    driver->release=[](uint32_t){return 1;};driver->authorizeCrop=[&]{return denyCrop?Code::LicenseRequired:Code::OK;};
    driver->validateCrop=[&](const NativeValue &,const Stop &stop){const Code code=stop();return code!=Code::OK?code:validLive&&!expireAtFinal?Code::OK:Code::Expired;};
    driver->validateMatch=driver->validateCrop;
    Run native(driver,images),foreign(driver,images);
    driver->cropImage=[&](const NativeValue &f,const Region &region,Image::Payload &out,const Stop &stop){
        ++copies;auto pending=allocate(ledger,region.width,region.height,Image::Format::BGRA);
        if(!pending.native)return Code::Busy;
        const Code code=copyCropPixels(f,pixels.data(),20,pixels.size(),region,const_cast<uint8_t *>(pending.bytes),pending.length,stop);
        if(code!=Code::OK)return code;
        if(closeDuring)now+=5000;
        if(malformed)pending.width+=1;
        out=std::move(pending);return Code::OK;
    };
    driver->matchImage=[&](const NativeValue &f,const Image::Payload &image,const ImagePlan &plan,ImageMatch &out,const Stop &stop){
        return matchPixels(f,pixels.data(),20,pixels.size(),image,plan,out,stop);
    };
    const auto a=native.capture(5000,ok,clock),b=foreign.capture(5000,ok,clock);
    assert(a.code==Code::OK&&b.code==Code::OK);
    const Region roi{1,1,2,2};
    assert(native.crop(b.token,roi,ok,clock).code==Code::OwnerMismatch&&copies==0);
    denyCrop=true;assert(native.crop(a.token,roi,ok,clock).code==Code::LicenseRequired&&copies==0);denyCrop=false;
    const auto cropped=native.crop(a.token,roi,ok,clock);
    assert(cropped.code==Code::OK&&cropped.width==2&&cropped.height==2&&copies==1&&ledger.stats().images==16&&Image::objectCount().load()==1);
    Image::Lease lease;assert(images->acquire(cropped.token,lease,ok)==Code::OK&&lease.origin==Image::Origin::Crop&&lease.originFrame==a.token);
    assert(lease.value.bytes!=pixels.data()&&lease.value.bytes[0]==pixels[24]&&lease.value.bytes[8]==pixels[44]);
    assert(native.admitCropPublication(b.token,lease,ok,clock)==Code::OwnerMismatch);
    auto forged=lease;forged.origin=Image::Origin::Asset;assert(images->localLease(forged)==Code::ContextChanged);forged=Image::Lease{};
    assert(native.close(a.token).code==Code::OK);assert(images->localLease(lease)==Code::OK&&lease.value.bytes[0]==24);
    const auto nextFrame=native.capture(5000,ok,clock);ImagePlan plan;plan.region={0,0,4,4};plan.minScorePermille=1000;
    const auto matched=native.matchImage(nextFrame.token,lease,plan,ok,clock);
    assert(matched.code==Code::OK&&matched.value.matched&&matched.value.point.x==1&&matched.value.point.y==1&&captures==3);
    expireAtFinal=true;assert(native.crop(nextFrame.token,roi,ok,clock).code==Code::Expired&&ledger.stats().images==16);expireAtFinal=false;
    malformed=true;assert(native.crop(nextFrame.token,roi,ok,clock).code==Code::BackendUnavailable&&ledger.stats().images==16);malformed=false;
    closeDuring=true;assert(native.crop(nextFrame.token,roi,ok,clock).code==Code::Expired&&ledger.stats().images==16);closeDuring=false;
    const auto available=native.capture(5000,ok,clock);assert(available.code==Code::OK);
    const auto asset=[](const Image::Driver &d,Image::Payload &out,const Image::Stop &stop){uint8_t b=0;return d.decode(&b,1,Image::Encoding::PNG,out,stop);};
    for(size_t n=1;n<Image::MaxHandles;++n)assert(images->open(asset,ok).code==Code::OK);
    const auto before=copies;assert(native.crop(available.token,roi,ok,clock).code==Code::Busy&&copies==before);
    images->closeAll();assert(ledger.stats().images==16&&Image::objectCount().load()==1);
    assert(lease.value.bytes[0]==24);lease=Image::Lease{};assert(ledger.stats().total==0&&Image::objectCount().load()==0);
    std::printf("SDK independent ROI crop %u scalar padded-row cases, aliases, shared cap, origin, frame expiry and held image lifetime PASS.\n",cases);
}
