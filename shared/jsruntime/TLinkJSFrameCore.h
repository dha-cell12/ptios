#pragma once
#include "TLinkJSAppCore.h"
#include "TLinkJSImageCore.h"
#include "../TLinkImageStorage.h"
#include "../TLinkOCRPolicy.h"
#include "../TLinkUTF8TailWindow.h"
#include "../TLinkScreenGeometry.h"
#include <array>
#include <thread>
#include <vector>

namespace TLinkJSSDK { namespace Frame {
using App::Code;using App::Platform;using App::Stop;using App::Clock;
constexpr uint32_t DefaultTTL=1000,MaxTTL=5000;
constexpr size_t MaxFrames=3,MaxPickPoints=512,MaxColorReplyBytes=64*1024,MaxFindSamples=8*1024*1024;
constexpr int MaxFindStep=1024;
constexpr uint64_t MaxMatchComparisons=16*1024*1024;
constexpr uint64_t MaxToken=9007199254740991ULL,SequenceMask=(uint64_t(1)<<29)-1,MaxEpoch=MaxToken>>29;
inline uint64_t nextEpoch(){
    static std::atomic<uint64_t> value{0};uint64_t current=value.load();
    while(current<MaxEpoch)if(value.compare_exchange_weak(current,current+1))return current+1;
    return 0;
}
enum class Format {Unknown,BGRA,RGBA};
struct NativeValue {uint32_t id=0;int width=0,height=0;Format format=Format::Unknown;};
inline bool valid(const NativeValue &v){
    size_t pixels=0;
    return v.id&&v.id<=2147483647U&&v.width>0&&v.height>0&&
        TLinkImagePixels(size_t(v.width),size_t(v.height),16*1024*1024,&pixels)&&
        (v.format==Format::BGRA||v.format==Format::RGBA);
}
struct Point {int x=0,y=0;};
struct Color {int x=0,y=0,red=0,green=0,blue=0;};
inline bool pickOperation(Operation op){return op==Operation::FramePickColor||op==Operation::FramePickColors;}
inline bool scanOperation(Operation op){return op==Operation::FrameFindColor||op==Operation::FrameIsColors||op==Operation::FrameFindMultiColor;}
struct RGB {int red=0,green=0,blue=0;};
struct Region {int x=0,y=0,width=0,height=0;};
// A screenshot creates a bounded private image file, not a frame or pixel return.
constexpr size_t MaxScreenshotBytes=Image::MaxEncodedBytes,MaxScreenshotPixels=Image::MaxPixels;
enum class ScreenshotFormat {PNG,JPEG};
struct ScreenshotPlan {bool hasRegion=false;Region region;ScreenshotFormat format=ScreenshotFormat::PNG;int quality=85;};
struct ScreenshotValue {
    int width=0,height=0;ScreenshotFormat format=ScreenshotFormat::PNG;
    // Reverse destruction frees byte storage before retiring the native memory charge.
    std::shared_ptr<TLinkImageCharge> charge;std::vector<uint8_t> bytes;
    ScreenshotValue()=default;ScreenshotValue(const ScreenshotValue &)=delete;ScreenshotValue &operator=(const ScreenshotValue &)=delete;
    ScreenshotValue(ScreenshotValue &&)=default;
    ScreenshotValue &operator=(ScreenshotValue &&other)noexcept{
        if(this!=&other){ScreenshotValue pending(std::move(other));std::swap(width,pending.width);std::swap(height,pending.height);
            std::swap(format,pending.format);charge.swap(pending.charge);bytes.swap(pending.bytes);}
        return *this;
    }
};
inline bool validScreenshotOptions(const ScreenshotPlan &plan){
    return (plan.format==ScreenshotFormat::PNG&&plan.quality==85)||(plan.format==ScreenshotFormat::JPEG&&plan.quality>=1&&plan.quality<=100);
}
inline bool validScreenshotProbePlan(const ScreenshotPlan &plan){
    if(!validScreenshotOptions(plan))return false;
    const auto &r=plan.region;size_t pixels=0,bounds=0;
    if(!plan.hasRegion)return !r.x&&!r.y&&!r.width&&!r.height;
    return r.x>=0&&r.y>=0&&r.x<8192&&r.y<8192&&r.width>0&&r.height>0&&r.width<=8192-r.x&&r.height<=8192-r.y&&
        TLinkImagePixels(size_t(r.width),size_t(r.height),MaxScreenshotPixels,&pixels)&&
        TLinkImagePixels(size_t(r.x+r.width),size_t(r.y+r.height),8*1024*1024,&bounds);
}
inline bool resolveScreenshotRegion(const NativeValue &frame,const ScreenshotPlan &plan,Region &out){
    size_t pixels=0,source=0;if(!valid(frame)||!validScreenshotProbePlan(plan)||
        !TLinkImagePixels(size_t(frame.width),size_t(frame.height),8*1024*1024,&source))return false;
    const Region r=plan.hasRegion?plan.region:Region{0,0,frame.width,frame.height};
    if(r.x>=frame.width||r.y>=frame.height||r.width>frame.width-r.x||r.height>frame.height-r.y||
        !TLinkImagePixels(size_t(r.width),size_t(r.height),MaxScreenshotPixels,&pixels))return false;
    out=r;return true;
}
inline size_t screenshotWorkBytes(const NativeValue &frame,const ScreenshotPlan &plan){
    Region r;if(!resolveScreenshotRegion(frame,plan,r))return 0;
    // Conservative visible source/crop/encode workspace plus capped output and immutable file data.
    // Actual opaque ImageIO allocations are not claimed as exact RSS.
    return size_t(frame.width)*size_t(frame.height)*4+size_t(r.width)*size_t(r.height)*8+2*MaxScreenshotBytes+65536;
}
inline bool screenshotSignature(const uint8_t *data,size_t length,ScreenshotFormat format,int width,int height){
    if(!data||!length||length>MaxScreenshotBytes||width<1||height<1)return false;
    if(format==ScreenshotFormat::JPEG)return length>=4&&data[0]==0xff&&data[1]==0xd8&&data[length-2]==0xff&&data[length-1]==0xd9;
    if(format!=ScreenshotFormat::PNG||length<45)return false;
    const uint8_t signature[]={137,80,78,71,13,10,26,10};
    const uint8_t ihdr[]={0,0,0,13,73,72,68,82},iend[]={0,0,0,0,73,69,78,68};
    const auto be32=[](const uint8_t *b){return (uint32_t(b[0])<<24)|(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|uint32_t(b[3]);};
    return std::equal(signature,signature+8,data)&&std::equal(ihdr,ihdr+8,data+8)&&
        be32(data+16)==uint32_t(width)&&be32(data+20)==uint32_t(height)&&std::equal(iend,iend+8,data+length-12);
}
inline bool validScreenshotValue(const NativeValue &frame,const ScreenshotPlan &plan,const ScreenshotValue &value){
    Region r;return resolveScreenshotRegion(frame,plan,r)&&value.width==r.width&&value.height==r.height&&value.format==plan.format&&
        value.charge&&value.charge->bytes()>=screenshotWorkBytes(frame,plan)&&
        screenshotSignature(value.bytes.data(),value.bytes.size(),value.format,value.width,value.height);
}
struct FindPlan {Region region;RGB color;int tolerance=0,step=1;};
struct ColorsPlan {std::vector<Color> points;int tolerance=0;};
struct OffsetColor {int dx=0,dy=0,red=0,green=0,blue=0;};
struct MultiPlan {Region region;std::vector<OffsetColor> points;int tolerance=0,step=1;};
struct MultiMatch {bool matched=false;Point point;};
struct Match {bool matched=false;Color point;};
inline bool validCrop(const NativeValue &frame,const Region &region){
    size_t pixels=0,framePixels=0;
    return valid(frame)&&TLinkImagePixels(size_t(frame.width),size_t(frame.height),8*1024*1024,&framePixels)&&region.x>=0&&region.y>=0&&region.x<frame.width&&region.y<frame.height&&
        region.width>0&&region.height>0&&region.width<=frame.width-region.x&&region.height<=frame.height-region.y&&
        TLinkImagePixels(size_t(region.width),size_t(region.height),Image::MaxPixels,&pixels);
}
inline bool validCropPayload(const NativeValue &frame,const Region &region,const Image::Payload &image){
    return validCrop(frame,region)&&Image::valid(image)&&image.width==region.width&&image.height==region.height&&
        image.stride==size_t(region.width)*4&&
        ((frame.format==Format::BGRA&&image.format==Image::Format::BGRA)||(frame.format==Format::RGBA&&image.format==Image::Format::RGBA));
}
struct ImagePlan {Region region;int minScorePermille=900,step=1;};
struct ImageMatch {bool matched=false;Point point;int scorePermille=0;};
constexpr size_t MaxOCRTextBytes=16*1024,MaxOCRWhitelistBytes=256,MaxOCRReplyBytes=64*1024;
struct OCRPlan {Region region;std::string language="eng",whitelist;int psm=7,scaleUp=2,thresholdMode=0;};
struct OCRValue {std::string text;double confidence=-1;};
inline bool validOCRLanguage(const std::string &language){
    if(language.size()<2||language.size()>50)return false;
    std::array<std::string,3> parts;size_t count=0,start=0;
    for(size_t i=0;i<=language.size();++i){
        if(i<language.size()&&language[i]!='+')continue;
        if(count==parts.size()||i-start<2||i-start>16)return false;
        for(size_t j=start;j<i;++j){const char c=language[j];if(!(c>='a'&&c<='z')&&(j==start||!((c>='0'&&c<='9')||c=='_')))return false;}
        const auto token=language.substr(start,i-start);
        for(size_t j=0;j<count;++j)if(parts[j]==token)return false;
        parts[count++]=token;start=i+1;
    }return count>0;
}
inline bool validOCRString(const std::string &text,size_t cap){
    return text.size()<=cap&&text.find('\0')==std::string::npos&&
        TLinkUTF8TailWindow::validUTF8(reinterpret_cast<const uint8_t *>(text.data()),text.size());
}
inline bool validOCROptions(const OCRPlan &plan){
    return validOCRLanguage(plan.language)&&validOCRString(plan.whitelist,MaxOCRWhitelistBytes)&&
        (plan.psm==6||plan.psm==7||plan.psm==8)&&plan.scaleUp>=1&&plan.scaleUp<=4&&plan.thresholdMode>=0&&plan.thresholdMode<=2;
}
inline bool validOCRPlan(const NativeValue &frame,const OCRPlan &plan){
    const auto &r=plan.region;TLinkOCRImagePlan image;
    return valid(frame)&&validOCROptions(plan)&&r.x>=0&&r.y>=0&&r.x<frame.width&&r.y<frame.height&&
        r.width>0&&r.height>0&&r.width<=frame.width-r.x&&r.height<=frame.height-r.y&&
        TLinkOCRPlanImage(uint64_t(r.width),uint64_t(r.height),plan.scaleUp,true,image);
}
// Before a visual wait captures, the ROI must fit at least one supported native
// frame geometry and meet the same strict OCR work/options policy.
inline bool validOCRProbePlan(const OCRPlan &plan){
    const auto &r=plan.region;size_t pixels=0;TLinkOCRImagePlan image;
    return validOCROptions(plan)&&r.x>=0&&r.y>=0&&r.x<8192&&r.y<8192&&r.width>0&&r.height>0&&
        r.width<=8192-r.x&&r.height<=8192-r.y&&TLinkImagePixels(size_t(r.x+r.width),size_t(r.y+r.height),16*1024*1024,&pixels)&&
        TLinkOCRPlanImage(uint64_t(r.width),uint64_t(r.height),plan.scaleUp,true,image);
}
inline bool validOCRValue(const OCRValue &value){
    return validOCRString(value.text,MaxOCRTextBytes)&&std::isfinite(value.confidence)&&
        (value.confidence==-1||(value.confidence>=0&&value.confidence<=100));
}
inline uint64_t matchComparisons(const Image::Payload &image,const ImagePlan &plan){
    const auto &r=plan.region;
    if(!Image::valid(image)||image.width>r.width||image.height>r.height||plan.step<1||plan.step>MaxFindStep)return 0;
    const uint64_t x=uint64_t(r.width-image.width)/uint64_t(plan.step)+1;
    const uint64_t y=uint64_t(r.height-image.height)/uint64_t(plan.step)+1;
    const uint64_t size=uint64_t(image.width)*uint64_t(image.height);
    if(!x||!y||x>MaxMatchComparisons/y||x*y>MaxMatchComparisons/size)return 0;
    return x*y*size;
}
inline bool validImagePlan(const NativeValue &frame,const Image::Payload &image,const ImagePlan &plan){
    const auto &r=plan.region;
    return valid(frame)&&Image::valid(image)&&r.x>=0&&r.y>=0&&r.x<frame.width&&r.y<frame.height&&
        r.width>0&&r.height>0&&r.width<=frame.width-r.x&&r.height<=frame.height-r.y&&
        plan.minScorePermille>=0&&plan.minScorePermille<=1000&&matchComparisons(image,plan)!=0;
}
// Before an explicit visual-wait capture, reject any ROI that could not fit
// a supported native frame, or any image/search combination over the work cap.
inline bool validImageProbePlan(const Image::Payload &image,const ImagePlan &plan){
    const auto &r=plan.region;size_t pixels=0;
    return r.x>=0&&r.y>=0&&r.width>0&&r.height>0&&r.x<8192&&r.y<8192&&
        r.width<=8192-r.x&&r.height<=8192-r.y&&TLinkImagePixels(size_t(r.x+r.width),size_t(r.y+r.height),8*1024*1024,&pixels)&&
        plan.minScorePermille>=0&&plan.minScorePermille<=1000&&matchComparisons(image,plan)!=0;
}
inline bool validImageMatch(const Image::Payload &image,const ImagePlan &plan,const ImageMatch &value){
    if(value.scorePermille<0||value.scorePermille>1000||value.matched!=(value.scorePermille>=plan.minScorePermille))return false;
    if(!value.matched)return value.point.x==0&&value.point.y==0;
    const auto &r=plan.region;const auto &p=value.point;
    return p.x>=r.x&&p.y>=r.y&&int64_t(p.x)-r.x<=int64_t(r.width)-image.width&&
        int64_t(p.y)-r.y<=int64_t(r.height)-image.height&&plan.step>0&&
        (p.x-r.x)%plan.step==0&&(p.y-r.y)%plan.step==0;
}
inline bool channel(int v){return v>=0&&v<=255;}
inline bool toleranceValid(int tolerance){return channel(tolerance);}
inline bool rgbValid(int red,int green,int blue){return channel(red)&&channel(green)&&channel(blue);}
inline uint64_t findSamples(const FindPlan &plan){
    if(plan.step<1||plan.step>MaxFindStep||plan.region.width<1||plan.region.height<1)return 0;
    const uint64_t step=uint64_t(plan.step);
    return ((uint64_t(plan.region.width)+step-1)/step)*((uint64_t(plan.region.height)+step-1)/step);
}
inline bool validFindPlan(const NativeValue &frame,const FindPlan &plan){
    const auto &r=plan.region;const auto &c=plan.color;
    if(!valid(frame)||!rgbValid(c.red,c.green,c.blue)||!toleranceValid(plan.tolerance)||r.x<0||r.y<0||
        r.x>=frame.width||r.y>=frame.height||r.width<1||r.height<1||r.width>frame.width-r.x||r.height>frame.height-r.y)return false;
    const uint64_t samples=findSamples(plan);return samples&&samples<=MaxFindSamples;
}
inline bool validColorsPlan(const NativeValue &frame,const ColorsPlan &plan){
    if(!valid(frame)||!toleranceValid(plan.tolerance)||plan.points.empty()||plan.points.size()>MaxPickPoints)return false;
    for(const auto &p:plan.points)if(p.x<0||p.y<0||p.x>=frame.width||p.y>=frame.height||!rgbValid(p.red,p.green,p.blue))return false;
    return true;
}
inline bool inTolerance(int actual,int target,int tolerance){return actual>=target-tolerance&&actual<=target+tolerance;}
inline uint64_t multiSamples(const MultiPlan &plan){
    if(plan.points.empty()||plan.points.size()>MaxPickPoints)return 0;
    FindPlan anchors;anchors.region=plan.region;anchors.step=plan.step;
    const uint64_t count=findSamples(anchors);
    return count&&count<=MaxFindSamples/plan.points.size()?count*plan.points.size():0;
}
inline bool validMultiPlan(const NativeValue &frame,const MultiPlan &plan){
    FindPlan anchors;anchors.region=plan.region;anchors.step=plan.step;anchors.tolerance=plan.tolerance;
    if(!validFindPlan(frame,anchors)||!multiSamples(plan)||plan.points[0].dx||plan.points[0].dy)return false;
    const auto &r=plan.region;
    const int64_t lastX=int64_t(r.x)+(int64_t(r.width)-1)/plan.step*plan.step;
    const int64_t lastY=int64_t(r.y)+(int64_t(r.height)-1)/plan.step*plan.step;
    for(const auto &p:plan.points){
        if(!rgbValid(p.red,p.green,p.blue)||int64_t(r.x)+p.dx<0||int64_t(r.y)+p.dy<0||
            lastX+p.dx>=frame.width||lastY+p.dy>=frame.height)return false;
    }return true;
}
inline bool validMultiMatch(const MultiPlan &plan,const MultiMatch &value){
    if(!value.matched)return true;
    const auto &p=value.point;const auto &r=plan.region;
    return plan.step>=1&&plan.step<=MaxFindStep&&r.x>=0&&r.y>=0&&r.width>=1&&r.height>=1&&p.x>=r.x&&p.y>=r.y&&int64_t(p.x)-r.x<r.width&&int64_t(p.y)-r.y<r.height&&
        (p.x-r.x)%plan.step==0&&(p.y-r.y)%plan.step==0;
}
inline bool validFindMatch(const FindPlan &plan,const Match &value){
    if(!value.matched)return true;
    if(plan.step<1||plan.step>MaxFindStep||!toleranceValid(plan.tolerance)||plan.region.x<0||plan.region.y<0)return false;
    const auto &p=value.point;const auto &r=plan.region;const auto &c=plan.color;
    if(p.x<r.x||p.y<r.y||p.x-r.x>=r.width||p.y-r.y>=r.height||!rgbValid(p.red,p.green,p.blue))return false;
    return (p.x-r.x)%plan.step==0&&(p.y-r.y)%plan.step==0&&inTolerance(p.red,c.red,plan.tolerance)&&
        inTolerance(p.green,c.green,plan.tolerance)&&inTolerance(p.blue,c.blue,plan.tolerance);
}
inline bool validPoints(const NativeValue &frame,const std::vector<Point> &points){
    if(!valid(frame)||points.empty()||points.size()>MaxPickPoints)return false;
    for(const auto &point:points)if(point.x<0||point.y<0||point.x>=frame.width||point.y>=frame.height)return false;
    return true;
}
inline bool validColors(const std::vector<Point> &points,const std::vector<Color> &colors){
    if(points.size()!=colors.size())return false;
    for(size_t i=0;i<points.size();++i){const auto &c=colors[i];
        if(c.x!=points[i].x||c.y!=points[i].y||c.red<0||c.red>255||c.green<0||c.green>255||c.blue<0||c.blue>255)return false;
    }return true;
}
struct Driver {
    Platform platform=Platform::None;
    Stop authorize;
    // Set out.id as soon as publication becomes possible, including on failure.
    std::function<Code(uint32_t ttl,NativeValue &out,const Stop &)> capture;
    // Exact immutable owner and single id only: 1 removed, 0 absent, -1 failure.
    std::function<int(uint32_t)> release;
    Stop authorizePick;
    std::function<Code(const NativeValue &,const std::vector<Point> &,std::vector<Color> &,const Stop &)> pick;
    // Rejoin the live native store at the final reply boundary; no pixel access.
    std::function<Code(const NativeValue &,const Stop &)> validatePick;
    Stop authorizeScan;
    std::function<Code(const NativeValue &,const FindPlan &,Match &,const Stop &)> find;
    std::function<Code(const NativeValue &,const ColorsPlan &,bool &,const Stop &)> testColors;
    std::function<Code(const NativeValue &,const MultiPlan &,MultiMatch &,const Stop &)> findMulti;
    Image::DriverPtr image;
    Stop authorizeMatch;
    std::function<Code(const NativeValue &,const Image::Payload &,const ImagePlan &,ImageMatch &,const Stop &)> matchImage;
    std::function<Code(const NativeValue &,const Stop &)> validateMatch;
    Stop authorizeCrop;
    std::function<Code(const NativeValue &,const Region &,Image::Payload &,const Stop &)> cropImage;
    std::function<Code(const NativeValue &,const Stop &)> validateCrop;
    Stop authorizeOCR;
    std::function<Code(const NativeValue &,const OCRPlan &,OCRValue &,const Stop &)> ocr;
    std::function<Code(const NativeValue &,const Stop &)> validateOCR;
    Stop authorizeScreenshot;
    std::function<Code(const NativeValue &,const ScreenshotPlan &,ScreenshotValue &,const Stop &)> encodeScreenshot;
    std::function<Code(const NativeValue &,const Stop &)> validateScreenshot;
    Stop authorizeDescribe;
    std::function<Code(const NativeValue &,TLinkScreenGeometry::Snapshot &,const Stop &)> describeGeometry;
};
using DriverPtr=std::shared_ptr<const Driver>;
struct Endpoint {Platform platform=Platform::None;Stop authorize;std::function<DriverPtr(const std::string &)> makeRun;Stop authorizePick,authorizeScan,authorizeImage,authorizeMatch,authorizeCrop,authorizeOCR,authorizeScreenshot,authorizeDescribe;};
using EndpointPtr=std::shared_ptr<const Endpoint>;
inline std::mutex &endpointMutex(){static std::mutex value;return value;}
inline EndpointPtr &endpointSlot(){static EndpointPtr value;return value;}
inline void installEndpoint(Endpoint endpoint){
    auto value=std::make_shared<const Endpoint>(std::move(endpoint));std::lock_guard<std::mutex> lock(endpointMutex());endpointSlot()=std::move(value);
}
inline EndpointPtr endpointSnapshot(){std::lock_guard<std::mutex> lock(endpointMutex());return endpointSlot();}
inline Platform platformFor(const std::string &platform,const std::string &execution){
    if(execution!="native")return Platform::None;
    return platform=="rootfull"?Platform::Rootfull:platform=="trollstore"?Platform::TrollStore:Platform::None;
}
inline Code availability(const std::string &platform,const std::string &execution,Operation op=Operation::ScreenCapture){
    try{
        const auto endpoint=endpointSnapshot();const auto requested=platformFor(platform,execution);
        if(requested==Platform::None||!endpoint||endpoint->platform!=requested||!endpoint->authorize)return Code::Unsupported;
        if(op==Operation::ImageOpen||op==Operation::ImageClose){
            if(!endpoint->authorizeImage)return Code::Unsupported;
            const Code status=endpoint->authorizeImage();return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(op==Operation::FrameCrop){
            if(!endpoint->authorizeImage||!endpoint->authorizeCrop)return Code::Unsupported;
            Code status=endpoint->authorize();if(status==Code::OK)status=endpoint->authorizeImage();
            if(status==Code::OK)status=endpoint->authorizeCrop();
            return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(op==Operation::ScreenDescribe||op==Operation::FrameGeometry){
            if(!endpoint->authorizeDescribe)return Code::Unsupported;
            Code status=endpoint->authorize();if(status==Code::OK)status=endpoint->authorizeDescribe();
            return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(op==Operation::ScreenScreenshot){
            if(!endpoint->authorizeScreenshot)return Code::Unsupported;
            Code status=endpoint->authorize();if(status==Code::OK)status=endpoint->authorizeScreenshot();
            return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(op==Operation::FrameOCR){
            if(!endpoint->authorizeOCR)return Code::Unsupported;
            Code status=endpoint->authorize();if(status==Code::OK)status=endpoint->authorizeOCR();
            return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(op==Operation::FrameMatchImage){
            if(!endpoint->authorizeImage||!endpoint->authorizeMatch)return Code::Unsupported;
            Code status=endpoint->authorize();if(status==Code::OK)status=endpoint->authorizeImage();
            if(status==Code::OK)status=endpoint->authorizeMatch();
            return endpointSnapshot()==endpoint?status:Code::ContextChanged;
        }
        if(pickOperation(op)&&!endpoint->authorizePick)return Code::Unsupported;
        if(scanOperation(op)&&(!endpoint->authorizePick||!endpoint->authorizeScan))return Code::Unsupported;
        Code status=endpoint->authorize();if(status==Code::OK&&(pickOperation(op)||scanOperation(op)))status=endpoint->authorizePick();
        if(status==Code::OK&&scanOperation(op))status=endpoint->authorizeScan();
        return endpointSnapshot()==endpoint?status:Code::ContextChanged;
    }catch(...){return Code::BackendUnavailable;}
}
inline DriverPtr &boundDriver(){static thread_local DriverPtr value;return value;}
// Bound by the native actor, not by JS. The immutable driver carries the exact run generation.
class DriverScope {
    DriverPtr old_;
public:
    explicit DriverScope(DriverPtr driver):old_(std::move(boundDriver())){boundDriver()=std::move(driver);}
    ~DriverScope(){boundDriver()=std::move(old_);}
    DriverScope(const DriverScope &)=delete;DriverScope &operator=(const DriverScope &)=delete;
};
inline DriverPtr nativeDriver(const std::string &platform,const std::string &execution,const std::string &run){
    try{
        auto requested=platformFor(platform,execution);if(requested==Platform::None||run.empty())return {};
        auto endpoint=endpointSnapshot();if(!endpoint||endpoint->platform!=requested)return {};
        if(auto bound=boundDriver())return bound->platform==requested?bound:DriverPtr{};
        return endpoint->makeRun?endpoint->makeRun(run):DriverPtr{};
    }catch(...){return {};}
}
struct Result {Code code=Code::BackendUnavailable;uint64_t token=0;NativeValue value;uint32_t ttl=0;};
struct CloseResult {Code code=Code::BackendUnavailable;bool already=false;};
struct ColorResult {Code code=Code::BackendUnavailable;std::vector<Color> colors;};
struct ScanResult {Code code=Code::BackendUnavailable;Match value;};
struct MultiResult {Code code=Code::BackendUnavailable;MultiMatch value;};
struct ImageResult {Code code=Code::BackendUnavailable;ImageMatch value;};
struct OCRResult {Code code=Code::BackendUnavailable;OCRValue value;};
struct ScreenshotResult {Code code=Code::BackendUnavailable;ScreenshotValue value;};
constexpr size_t MaxFrameGeometryReplyBytes=2048;
struct GeometryResult {
    Code code=Code::BackendUnavailable;
    NativeValue frame;
    TLinkScreenGeometry::Snapshot snapshot;
};
// Unlike a general display observation, this is the exact immutable G1
// snapshot already carried by an owned frame. No pixel/orientation proof.
inline bool validFrameGeometry(const NativeValue &frame,const TLinkScreenGeometry::Snapshot &value,uint64_t now){
    namespace G=TLinkScreenGeometry;
    if(!valid(frame)||!value.captured||!G::validPixels(value.pixels)||
        value.pixels.width!=frame.width||value.pixels.height!=frame.height||
        value.generation<1||value.generation>MaxToken||now>MaxToken||value.observedMs>now||
        value.uiMappingVerified||value.captureOrientation!=G::Orientation::Unknown||
        value.sample.interfaceOrientation!=G::Orientation::Unknown||
        (value.contextStable&&!value.sample.valid))return false;
    const auto &sample=value.sample;
    if(!sample.valid)return G::equal(sample,G::Sample{}); // absent, not malformed partial values
    return G::validPixels(sample.nativePixels)&&G::validSize(sample.ui)&&G::validSize(sample.fixed)&&
        G::validScale(sample.scale)&&G::validScale(sample.nativeScale);
}
inline bool sameFrameGeometry(const GeometryResult &a,const GeometryResult &b){
    namespace G=TLinkScreenGeometry;
    const auto &x=a.snapshot,&y=b.snapshot;
    return a.frame.id==b.frame.id&&a.frame.width==b.frame.width&&a.frame.height==b.frame.height&&a.frame.format==b.frame.format&&
        x.captured==y.captured&&G::equal(x.pixels,y.pixels)&&x.generation==y.generation&&x.observedMs==y.observedMs&&
        x.contextStable==y.contextStable&&x.uiMappingVerified==y.uiMappingVerified&&x.captureOrientation==y.captureOrientation&&
        G::equal(x.sample,y.sample);
}
class Run {
    struct Entry {uint64_t token=0,created=0,expires=0;NativeValue value;};
    std::array<Entry,MaxFrames> items_{};
    DriverPtr driver_;std::weak_ptr<Image::Run> images_;uint64_t issued_=0;const uint64_t epoch_=nextEpoch();
    const std::thread::id owner_=std::this_thread::get_id();bool active_=true;
    bool owned()const{return owner_==std::this_thread::get_id();}
    int retire(Entry &entry)noexcept{
        int removed=0;
        if(entry.value.id){
            try{removed=driver_&&driver_->release?driver_->release(entry.value.id):-1;}catch(...){removed=-1;}
            if(removed<0||removed>1)return -1;
        }
        entry=Entry{};return removed;
    }
    Code check(const Stop &stop){
        if(!active_||!stop)return Code::Cancelled;
        Code code=stop();if(code!=Code::OK)return code;
        if(!driver_||!driver_->authorize||!driver_->capture||!driver_->release)return Code::Unsupported;
        code=driver_->authorize();return code==Code::OK?stop():code;
    }
    Code checkPick(const Stop &stop){
        Code code=check(stop);if(code!=Code::OK)return code;
        if(!driver_->authorizePick||!driver_->pick||!driver_->validatePick)return Code::Unsupported;
        code=driver_->authorizePick();return code==Code::OK?stop():code;
    }
    Code checkScan(Operation op,const Stop &stop){
        Code code=checkPick(stop);if(code!=Code::OK)return code;
        if(!scanOperation(op)||!driver_->authorizeScan||
            (op==Operation::FrameFindColor?!bool(driver_->find):op==Operation::FrameFindMultiColor?!bool(driver_->findMulti):!bool(driver_->testColors)))return Code::Unsupported;
        code=driver_->authorizeScan();return code==Code::OK?stop():code;
    }
    Code checkMatch(const Stop &stop){
        if(!active_||!stop)return Code::Cancelled;
        const auto driver=driver_;
        if(!driver||!driver->authorize||!driver->capture||!driver->release||!driver->authorizeMatch||!driver->matchImage||!driver->validateMatch)return Code::Unsupported;
        Code code=stop();if(code!=Code::OK)return code;if(!active_)return Code::Cancelled;
        code=driver->authorize();if(code!=Code::OK)return code;if(!active_)return Code::Cancelled;
        code=driver->authorizeMatch();if(code==Code::OK)code=stop();return active_?code:Code::Cancelled;
    }
    Code checkDescribe(const Stop &stop){
        Code code=check(stop);if(code!=Code::OK)return code;
        if(!active_||!driver_)return Code::Cancelled;
        if(!driver_->authorizeDescribe||!driver_->describeGeometry)return Code::Unsupported;
        code=driver_->authorizeDescribe();if(code==Code::OK)code=stop();return active_?code:Code::Cancelled;
    }
    Code checkScreenshot(const Stop &stop){
        Code code=check(stop);if(code!=Code::OK)return code;
        if(!active_||!driver_)return Code::Cancelled;
        if(!driver_->authorizeScreenshot||!driver_->encodeScreenshot||!driver_->validateScreenshot)return Code::Unsupported;
        code=driver_->authorizeScreenshot();if(code==Code::OK)code=stop();return active_?code:Code::Cancelled;
    }
    Code checkOCR(const Stop &stop){
        Code code=check(stop);if(code!=Code::OK)return code;
        if(!active_||!driver_)return Code::Cancelled;
        if(!driver_->authorizeOCR||!driver_->ocr||!driver_->validateOCR)return Code::Unsupported;
        code=driver_->authorizeOCR();if(code==Code::OK)code=stop();return active_?code:Code::Cancelled;
    }
    Code checkCrop(const Stop &stop){
        if(!active_||!stop)return Code::Cancelled;
        const auto driver=driver_;
        if(!driver||!driver->authorize||!driver->capture||!driver->release||!driver->authorizeCrop||!driver->cropImage||!driver->validateCrop)return Code::Unsupported;
        Code code=stop();if(code!=Code::OK)return code;if(!active_)return Code::Cancelled;
        code=driver->authorize();if(code!=Code::OK)return code;if(!active_)return Code::Cancelled;
        code=driver->authorizeCrop();if(code==Code::OK)code=stop();return active_?code:Code::Cancelled;
    }
    bool issued(uint64_t token)const{return epoch_&&(token>>29)==epoch_&&(token&SequenceMask)&&(token&SequenceMask)<=issued_;}
    Code localPick(uint64_t token,const Clock &clock,NativeValue *value=nullptr)const{
        if(!issued(token))return Code::OwnerMismatch;
        if(!clock)return Code::BackendUnavailable;
        for(const auto &entry:items_)if(entry.token==token){
            const auto now=clock();if(now<entry.created||now>MaxToken)return Code::BackendUnavailable;
            if(now>=entry.expires)return Code::Expired;
            if(value){*value=entry.value;}
            return Code::OK;
        }
        return Code::Expired;
    }
public:
    explicit Run(DriverPtr driver,const std::shared_ptr<Image::Run> &images={}):driver_(std::move(driver)),images_(images){}
    Run(const Run &)=delete;Run &operator=(const Run &)=delete;
    ~Run(){closeAll();}
    void closeAll()noexcept{
        if(!owned())return;
        active_=false;for(auto &entry:items_)if(entry.token)retire(entry);
        driver_.reset();images_.reset(); // Do not retain a native actor through late JS closures.
    }
    Result capture(uint32_t ttl,const Stop &stop,const Clock &clock=App::nowMs){
        Result result;
        if(!owned()){result.code=Code::OwnerMismatch;return result;}
        if(ttl<1||ttl>MaxTTL||!clock){result.code=Code::InvalidArgument;return result;}
        Entry *pending=nullptr;
        try{
            result.code=check(stop);if(result.code!=Code::OK)return result;
            const uint64_t start=clock();if(start>MaxToken-MaxTTL){result.code=Code::BackendUnavailable;return result;}
            for(auto &entry:items_)if(entry.token&&start>=entry.expires)retire(entry);
            for(auto &entry:items_)if(!entry.token){pending=&entry;break;}
            if(!pending||!epoch_||issued_==SequenceMask){result.code=Code::Busy;return result;}
            pending->token=(epoch_<<29)|++issued_;pending->created=start;pending->expires=start+ttl;
            result.code=driver_->capture(ttl,pending->value,stop);
            if(result.code==Code::OK)result.code=check(stop);
            if(result.code==Code::OK){
                const uint64_t end=clock();
                if(end<start||end>MaxToken||!valid(pending->value))result.code=Code::BackendUnavailable;
                else if(end>=pending->expires)result.code=Code::Timeout;
            }
            if(result.code==Code::OK){
                result.token=pending->token;result.value=pending->value;result.ttl=ttl;return result;
            }
        }catch(...){result.code=Code::BackendUnavailable;}
        if(pending&&pending->token)retire(*pending);
        return result;
    }
    Code admitPublication(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            const auto code=check(stop);if(code!=Code::OK)return code;
            if(!clock)return Code::BackendUnavailable;
            for(const auto &entry:items_)if(entry.token==token)return clock()<entry.expires?Code::OK:Code::Timeout;
            return Code::OwnerMismatch;
        }catch(...){return Code::BackendUnavailable;}
    }
    ColorResult pick(uint64_t token,const std::vector<Point> &points,const Stop &stop,const Clock &clock=App::nowMs){
        ColorResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkPick(stop);if(result.code!=Code::OK)return result;
            NativeValue expected;result.code=localPick(token,clock,&expected);if(result.code!=Code::OK)return result;
            if(!validPoints(expected,points)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            std::vector<Color> colors;result.code=driver_->pick(expected,points,colors,check);
            if(result.code!=Code::OK)return result;
            if(!validColors(points,colors)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitPickPublication(token,stop,clock);if(result.code==Code::OK)result.colors=std::move(colors);
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitPickPublication(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkPick(stop);if(code!=Code::OK)return code;
            NativeValue expected;code=localPick(token,clock,&expected);if(code!=Code::OK)return code;
            const Stop check=[&]{const auto state=stop();return state==Code::OK?localPick(token,clock):state;};
            // Provider performs the last stop/authority checks and then rejoins its live store.
            // Do not invoke another arbitrary callback after that native identity check.
            code=driver_->validatePick(expected,check);return code==Code::OK?localPick(token,clock):code;
        }catch(...){return Code::BackendUnavailable;}
    }
    ScanResult findColor(uint64_t token,const FindPlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        ScanResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkScan(Operation::FrameFindColor,stop);if(result.code!=Code::OK)return result;
            NativeValue expected;result.code=localPick(token,clock,&expected);if(result.code!=Code::OK)return result;
            if(!validFindPlan(expected,plan)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            Match found;result.code=driver_->find(expected,plan,found,check);if(result.code!=Code::OK)return result;
            if(!validFindMatch(plan,found)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitScanPublication(Operation::FrameFindColor,token,stop,clock);
            if(result.code==Code::OK){if(found.matched)result.value=found;}
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    ScanResult isColors(uint64_t token,const ColorsPlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        ScanResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkScan(Operation::FrameIsColors,stop);if(result.code!=Code::OK)return result;
            NativeValue expected;result.code=localPick(token,clock,&expected);if(result.code!=Code::OK)return result;
            if(!validColorsPlan(expected,plan)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            bool matched=false;result.code=driver_->testColors(expected,plan,matched,check);if(result.code!=Code::OK)return result;
            result.code=admitScanPublication(Operation::FrameIsColors,token,stop,clock);
            if(result.code==Code::OK)result.value.matched=matched;
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    MultiResult findMultiColor(uint64_t token,const MultiPlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        MultiResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkScan(Operation::FrameFindMultiColor,stop);if(result.code!=Code::OK)return result;
            NativeValue expected;result.code=localPick(token,clock,&expected);if(result.code!=Code::OK)return result;
            if(!validMultiPlan(expected,plan)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            MultiMatch found;result.code=driver_->findMulti(expected,plan,found,check);if(result.code!=Code::OK)return result;
            if(!validMultiMatch(plan,found)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitScanPublication(Operation::FrameFindMultiColor,token,stop,clock);
            if(result.code==Code::OK&&found.matched)result.value=found;
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitScanPublication(Operation op,uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkScan(op,stop);if(code!=Code::OK)return code;
            // Same last native live-store admission as S3f, after scan authority/stop.
            return admitPickPublication(token,stop,clock);
        }catch(...){return Code::BackendUnavailable;}
    }
    Code admitDescribe(const Stop &stop){
        if(!owned())return Code::OwnerMismatch;
        try{return checkDescribe(stop);}catch(...){return Code::BackendUnavailable;}
    }
    Code storedGeometry(uint64_t token,TLinkScreenGeometry::Snapshot &out,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkDescribe(stop);if(code!=Code::OK)return code;
            NativeValue frame;code=localPick(token,clock,&frame);if(code!=Code::OK)return code;
            const Stop local=[&]{const auto state=stop();return state==Code::OK?localPick(token,clock):state;};
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            TLinkScreenGeometry::Snapshot pending;
            // Adapter internally checks authority and rejoins the exact live store after reading the snapshot.
            code=driver->describeGeometry(frame,pending,local);if(code!=Code::OK)return code;
            code=localPick(token,clock);if(code==Code::OK)out=pending;return code;
        }catch(...){return Code::BackendUnavailable;}
    }
    GeometryResult geometry(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        GeometryResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            TLinkScreenGeometry::Snapshot pending;
            Code code=storedGeometry(token,pending,stop,clock);
            if(code!=Code::OK){result.code=code;return result;}
            // storedGeometry already rejoined the native owner/store. Only
            // local immutable metadata and the pure monotonic TTL remain.
            NativeValue frame;const uint64_t now=clock();
            code=localPick(token,[now]{return now;},&frame);
            if(code!=Code::OK){result.code=code;return result;}
            if(!validFrameGeometry(frame,pending,now))return result;
            result.code=Code::OK;result.frame=frame;result.snapshot=pending;
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitGeometryPublication(uint64_t token,const GeometryResult &value,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        if(value.code!=Code::OK)return Code::InvalidArgument;
        // Fresh exact store join after boxing/serialization, never recapture.
        const auto current=geometry(token,stop,clock);
        if(current.code!=Code::OK)return current.code;
        return sameFrameGeometry(value,current)?Code::OK:Code::ContextChanged;
    }
    Code admitScreenshotProbe(const ScreenshotPlan &plan,const Stop &stop){
        if(!owned())return Code::OwnerMismatch;
        try{if(!validScreenshotProbePlan(plan))return Code::InvalidArgument;return checkScreenshot(stop);}
        catch(...){return Code::BackendUnavailable;}
    }
    ScreenshotResult encodeScreenshot(uint64_t token,const ScreenshotPlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        ScreenshotResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkScreenshot(stop);if(result.code!=Code::OK)return result;
            NativeValue frame;result.code=localPick(token,clock,&frame);if(result.code!=Code::OK)return result;
            Region region;if(!resolveScreenshotRegion(frame,plan,region)){result.code=Code::InvalidArgument;return result;}
            const auto driver=driver_;if(!driver){result.code=Code::Cancelled;return result;}
            const Stop local=[&]{const auto code=stop();return code==Code::OK?localPick(token,clock):code;};
            ScreenshotValue pending;result.code=driver->encodeScreenshot(frame,plan,pending,local);if(result.code!=Code::OK)return result;
            if(pending.bytes.size()>MaxScreenshotBytes){result.code=Code::OutputLimit;return result;}
            if(!validScreenshotValue(frame,plan,pending)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitScreenshotPublication(token,stop,clock);if(result.code==Code::OK)result.value=std::move(pending);
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitScreenshotPublication(uint64_t token,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkScreenshot(stop);if(code!=Code::OK)return code;
            NativeValue frame;code=localPick(token,clock,&frame);if(code!=Code::OK)return code;
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            const Stop local=[&]{const auto state=stop();return state==Code::OK?localPick(token,clock):state;};
            code=driver->validateScreenshot(frame,local);return code==Code::OK?local():code;
        }catch(...){return Code::BackendUnavailable;}
    }
    // Provider and pre-capture geometry admission; no native image acquisition.
    Code admitOCRProbe(const OCRPlan &plan,const Stop &stop){
        if(!owned())return Code::OwnerMismatch;
        try{
            if(!validOCRProbePlan(plan))return Code::InvalidArgument;
            return checkOCR(stop);
        }catch(...){return Code::BackendUnavailable;}
    }
    // Owner-thread lease deadline, used to cap the native worker's inherited budget.
    Code ocrDeadline(uint64_t token,uint64_t &deadlineNs,const Clock &clock=App::nowMs)const{
        if(!owned())return Code::OwnerMismatch;
        if(!active_)return Code::Cancelled;
        try{
            const Code code=localPick(token,clock);if(code!=Code::OK)return code;
            for(const auto &entry:items_){
                if(entry.token==token){
                    if(entry.expires>uint64_t(INT64_MAX)/1000000)return Code::BackendUnavailable;
                    deadlineNs=entry.expires*1000000;
                    return Code::OK;
                }
            }
            return Code::Expired;
        }catch(...){return Code::BackendUnavailable;}
    }
    OCRResult ocr(uint64_t frameToken,const OCRPlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        OCRResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            result.code=checkOCR(stop);if(result.code!=Code::OK)return result;
            NativeValue frame;result.code=localPick(frameToken,clock,&frame);if(result.code!=Code::OK)return result;
            if(!validOCRPlan(frame,plan)){result.code=Code::InvalidArgument;return result;}
            // Native adapters must not invoke this owner-thread callback on their OCR worker.
            const Stop local=[&]{const auto code=stop();return code==Code::OK?localPick(frameToken,clock):code;};
            const auto driver=driver_;if(!driver){result.code=Code::Cancelled;return result;}
            OCRValue pending;result.code=driver->ocr(frame,plan,pending,local);if(result.code!=Code::OK)return result;
            if(pending.text.size()>MaxOCRTextBytes){result.code=Code::OutputLimit;return result;}
            if(!validOCRValue(pending)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitOCRPublication(frameToken,stop,clock);if(result.code==Code::OK)result.value=std::move(pending);
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitOCRPublication(uint64_t frameToken,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            Code code=checkOCR(stop);if(code!=Code::OK)return code;
            NativeValue frame;code=localPick(frameToken,clock,&frame);if(code!=Code::OK)return code;
            const Stop local=[&]{const auto state=stop();return state==Code::OK?localPick(frameToken,clock):state;};
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            code=driver->validateOCR(frame,local);return code==Code::OK?local():code;
        }catch(...){return Code::BackendUnavailable;}
    }
    Image::Result crop(uint64_t frameToken,const Region &region,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return {Code::OwnerMismatch};
        try{
            const auto images=images_.lock();if(!images)return {Code::Unsupported};
            Code code=checkCrop(stop);if(code!=Code::OK)return {code};
            NativeValue frame;code=localPick(frameToken,clock,&frame);if(code!=Code::OK)return {code};
            if(!validCrop(frame,region))return {Code::InvalidArgument};
            const auto driver=driver_;if(!driver)return {Code::Cancelled};
            const Stop local=[&]{const auto state=stop();return state==Code::OK?localPick(frameToken,clock):state;};
            const auto result=images->open([&](const Image::Driver &,Image::Payload &pending,const Image::Stop &imageCheck){
                Code state=imageCheck();if(state!=Code::OK)return state;
                state=driver->cropImage(frame,region,pending,local);if(state!=Code::OK)return state;
                if(!validCropPayload(frame,region,pending))return Code::BackendUnavailable;
                return local();
            },local,Image::Origin::Crop,frameToken);
            if(result.code!=Code::OK)return result;
            struct Guard{Image::Run &images;uint64_t token;bool keep=false;~Guard(){if(!keep)images.close(token);}} guard{*images,result.token,false};
            Image::Lease lease;code=images->acquire(result.token,lease,local);if(code!=Code::OK)return {code};
            code=admitCropPublication(frameToken,lease,stop,clock);if(code!=Code::OK)return {code};
            guard.keep=true;return result;
        }catch(...){return {Code::BackendUnavailable};}
    }
    Code admitCropPublication(uint64_t frameToken,const Image::Lease &image,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            const auto images=images_.lock();if(!images)return Code::Unsupported;
            if(image.origin!=Image::Origin::Crop||image.originFrame!=frameToken)return Code::OwnerMismatch;
            Code code=checkCrop(stop);if(code!=Code::OK)return code;
            code=images->admitLease(image,stop);if(code!=Code::OK)return code;
            NativeValue frame;code=localPick(frameToken,clock,&frame);if(code!=Code::OK)return code;
            const Stop check=[&]{
                Code state=stop();if(state==Code::OK)state=localPick(frameToken,clock);
                return state==Code::OK?images->localLease(image):state;
            };
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            code=driver->validateCrop(frame,check);if(code!=Code::OK)return code;
            code=localPick(frameToken,clock);return code==Code::OK?images->localLease(image):code;
        }catch(...){return Code::BackendUnavailable;}
    }
    Code admitImageProbe(const Image::Lease &image,const ImagePlan &plan,const Stop &stop){
        if(!owned())return Code::OwnerMismatch;
        try{
            const auto images=images_.lock();if(!images)return Code::Unsupported;
            Code code=checkMatch(stop);if(code!=Code::OK)return code;
            code=images->admitLease(image,stop);if(code!=Code::OK)return code;
            return validImageProbePlan(image.value,plan)?Code::OK:Code::InvalidArgument;
        }catch(...){return Code::BackendUnavailable;}
    }
    ImageResult matchImage(uint64_t frameToken,const Image::Lease &image,const ImagePlan &plan,const Stop &stop,const Clock &clock=App::nowMs){
        ImageResult result;if(!owned()){result.code=Code::OwnerMismatch;return result;}
        try{
            const auto images=images_.lock();if(!images){result.code=Code::Unsupported;return result;}
            result.code=checkMatch(stop);if(result.code!=Code::OK)return result;
            result.code=images->admitLease(image,stop);if(result.code!=Code::OK)return result;
            NativeValue frame;result.code=localPick(frameToken,clock,&frame);if(result.code!=Code::OK)return result;
            if(!validImagePlan(frame,image.value,plan)){result.code=Code::InvalidArgument;return result;}
            const Stop check=[&]{
                Code code=stop();if(code==Code::OK)code=localPick(frameToken,clock);
                return code==Code::OK?images->localLease(image):code;
            };
            const auto driver=driver_;if(!driver){result.code=Code::Cancelled;return result;}
            ImageMatch pending;result.code=driver->matchImage(frame,image.value,plan,pending,check);if(result.code!=Code::OK)return result;
            if(!validImageMatch(image.value,plan,pending)){result.code=Code::BackendUnavailable;return result;}
            result.code=admitMatchPublication(frameToken,image,stop,clock);if(result.code==Code::OK)result.value=pending;
        }catch(...){result.code=Code::BackendUnavailable;}
        return result;
    }
    Code admitMatchPublication(uint64_t frameToken,const Image::Lease &image,const Stop &stop,const Clock &clock=App::nowMs){
        if(!owned())return Code::OwnerMismatch;
        try{
            const auto images=images_.lock();if(!images)return Code::Unsupported;
            Code code=checkMatch(stop);if(code!=Code::OK)return code;
            code=images->admitLease(image,stop);if(code!=Code::OK)return code;
            NativeValue frame;code=localPick(frameToken,clock,&frame);if(code!=Code::OK)return code;
            const Stop check=[&]{
                Code state=stop();if(state==Code::OK)state=localPick(frameToken,clock);
                return state==Code::OK?images->localLease(image):state;
            };
            // Last native map/generation join, then only local lease checks.
            const auto driver=driver_;if(!driver)return Code::Cancelled;
            code=driver->validateMatch(frame,check);if(code!=Code::OK)return code;
            code=localPick(frameToken,clock);return code==Code::OK?images->localLease(image):code;
        }catch(...){return Code::BackendUnavailable;}
    }
    CloseResult close(uint64_t token)noexcept{
        CloseResult result;
        if(!owned()){result.code=Code::OwnerMismatch;return result;}
        if(!issued(token)){result.code=Code::OwnerMismatch;return result;}
        for(auto &entry:items_)if(entry.token==token){
            const int removed=retire(entry);if(removed<0)return result;
            result.code=Code::OK;result.already=removed==0;return result;
        }
        result.code=Code::OK;result.already=true;return result;
    }
};
}}
