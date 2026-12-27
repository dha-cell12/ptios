#include "../shared/jsruntime/TLinkJSFrameMatch.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <thread>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Frame;
static Image::Payload image(int w,int h,Image::Format format,size_t stride){
    auto data=std::make_shared<std::vector<uint8_t>>(stride*size_t(h),uint8_t(0));
    return Image::Payload{w,h,format,data,data->data(),stride,data->size()};
}
static uint8_t *writable(Image::Payload &p){return const_cast<uint8_t *>(p.bytes);} // controlled fixture only
static ImageMatch oracle(const NativeValue &frame,const std::vector<uint8_t> &pixels,size_t row,
    const Image::Payload &needle,const ImagePlan &plan){
    const int fr=frame.format==Format::BGRA?2:0,ir=needle.format==Image::Format::BGRA?2:0;
    uint64_t best=UINT64_MAX;Point point{};
    for(int y=plan.region.y;y+needle.height<=plan.region.y+plan.region.height;y+=plan.step)
        for(int x=plan.region.x;x+needle.width<=plan.region.x+plan.region.width;x+=plan.step){
            uint64_t sad=0;
            for(int j=0;j<needle.height;++j)for(int i=0;i<needle.width;++i){
                const auto *a=pixels.data()+size_t(y+j)*row+size_t(x+i)*4;
                const auto *b=needle.bytes+size_t(j)*needle.stride+size_t(i)*4;
                sad+=uint64_t(std::abs(int(a[fr])-int(b[ir]))+std::abs(int(a[1])-int(b[1]))+std::abs(int(a[2-fr])-int(b[2-ir])));
            }
            if(sad<best){best=sad;point={x,y};}
        }
    const uint64_t max=uint64_t(needle.width)*uint64_t(needle.height)*765;
    ImageMatch out;out.scorePermille=int((max-best)*1000/max);out.matched=out.scorePermille>=plan.minScorePermille;
    if(out.matched)out.point=point;
    return out;
}
int main(){
    const Stop ok=[]{return Code::OK;};
    std::mt19937 random(903);unsigned compared=0;
    for(Format f:{Format::BGRA,Format::RGBA})for(Image::Format i:{Image::Format::BGRA,Image::Format::RGBA}){
        NativeValue frame{1,7,6,f};const size_t row=32;std::vector<uint8_t> pixels(row*6);
        auto needle=image(2,3,i,12);
        for(unsigned run=0;run<500;++run){
            for(auto &v:pixels)v=uint8_t(random());
            for(size_t n=0;n<needle.length;++n)writable(needle)[n]=uint8_t(random());
            ImagePlan plan;plan.region={1,1,6,5};plan.step=int(run%3)+1;plan.minScorePermille=int(run%1001);
            ImageMatch result;assert(matchPixels(frame,pixels.data(),int(row),pixels.size(),needle,plan,result,ok)==Code::OK);
            const auto expected=oracle(frame,pixels,row,needle,plan);
            assert(result.matched==expected.matched&&result.scorePermille==expected.scorePermille&&
                result.point.x==expected.point.x&&result.point.y==expected.point.y);++compared;
        }
    }
    NativeValue frame{3,4,4,Format::BGRA};std::vector<uint8_t> pixels(20*4,0);auto needle=image(1,1,Image::Format::RGBA,4);
    writable(needle)[0]=255;writable(needle)[3]=255;
    pixels[2]=255;pixels[4*3+2]=255; // exact tied at (0,0) and (3,0), alpha differs
    ImagePlan plan;plan.region={0,0,4,4};plan.minScorePermille=1000;
    ImageMatch result;assert(matchPixels(frame,pixels.data(),20,pixels.size(),needle,plan,result,ok)==Code::OK&&result.matched&&result.point.x==0&&result.point.y==0&&result.scorePermille==1000);
    plan.region={1,1,2,2};assert(matchPixels(frame,pixels.data(),20,pixels.size(),needle,plan,result,ok)==Code::OK&&!result.matched&&result.scorePermille==666);
    plan.minScorePermille=666;assert(matchPixels(frame,pixels.data(),20,pixels.size(),needle,plan,result,ok)==Code::OK&&result.matched&&result.point.x==1&&result.point.y==1);
    plan.minScorePermille=667;assert(matchPixels(frame,pixels.data(),20,pixels.size(),needle,plan,result,ok)==Code::OK&&!result.matched);
    plan.region={3,3,2,2};assert(matchPixels(frame,pixels.data(),20,pixels.size(),needle,plan,result,ok)==Code::InvalidArgument);
    plan.region={0,0,4,4};assert(matchPixels(frame,pixels.data(),20,pixels.size()-1,needle,plan,result,ok)==Code::BackendUnavailable);
    auto huge=image(64,64,Image::Format::BGRA,256);NativeValue large{4,1080,1920,Format::BGRA};ImagePlan expensive;expensive.region={0,0,1080,1920};
    assert(!validImagePlan(large,huge,expensive));expensive.step=64;assert(validImagePlan(large,huge,expensive));
    NativeValue maxFrame{5,2048,2048,Format::BGRA};std::vector<uint8_t> maxPixels(size_t(2048)*2048*4,255);auto maxNeedle=image(2048,2048,Image::Format::BGRA,8192);
    ImagePlan maximum;maximum.region={0,0,2048,2048};maximum.minScorePermille=0;
    assert(matchPixels(maxFrame,maxPixels.data(),8192,maxPixels.size(),maxNeedle,maximum,result,ok)==Code::OK&&result.matched&&result.scorePermille==0);
    int polls=0;result.scorePermille=123;
    assert(matchPixels(maxFrame,maxPixels.data(),8192,maxPixels.size(),maxNeedle,maximum,result,[&]{return ++polls==5?Code::Cancelled:Code::OK;})==Code::Cancelled&&result.scorePermille==123);
    // Two native resources: retain slot+payload during in-flight close and refuse final publication.
    auto idriver=std::make_shared<Image::Driver>();idriver->authorize=ok;idriver->decode=[](const uint8_t *,size_t,Image::Encoding,Image::Payload &out,const Image::Stop &){out=image(1,1,Image::Format::RGBA,4);return Code::OK;};
    auto images=std::make_shared<Image::Run>(idriver),foreignImages=std::make_shared<Image::Run>(idriver);
    const auto producer=[](const Image::Driver &d,Image::Payload &out,const Image::Stop &stop){const uint8_t b=0;return d.decode(&b,1,Image::Encoding::PNG,out,stop);};
    const auto opened=images->open(producer,ok),foreign=foreignImages->open(producer,ok);
    assert(opened.code==Code::OK&&foreign.code==Code::OK);Image::Lease owned,other;
    assert(images->acquire(opened.token,owned,ok)==Code::OK&&foreignImages->acquire(foreign.token,other,ok)==Code::OK);
    auto driver=std::make_shared<Driver>();driver->authorize=ok;driver->authorizeMatch=ok;
    driver->capture=[&](uint32_t,NativeValue &out,const Stop &){out=frame;return Code::OK;};driver->release=[](uint32_t){return 1;};
    bool live=true,closeDuring=false;unsigned calls=0;
    driver->validateMatch=[&](const NativeValue &,const Stop &stop){const auto code=stop();return code!=Code::OK?code:live?Code::OK:Code::Expired;};
    driver->matchImage=[&](const NativeValue &value,const Image::Payload &valueImage,const ImagePlan &request,ImageMatch &out,const Stop &stop){
        ++calls;
        if(closeDuring){assert(images->close(opened.token).code==Code::OK);assert(Image::objectCount().load()==2);}
        return matchPixels(value,pixels.data(),20,pixels.size(),valueImage,request,out,stop);
    };
    Run native(driver,images);const auto captured=native.capture(5000,ok);assert(captured.code==Code::OK);
    plan.region={0,0,4,4};plan.minScorePermille=0;
    assert(native.matchImage(captured.token,other,plan,ok).code==Code::OwnerMismatch&&calls==0);
    assert(native.matchImage(captured.token,owned,plan,ok).code==Code::OK&&calls==1);
    auto forged=owned;forged.value.bytes+=1;assert(native.matchImage(captured.token,forged,plan,ok).code==Code::ContextChanged&&calls==1);
    forged=Image::Lease{};
    live=false;assert(native.admitMatchPublication(captured.token,owned,ok)==Code::Expired);live=true;
    closeDuring=true;assert(native.matchImage(captured.token,owned,plan,ok).code==Code::Expired&&Image::objectCount().load()==2);
    owned=Image::Lease{};assert(Image::objectCount().load()==1);
    foreignImages->closeAll();assert(Image::objectCount().load()==1);other=Image::Lease{};assert(Image::objectCount().load()==0);
    std::printf("SDK exact fixed RGB match %u scalar oracle cases, score/work/cancellation, held private lease and final owner checks PASS.\n",compared);
}
