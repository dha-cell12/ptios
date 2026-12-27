#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#include "../shared/TLinkBitmapResources.h"
#include "../shared/TLinkNativeDispatch.h"
#include "../shared/TLinkModernImagePolicy.h"
#include "../shared/TLinkNativeFramePick.h"
#include "../shared/TLinkNativeFrameImage.h"
#include "../shared/TLinkNativeFrameSearch.h"
#include "../shared/TLinkNativeFrameColors.h"
#include "../shared/TLinkNativeFrameMulti.h"
#include <cassert>
#include <cstdio>
#include <unordered_map>
#include "modern-image-fixture.h"
#include "../pccontrol/TesseractOCRTask.h"
using namespace std;
#include "ModernPayload.inc"
using ZXPointColor=TLinkColorPoint;
static TLinkImageComputeGate gImageCompute;
static const uint64_t kDefaultFrameTtlMs=1000;
static const size_t kMaxImageObjects=64;
static unordered_map<uint32_t,ZXFrameRef> gFrameStore;
static unordered_map<uint32_t,ZXImageRef> gImageStore;
static uint64_t zx_nowMs(){return TLinkImageNowMs();}
static dispatch_queue_t zx_imageQueue(){static dispatch_queue_t q=dispatch_queue_create("fixture.image",DISPATCH_QUEUE_SERIAL);return q;}
static void zx_cleanupFramesLocked(uint64_t){}
static bool zx_rearmFrameExpiryLocked(){return true;}
static bool eraseOnSnapshot=false;static shared_ptr<TLinkNativeCancellation> cancelOnSnapshot;
static ZXFrameRef zx_snapshotFrame(uint32_t id){auto it=gFrameStore.find(id);ZXFrameRef snapshot=it==gFrameStore.end()?ZXFrameRef():it->second;if(eraseOnSnapshot)gFrameStore.erase(id);if(cancelOnSnapshot)cancelOnSnapshot->cancel();return snapshot;}
#include "FrameColorHelpers.inc"
static const size_t kMaxImagePixels=16*1024*1024;
static TLinkImageMemory sdkImageMemory(96*1024*1024,64*1024*1024,128*1024*1024);
static std::shared_ptr<TLinkImageCharge> zx_reservePayload(TLinkImageKind kind,size_t bytes){return sdkImageMemory.reserve(kind,bytes);}
#include "SDKImageBGRAUnderTest.inc"
static unsigned captures=0;
@interface Screen:NSObject
+(CGImageRef)createScreenShotCGImageRef CF_RETURNS_RETAINED;
@end
@implementation Screen
+(CGImageRef)createScreenShotCGImageRef{
    ++captures;NSData *pixels=[NSMutableData dataWithLength:256];
    CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)pixels);assert(provider);
    CGColorSpaceRef space=CGColorSpaceCreateDeviceRGB();assert(space);
    CGImageRef image=CGImageCreate(8,8,8,32,32,space,(CGBitmapInfo)kCGImageAlphaPremultipliedLast,provider,NULL,false,kCGRenderingIntentDefault);
    CGColorSpaceRelease(space);CGDataProviderRelease(provider);assert(image);return image;
}
@end
static cv::Mat zx_cvMatGrayFromCGImage(CGImageRef image,NSError **){return Mat(int(CGImageGetWidth(image)),int(CGImageGetHeight(image)));}
#include "ModernSadUnderTest.inc"
#include "ModernScaleUnderTest.inc"
static bool freezeColorClock=false;static uint64_t colorClock=100000;
static uint64_t FixtureFrameColorNow(){return freezeColorClock?colorClock:zx_nowMs();}
static double FixtureFrameColorSeconds(){return freezeColorClock?1.0:TLinkImageNowSeconds();}
#define zx_nowMs FixtureFrameColorNow
#define TLinkImageNowSeconds FixtureFrameColorSeconds
#include "ModernFindFrame.inc"
#undef TLinkImageNowSeconds
#undef zx_nowMs
#include "ModernBatch.inc"
#include "ModernFindFresh.inc"
// Controlled CV/OCR engine double; the exact SDK owner/TTL adapter is compiled below.
static unsigned sdkOCRCopies=0;static bool sdkOCRBusy=false;
bool zx_copyFrameGrayRegionForOCR(uint32_t frameId,int,int,int w,int h,NSString *,uint64_t,cv::Mat &gray,uint64_t *age,NSError **error,int){
    if(sdkOCRBusy){if(error)*error=zx_frameError(@"1;;image_compute_busy\r\n");return false;}
    if(!gFrameStore.count(frameId))return false;
    ++sdkOCRCopies;gray=cv::Mat(w,h);if(age)*age=1;return true;
}
bool TLinkSDKFrameOCRAvailable(){return true;}
bool recognizeSDKFrameWithTesseract(const TLinkNativeFrameOCRRequest &,const TLinkSDKFrameOCRCopy &copy,TLinkNativeFrameOCRValue &value,NSError **error){
    cv::Mat gray;uint64_t age=0;if(!copy(gray,&age,error))return false;
    assert(!gray.empty()&&age==1);value.text=@"fixture OCR";value.confidence=83;return true;
}
#define zx_nowMs FixtureFrameColorNow
#define TLinkImageNowSeconds FixtureFrameColorSeconds
#include "FrameColorUnderTest.inc"
#include "../pccontrol/TLinkSDKFrameReadRoot.inc"
#undef TLinkImageNowSeconds
#undef zx_nowMs
#include "../pccontrol/TLinkSDKImageRoot.inc"
static NSString *color(NSString *wire,NSError **error){return handleColorInFrameTaskFromRawData((UInt8 *)wire.UTF8String,error);}
static NSString *batch(NSString *wire,NSError **error){return handleFrameBatchTaskFromRawData((UInt8 *)wire.UTF8String,error);}
static NSString *find(NSString *wire,NSError **error){return handleFindImageTaskFromRawData((UInt8 *)wire.UTF8String,error);}
static NSString *findFrame(NSString *wire,NSError **error){return handleFindImageInFrameTaskFromRawData((UInt8 *)wire.UTF8String,error);}
static void sdkFramePickCases(const shared_ptr<ZXFrameObject> &frame){
    namespace SDKFrame=TLinkJSSDK::Frame;
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;frame->frameId=1;
    TLinkNativeFrameCaptureRequest owner;owner.sessionId="sdk-test";owner.runId="run-1";owner.runtime="sdk-v2-rootnative";
    frame->ownerSessionId=owner.sessionId;frame->ownerRunId=owner.runId;frame->ownerRuntime=owner.runtime;
    SDKFrame::NativeValue expected;expected.id=1;expected.width=8;expected.height=8;expected.format=SDKFrame::Format::BGRA;
    const unsigned before=captures;const SDKFrame::Stop stop=[]{return SDKFrame::Code::OK;};
    std::vector<SDKFrame::Point> points={{2,3},{1,1},{2,3}};std::vector<SDKFrame::Color> result;
    assert(readSDKOwnedRootFramePixels(owner,expected,points,result,stop)==SDKFrame::Code::OK&&result.size()==3);
    assert(result[0].red==5&&result[0].green==3&&result[0].blue==2&&result[1].red==2&&result[2].red==5);
    assert(validateSDKOwnedRootFrame(owner,expected,stop)==SDKFrame::Code::OK);
    eraseOnSnapshot=true;assert(validateSDKOwnedRootFrame(owner,expected,stop)==SDKFrame::Code::Expired);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto foreign=owner;foreign.runId="other";std::vector<SDKFrame::Color> withheld;
    // Real G1 capture metadata provider: exact immutable snapshot, no live observation.
    {namespace Geometry=TLinkScreenGeometry;
        const auto originalGeometry=frame->geometry;
        Geometry::Snapshot beforeGeometry,afterGeometry;beforeGeometry.sample.valid=true;
        beforeGeometry.sample.ui={4,4};beforeGeometry.sample.fixed={4,4};beforeGeometry.sample.nativePixels={8,8};
        beforeGeometry.sample.scale=2;beforeGeometry.sample.nativeScale=2;beforeGeometry.sample.interfaceOrientation=Geometry::Orientation::Portrait;
        beforeGeometry.generation=11;beforeGeometry.observedMs=colorClock-20;afterGeometry=beforeGeometry;afterGeometry.observedMs=colorClock-10;
        frame->geometry=Geometry::captured(beforeGeometry,afterGeometry,{8,8});
        Geometry::Snapshot described;
        {TLinkImageWork a(gImageCompute),b(gImageCompute);assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,stop)==SDKFrame::Code::OK);}
        assert(described.captured&&described.contextStable&&!described.uiMappingVerified&&described.captureOrientation==Geometry::Orientation::Unknown&&
            Geometry::equal(described.sample,beforeGeometry.sample)&&Geometry::equal(described.pixels,{8,8})&&described.generation==11&&described.observedMs==colorClock-20);
        afterGeometry.generation=12;frame->geometry=Geometry::captured(beforeGeometry,afterGeometry,{8,8});
        assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,stop)==SDKFrame::Code::OK&&described.captured&&!described.contextStable&&!described.uiMappingVerified);
        frame->geometry.pixels.width=7;assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,stop)==SDKFrame::Code::BackendUnavailable&&described.pixels.width==8);
        frame->geometry=Geometry::captured(beforeGeometry,afterGeometry,{8,8});
        assert(describeSDKOwnedRootFrameGeometry(foreign,expected,described,stop)==SDKFrame::Code::OwnerMismatch);
        eraseOnSnapshot=true;assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,stop)==SDKFrame::Code::Expired);eraseOnSnapshot=false;gFrameStore[1]=frame;
        frame->expiresAtMs=colorClock;assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,stop)==SDKFrame::Code::Expired);frame->expiresAtMs=colorClock+5000;
        const SDKFrame::Stop cancelled=[] {return SDKFrame::Code::Cancelled;};assert(describeSDKOwnedRootFrameGeometry(owner,expected,described,cancelled)==SDKFrame::Code::Cancelled);
        // Store metadata accepts a valid capture beyond the separate color-scan ceiling.
        auto large=expected;large.width=4096;large.height=3072;frame->width=large.width;frame->height=large.height;
        frame->geometry=Geometry::captured(beforeGeometry,afterGeometry,{4096,3072});
        assert(describeSDKOwnedRootFrameGeometry(owner,large,described,stop)==SDKFrame::Code::OK&&described.pixels.width==4096);
        frame->width=expected.width;frame->height=expected.height;frame->geometry=originalGeometry;assert(captures==before);
    }
    assert(readSDKOwnedRootFramePixels(foreign,expected,points,withheld,stop)==SDKFrame::Code::OwnerMismatch&&withheld.empty());
    assert(readSDKOwnedRootFramePixels(owner,expected,{{0,0},{8,0}},withheld,stop)==SDKFrame::Code::InvalidArgument&&withheld.empty());
    frame->expiresAtMs=colorClock;assert(validateSDKOwnedRootFrame(owner,expected,stop)==SDKFrame::Code::Expired);frame->expiresAtMs=colorClock+5000;
    frame->bgra.resize(319);assert(readSDKOwnedRootFramePixels(owner,expected,points,withheld,stop)==SDKFrame::Code::BackendUnavailable);frame->bgra.resize(320);
    {TLinkImageWork a(gImageCompute),b(gImageCompute);assert(readSDKOwnedRootFramePixels(owner,expected,points,withheld,stop)==SDKFrame::Code::Busy);}
    eraseOnSnapshot=true;assert(readSDKOwnedRootFramePixels(owner,expected,points,withheld,stop)==SDKFrame::Code::Expired&&withheld.empty());eraseOnSnapshot=false;gFrameStore[1]=frame;
    SDKFrame::FindPlan search;search.region={1,1,5,5};search.color={4,2,2};search.tolerance=1;search.step=2;SDKFrame::Match found;
    assert(findSDKOwnedRootFrameColor(owner,expected,search,found,stop)==SDKFrame::Code::OK&&found.matched&&found.point.x==3&&found.point.y==1);
    SDKFrame::ColorsPlan selected;selected.points={{3,1,4,1,3},{1,3,4,3,1}};bool same=false;
    assert(testSDKOwnedRootFrameColors(owner,expected,selected,same,stop)==SDKFrame::Code::OK&&same);
    selected.points[0].red=255;assert(testSDKOwnedRootFrameColors(owner,expected,selected,same,stop)==SDKFrame::Code::OK&&!same);
    selected.points.back().x=8;same=true;assert(testSDKOwnedRootFrameColors(owner,expected,selected,same,stop)==SDKFrame::Code::InvalidArgument&&same);
    search.color={255,0,255};search.tolerance=0;assert(findSDKOwnedRootFrameColor(owner,expected,search,found,stop)==SDKFrame::Code::OK&&!found.matched);
    search.color={4,2,2};search.tolerance=1;eraseOnSnapshot=true;assert(findSDKOwnedRootFrameColor(owner,expected,search,found,stop)==SDKFrame::Code::Expired&&!found.matched);eraseOnSnapshot=false;gFrameStore[1]=frame;
    assert(captures==before);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    // The same actual Root owner/snapshot boundary feeds the shared multi kernel.
    freezeColorClock=true;frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;
    SDKFrame::MultiPlan multi;multi.region={2,2,3,3};multi.points={{0,0,4,2,2},{-1,1,4,3,1}};SDKFrame::MultiMatch anchor;
    assert(findSDKOwnedRootFrameMultiColor(owner,expected,multi,anchor,stop)==SDKFrame::Code::OK&&anchor.matched&&anchor.point.x==2&&anchor.point.y==2);
    multi.points[1].red=255;assert(findSDKOwnedRootFrameMultiColor(owner,expected,multi,anchor,stop)==SDKFrame::Code::OK&&!anchor.matched);
    multi.points[1].dx=-3;assert(findSDKOwnedRootFrameMultiColor(owner,expected,multi,anchor,stop)==SDKFrame::Code::InvalidArgument);
    assert(captures==before);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    // S3k actual ImageIO decoder, production BGRA rasterizer and retained frame matcher.
    {
        NSData *png=[[NSData alloc] initWithBase64EncodedString:@"iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFElEQVR4nGP4z8DAAMIM/////w8AH+4F+7C4l8kAAAAASUVORK5CYII=" options:0];
        TLinkJSSDK::Image::Payload image;
        assert(decodeSDKOwnedRootImage(static_cast<const uint8_t *>(png.bytes),png.length,TLinkJSSDK::Image::Encoding::PNG,image,stop)==SDKFrame::Code::OK);
        assert(image.width==2&&image.height==2&&image.stride==8&&image.length==16&&image.format==TLinkJSSDK::Image::Format::BGRA);
        assert(sdkImageMemory.stats().images==16);
        bool sawRed=false,sawGreen=false,sawBlue=false,sawWhite=false;
        for(size_t p=0;p<image.length;p+=4){
            const auto *c=image.bytes+p;assert(c[3]==255);
            sawRed|=c[2]==255&&c[1]==0&&c[0]==0;sawGreen|=c[2]==0&&c[1]==255&&c[0]==0;
            sawBlue|=c[2]==0&&c[1]==0&&c[0]==255;sawWhite|=c[2]==255&&c[1]==255&&c[0]==255;
        }
        assert(sawRed&&sawGreen&&sawBlue&&sawWhite);
        auto original=frame->bgra;freezeColorClock=true;frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;
        for(int row=0;row<2;++row)std::copy_n(image.bytes+size_t(row)*image.stride,8,frame->bgra.data()+size_t(3+row)*size_t(frame->bytesPerRow)+8);
        SDKFrame::ImagePlan match;match.region={1,2,4,4};match.minScorePermille=1000;SDKFrame::ImageMatch matched;
        assert(matchSDKOwnedRootFrameImage(owner,expected,image,match,matched,stop)==SDKFrame::Code::OK&&matched.matched&&matched.point.x==2&&matched.point.y==3&&matched.scorePermille==1000);
        TLinkJSSDK::Image::Payload cropped;
        const SDKFrame::Region roi{2,3,2,2};assert(cropSDKOwnedRootFrameImage(owner,expected,roi,cropped,stop)==SDKFrame::Code::OK);
        // Actual ImageIO encoder from the exact retained BGRA ROI, with the native ledger.
        const size_t beforeShot=sdkImageMemory.stats().images;
        for(const auto format:{SDKFrame::ScreenshotFormat::PNG,SDKFrame::ScreenshotFormat::JPEG}){
            SDKFrame::ScreenshotPlan shot;shot.hasRegion=true;shot.region=roi;shot.format=format;shot.quality=85;
            {SDKFrame::ScreenshotValue encoded;assert(encodeSDKOwnedRootFrameScreenshot(owner,expected,shot,encoded,stop)==SDKFrame::Code::OK);
                assert(encoded.width==2&&encoded.height==2&&encoded.format==format&&encoded.charge&&!encoded.bytes.empty());
                assert(sdkImageMemory.stats().images>beforeShot);
                NSData *data=[NSData dataWithBytes:encoded.bytes.data() length:encoded.bytes.size()];
                CGImageSourceRef source=CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr);assert(source&&CGImageSourceGetCount(source)==1);
                CFStringRef actual=CGImageSourceGetType(source);assert(actual&&CFEqual(actual,format==SDKFrame::ScreenshotFormat::PNG?CFSTR("public.png"):CFSTR("public.jpeg")));
                CGImageRef decoded=CGImageSourceCreateImageAtIndex(source,0,nullptr);assert(decoded&&CGImageGetWidth(decoded)==2&&CGImageGetHeight(decoded)==2);
                CGImageRelease(decoded);CFRelease(source);
            }assert(sdkImageMemory.stats().images==beforeShot);
            SDKFrame::ScreenshotValue withheld;
            assert(encodeSDKOwnedRootFrameScreenshot(foreign,expected,shot,withheld,stop)==SDKFrame::Code::OwnerMismatch&&withheld.bytes.empty());
            gFrameStore.erase(1);assert(encodeSDKOwnedRootFrameScreenshot(owner,expected,shot,withheld,stop)==SDKFrame::Code::Expired&&withheld.bytes.empty());gFrameStore[1]=frame;
            eraseOnSnapshot=true;assert(encodeSDKOwnedRootFrameScreenshot(owner,expected,shot,withheld,stop)==SDKFrame::Code::Expired&&withheld.bytes.empty()&&!withheld.charge);
            eraseOnSnapshot=false;gFrameStore[1]=frame;
            const SDKFrame::Stop cancelled=[] {return SDKFrame::Code::Cancelled;};
            assert(encodeSDKOwnedRootFrameScreenshot(owner,expected,shot,withheld,cancelled)==SDKFrame::Code::Cancelled&&withheld.bytes.empty());
            {TLinkImageWork a(gImageCompute),b(gImageCompute);assert(encodeSDKOwnedRootFrameScreenshot(owner,expected,shot,withheld,stop)==SDKFrame::Code::Busy);}
            assert(sdkImageMemory.stats().images==beforeShot&&captures==before);
        }
        assert(cropped.width==2&&cropped.height==2&&cropped.stride==8&&cropped.length==16&&cropped.bytes!=image.bytes&&
            std::equal(cropped.bytes,cropped.bytes+cropped.length,image.bytes)&&sdkImageMemory.stats().images==32);
        assert(cropSDKOwnedRootFrameImage(foreign,expected,roi,cropped,stop)==SDKFrame::Code::OwnerMismatch);
        TLinkJSSDK::Image::Payload absent;
        gFrameStore.erase(1);assert(cropSDKOwnedRootFrameImage(owner,expected,roi,absent,stop)==SDKFrame::Code::Expired&&!absent.native);
        assert(std::equal(cropped.bytes,cropped.bytes+cropped.length,image.bytes));gFrameStore[1]=frame;
        cropped=TLinkJSSDK::Image::Payload{};assert(sdkImageMemory.stats().images==16);
        assert(matchSDKOwnedRootFrameImage(foreign,expected,image,match,matched,stop)==SDKFrame::Code::OwnerMismatch);
        eraseOnSnapshot=true;assert(matchSDKOwnedRootFrameImage(owner,expected,image,match,matched,stop)==SDKFrame::Code::Expired);
        eraseOnSnapshot=false;gFrameStore[1]=frame;frame->bgra=std::move(original);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
        image=TLinkJSSDK::Image::Payload{};assert(sdkImageMemory.stats().total==0&&captures==before);
        freezeColorClock=true;frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;
        SDKFrame::OCRPlan ocr;ocr.region={1,1,2,2};ocr.scaleUp=1;SDKFrame::OCRValue text;const unsigned copies=sdkOCRCopies;
        assert(ocrSDKOwnedRootFrame(owner,expected,ocr,text,stop)==SDKFrame::Code::OK&&text.text=="fixture OCR"&&text.confidence==83&&sdkOCRCopies==copies+1);
        assert(ocrSDKOwnedRootFrame(foreign,expected,ocr,text,stop)==SDKFrame::Code::OwnerMismatch&&sdkOCRCopies==copies+1);
        sdkOCRBusy=true;assert(ocrSDKOwnedRootFrame(owner,expected,ocr,text,stop)==SDKFrame::Code::Busy&&sdkOCRCopies==copies+1);sdkOCRBusy=false;
        gFrameStore.erase(1);assert(ocrSDKOwnedRootFrame(owner,expected,ocr,text,stop)==SDKFrame::Code::Expired&&sdkOCRCopies==copies+1);
        gFrameStore[1]=frame;frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    }
    puts("S3f/g/k Root actual retained BGRA runtime adapter: owner, stride, ordered scans, exact decoded match, TTL, eviction and no recapture PASS.");
}
static void numericFramePickCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;
    const unsigned beforeCapture=captures;
    for(bool point:{false,true})for(double x:{-1e308,-1.5,-0.5,-0.0,0.5,1.5,2.5,3.49,3.5,7.5,2147483647.0,1e308})for(double y:{-0.5,0.5,1.5,3.49,5.5}){
        TLinkNativeFramePickRequest pick;pick.frameId=1;pick.maxAgeMs=5000;pick.pointCoord=point;
        pick.x=TLinkNativeFrameJSCoordinate(x);pick.y=TLinkNativeFrameJSCoordinate(y);
        NSString *wire=[NSString stringWithFormat:@"1;;pick;;%.0f;;%.0f;;%@;;5000",x,y,point?@"point":@"pixel"];
        NSError *rawError=nil,*numericError=nil;NSString *raw=color(wire,&rawError);TLinkNativeFramePickValue result;
        bool ok=readFramePixel(pick,result,&numericError);
        assert(ok==(raw!=nil));
        if(ok){NSString *expected=[NSString stringWithFormat:@"%d;;%d;;%d;;%llu;;%.3f;;%.3f",result.red,result.green,result.blue,(unsigned long long)result.ageMs,result.totalMs,result.totalMs];assert([raw isEqualToString:expected]);}
        else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
    }
    TLinkNativeFramePickRequest pick;pick.frameId=1;pick.maxAgeMs=5000;TLinkNativeFramePickValue result;NSError *error=nil;
    frame->expiresAtMs=colorClock;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"frame_expired"]);frame->expiresAtMs=colorClock+5000;
    frame->createdAtMs=colorClock-1001;pick.maxAgeMs=0;error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"frame_expired"]);
    pick.maxAgeMs=5000;error=nil;assert(readFramePixel(pick,result,&error)&&result.ageMs==1001);
    frame->bgra.resize(319);error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"frame_geometry_invalid"]);frame->bgra.resize(320);
    frame->hasBGRA=false;error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"frame_missing_bgra"]);frame->hasBGRA=true;
    pick.frameId=999;error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"frame_not_found"]);pick.frameId=1;
    {TLinkColorRequest first({}),second({});pick.validCoord=false;error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"color_compute_busy"]);}pick.validCoord=true;
    {TLinkImageWork first(gImageCompute),second(gImageCompute);error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"image_compute_busy"]);}
    eraseOnSnapshot=true;error=nil;assert(readFramePixel(pick,result,&error)&&gFrameStore.count(1)==0);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto cancel=make_shared<TLinkNativeCancellation>();auto parent=make_shared<TLinkNativeBudget>(cancel,0,4096);cancel->cancel();
    {TLinkNativeBudgetScope scope(parent);error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}
    auto lateCancel=make_shared<TLinkNativeCancellation>();auto lateBudget=make_shared<TLinkNativeBudget>(lateCancel,0,4096);
    cancelOnSnapshot=lateCancel;
    {TLinkNativeBudgetScope scope(lateBudget);error=nil;assert(!readFramePixel(pick,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}
    cancelOnSnapshot.reset();
    assert(captures==beforeCapture);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame pick Foundation passed: 120 RAW/typed exact reply cases, padded stride/point scaling, TTL/default age, geometry/BGRA/missing frames, two admission gates, held snapshot after erase and no recapture.");
}
static void numericFramePickManyCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;const unsigned beforeCapture=captures;
    const auto check=[](TLinkNativeFramePickManyRequest &pick,NSString *table){
        NSString *coord=pick.frame.validCoord?(pick.frame.pointCoord?@"point":@"pixel"):@"typo";
        NSString *wire=[NSString stringWithFormat:@"%d;;pick_many;;%@;;%@;;%d",pick.frame.frameId,table,coord,pick.frame.maxAgeMs];
        NSError *rawError=nil,*numericError=nil;NSString *raw=color(wire,&rawError);TLinkNativeFramePickManyValue result;
        const bool ok=readFramePixels(pick,result,&numericError);assert(ok==(raw!=nil));
        if(ok){
            NSMutableArray *rows=[NSMutableArray array];for(const auto &pixel:result.colors)[rows addObject:[NSString stringWithFormat:@"%d,%d,%d,%d,%d",pixel.x,pixel.y,pixel.red,pixel.green,pixel.blue]];
            NSString *expected=[NSString stringWithFormat:@"%@;;%llu;;%.3f;;%.3f",[rows componentsJoinedByString:@"|"],(unsigned long long)result.ageMs,result.totalMs,result.totalMs];
            assert([raw isEqualToString:expected]&&result.colors.size()==pick.pointCount);
        }else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
    };
    for(bool point:{false,true})for(double x:{-1e308,-1.5,-0.5,-0.0,0.5,1.5,2.5,3.49,3.5,7.5,2147483647.0,1e308})for(double y:{-0.5,0.5,1.5,3.49,5.5}){
        TLinkNativeFramePickManyRequest pick;pick.frame.frameId=1;pick.frame.maxAgeMs=5000;pick.frame.pointCoord=point;pick.append(x,y);pick.append(0,0);
        NSString *table=[NSString stringWithFormat:@"%.0f,%.0f|0,0",x,y];check(pick,table);
    }
    TLinkNativeFramePickManyRequest pick;pick.frame.frameId=1;pick.frame.maxAgeMs=5000;pick.append(0,0);
    NSMutableString *table=[NSMutableString stringWithString:@"0,0"];
    for(unsigned i=1;i<512;++i){pick.append(0,0);[table appendString:@"|0,0"];}
    check(pick,table);pick.append(0,0);[table appendString:@"|0,0"];check(pick,table);
    // Count and coordinate failures are deliberately after snapshot/geometry/TTL.
    frame->expiresAtMs=colorClock;check(pick,table);frame->expiresAtMs=colorClock+5000;
    frame->hasBGRA=false;check(pick,table);frame->hasBGRA=true;
    frame->bgra.resize(319);check(pick,table);frame->bgra.resize(320);
    pick.frame.frameId=999;check(pick,table);pick.frame.validCoord=false;check(pick,table);
    pick.frame.frameId=1;pick.frame.validCoord=true;pick.frame.maxAgeMs=5001;check(pick,table);
    pick=TLinkNativeFramePickManyRequest{};pick.frame.frameId=1;pick.append(-1,0);pick.append(1e308,0);check(pick,@"-1,0|1e308,0");
    pick=TLinkNativeFramePickManyRequest{};pick.frame.frameId=1;pick.append(0,0);
    frame->createdAtMs=colorClock-1001;check(pick,@"0,0");pick.frame.maxAgeMs=5000;check(pick,@"0,0");frame->createdAtMs=colorClock-10;
    {TLinkColorRequest first({}),second({});check(pick,@"0,0");}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);check(pick,@"0,0");}
    TLinkNativeFramePickManyValue result;NSError *error=nil;eraseOnSnapshot=true;
    assert(readFramePixels(pick,result,&error)&&gFrameStore.count(1)==0&&result.colors.size()==1);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto cancel=make_shared<TLinkNativeCancellation>();auto budget=make_shared<TLinkNativeBudget>(cancel,0,4096);cancelOnSnapshot=cancel;
    {TLinkNativeBudgetScope scope(budget);assert(!readFramePixels(pick,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}
    cancelOnSnapshot.reset();
    // Both slots must be available again after every failure and held-reader cleanup.
    {TLinkColorRequest first({}),second({});assert(first.admitted()&&second.admitted());}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);assert(first&&second);}
    assert(captures==beforeCapture);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame pick-many Foundation passed: 120 RAW/numeric list cases, 512/513 counts, first failure and snapshot/geometry/TTL precedence, admissions, held-reader/cancel cleanup and no recapture.");
}
static void numericFrameSearchCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;const unsigned beforeCapture=captures;
    const auto check=[](const TLinkNativeFrameSearchRequest &r){
        NSString *coord=r.frame.validCoord?(r.frame.pointCoord?@"point":@"pixel"):@"typo";
        NSString *wire=[NSString stringWithFormat:@"%d;;search_single;;%.0f;;%.0f;;%.0f;;%.0f;;%d;;%d;;%d;;%d;;%d;;%d;;%d;;%@;;%d",r.frame.frameId,r.x,r.y,r.width,r.height,r.redMin,r.redMax,r.greenMin,r.greenMax,r.blueMin,r.blueMax,r.skip,coord,r.frame.maxAgeMs];
        NSError *rawError=nil,*numericError=nil;NSString *raw=color(wire,&rawError);TLinkNativeFrameSearchValue result;
        const bool ok=searchFrameColor(r,result,&numericError);assert(ok==(raw!=nil));
        if(ok){NSString *expected=[NSString stringWithFormat:@"%d;;%d;;%d;;%d;;%d;;%llu;;%.3f;;%.3f",result.x,result.y,result.red,result.green,result.blue,(unsigned long long)result.ageMs,result.totalMs,result.totalMs];assert([raw isEqualToString:expected]);}
        else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
    };
    for(bool point:{false,true})for(double x:{-1e308,-1.5,-0.5,-0.0,0.5,1.5,7.5,2147483646.0,1e308})for(int skip:{0,1,7,1023})for(double width:{-1.0,0.0,3.5}){
        TLinkNativeFrameSearchRequest r;r.frame.frameId=1;r.frame.maxAgeMs=5000;r.frame.pointCoord=point;r.setRegion(x,0.5,width,0);r.skip=skip;
        r.redMin=r.redMax=5;r.greenMin=r.greenMax=3;r.blueMin=r.blueMax=2;check(r);
    }
    TLinkNativeFrameSearchRequest r;r.frame.frameId=1;r.frame.maxAgeMs=5000;check(r);r.redMin=r.redMax=255;check(r);r.redMin=0;r.redMax=255;
    for(int skip:{-1,1024,INT_MAX}){r.skip=skip;check(r);}r.skip=0;
    r.redMax=256;check(r);r.redMax=255;r.greenMin=20;r.greenMax=19;check(r);r.greenMin=0;r.greenMax=255;
    r.frame.frameId=999;check(r);r.frame.validCoord=false;check(r);r.frame.validCoord=true;r.frame.frameId=1;
    r.frame.maxAgeMs=5001;check(r);r.frame.maxAgeMs=5000;
    r.frame.pointCoord=true;r.setRegion(double(INT_MAX)-1,0,0,0);check(r);
    frame->expiresAtMs=colorClock;check(r);frame->expiresAtMs=colorClock+5000;
    frame->hasBGRA=false;check(r);frame->hasBGRA=true;
    frame->bgra.resize(319);check(r);frame->bgra.resize(320);
    r.frame.pointCoord=false;r.setRegion(0,0,0,0);frame->createdAtMs=colorClock-1001;r.frame.maxAgeMs=0;check(r);r.frame.maxAgeMs=5000;check(r);frame->createdAtMs=colorClock-10;
    {TLinkColorRequest first({}),second({});check(r);}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);check(r);}
    TLinkNativeFrameSearchValue result;NSError *error=nil;eraseOnSnapshot=true;
    assert(searchFrameColor(r,result,&error)&&gFrameStore.count(1)==0&&result.x==0);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto cancel=make_shared<TLinkNativeCancellation>();auto budget=make_shared<TLinkNativeBudget>(cancel,0,4096);cancelOnSnapshot=cancel;
    {TLinkNativeBudgetScope scope(budget);assert(!searchFrameColor(r,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}cancelOnSnapshot.reset();
    {TLinkColorRequest first({}),second({});assert(first.admitted()&&second.admitted());}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);assert(first&&second);}
    assert(captures==beforeCapture);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame search Foundation passed: 216 RAW/numeric ROI/scale/skip cases, hit/miss, parameter/frame/TTL/coordinate precedence, admissions, held reader/cancel cleanup and no recapture.");
}
static void numericFrameColorsCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;const unsigned beforeCapture=captures;
    const auto check=[](const TLinkNativeFrameColorsRequest &r,NSString *table,NSString *threshold){
        NSString *coord=r.frame.validCoord?(r.frame.pointCoord?@"point":@"pixel"):@"typo";
        NSString *wire=[NSString stringWithFormat:@"%d;;is_colors;;%@;;%d;;%@;;%@;;%d",r.frame.frameId,table,r.mode,threshold,coord,r.frame.maxAgeMs];
        NSError *rawError=nil,*numericError=nil;NSString *raw=color(wire,&rawError);TLinkNativeFrameColorsValue result;
        const bool ok=testFrameColors(r,result,&numericError);assert(ok==(raw!=nil));
        if(ok){NSString *expected=[NSString stringWithFormat:@"%d;;%llu;;%.3f;;%.3f",result.matched?1:0,(unsigned long long)result.ageMs,result.totalMs,result.totalMs];assert([raw isEqualToString:expected]);}
        else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
    };
    for(bool point:{false,true})for(int mode:{0,1})for(double x:{-1e308,double(INT_MIN),-1.5,-0.5,-0.0,0.5,1.5,2.5,double(INT_MAX),double(INT_MAX)+0.5,1e308})for(unsigned t=0;t<5;++t){
        double value=mode?std::vector<double>{-0.00004,0,0.99995,255.00004,255.00006}[t]:std::vector<double>{-0.00006,-0.00004,0.99995,1,1.00006}[t];
        TLinkNativeFrameColorsRequest r;r.frame.frameId=1;r.frame.maxAgeMs=5000;r.frame.pointCoord=point;r.mode=mode;r.append(x,1.5,4,2,2);r.append(0,0,0,0,0);
        NSString *threshold=[NSString stringWithFormat:@"%.4f",value],*table=[NSString stringWithFormat:@"%.0f,,%.0f,,4,,2,,2|0,,0,,0,,0,,0",x,1.5];
        r.toleranceUnits=threshold.length;r.toleranceValid=TLinkColorDouble(threshold.UTF8String,r.tolerance);check(r,table,threshold);
    }
    TLinkNativeFrameColorsRequest r;r.frame.frameId=1;r.frame.maxAgeMs=5000;r.append(0,0,0,0,0);
    NSMutableString *table=[NSMutableString stringWithString:@"0,,0,,0,,0,,0"];
    for(unsigned i=1;i<512;++i){r.append(0,0,0,0,0);[table appendString:@"|0,,0,,0,,0,,0"];}
    check(r,table,@"0.0000");r.append(0,0,0,0,0);[table appendString:@"|0,,0,,0,,0,,0"];check(r,table,@"0.0000");
    r=TLinkNativeFrameColorsRequest{};r.frame.frameId=1;r.frame.maxAgeMs=5000;r.append(0,0,255,0,0);r.append(0,0,999,0,0);
    NSString *bad=@"0,,0,,255,,0,,0|0,,0,,999,,0,,0";check(r,bad,@"0.0000"); // parse the late invalid RGB before returning an early mismatch
    frame->expiresAtMs=colorClock;check(r,bad,@"0.0000");frame->expiresAtMs=colorClock+5000;
    frame->hasBGRA=false;check(r,bad,@"0.0000");frame->hasBGRA=true;frame->bgra.resize(319);check(r,bad,@"0.0000");frame->bgra.resize(320);
    r.frame.frameId=999;check(r,bad,@"0.0000");r.frame.validCoord=false;check(r,bad,@"0.0000");r.frame.validCoord=true;r.frame.frameId=1;
    r.mode=2;check(r,bad,@"0.0000");r.mode=1;r.frame.maxAgeMs=5001;check(r,bad,@"0.0000");
    r=TLinkNativeFrameColorsRequest{};r.frame.frameId=1;r.append(0,0,0,0,0);frame->createdAtMs=colorClock-1001;r.frame.maxAgeMs=0;check(r,@"0,,0,,0,,0,,0",@"0.0000");r.frame.maxAgeMs=5000;check(r,@"0,,0,,0,,0,,0",@"0.0000");frame->createdAtMs=colorClock-10;
    {TLinkColorRequest first({}),second({});check(r,@"0,,0,,0,,0,,0",@"0.0000");}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);check(r,@"0,,0,,0,,0,,0",@"0.0000");}
    TLinkNativeFrameColorsValue result;NSError *error=nil;eraseOnSnapshot=true;
    assert(testFrameColors(r,result,&error)&&gFrameStore.count(1)==0&&result.matched);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto cancel=make_shared<TLinkNativeCancellation>();auto budget=make_shared<TLinkNativeBudget>(cancel,0,4096);cancelOnSnapshot=cancel;
    {TLinkNativeBudgetScope scope(budget);assert(!testFrameColors(r,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}cancelOnSnapshot.reset();
    {TLinkColorRequest first({}),second({});assert(first.admitted()&&second.admitted());}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);assert(first&&second);}
    assert(captures==beforeCapture);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame colors Foundation passed: 220 RAW/numeric cases, strict INT/RGB and four-decimal mode boundaries, full-table/TTL error order, 512/513, admissions, held reader/cancel cleanup and no recapture.");
}
static void numericFrameMultiCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;
    frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;const unsigned beforeCapture=captures;
    const auto check=[](const TLinkNativeFrameMultiRequest &r,NSString *table,NSString *threshold){
        NSString *coord=r.colors.frame.validCoord?(r.colors.frame.pointCoord?@"point":@"pixel"):@"typo";
        NSString *wire=[NSString stringWithFormat:@"%d;;find_multi_point;;%.0f;;%.0f;;%.0f;;%.0f;;%@;;%d;;%@;;%d;;%@;;%d",r.colors.frame.frameId,r.x,r.y,r.width,r.height,table,r.colors.mode,threshold,r.skip,coord,r.colors.frame.maxAgeMs];
        NSError *rawError=nil,*numericError=nil;NSString *raw=color(wire,&rawError);TLinkNativeFrameMultiValue result;
        const bool ok=findFrameColors(r,result,&numericError);assert(ok==(raw!=nil));
        if(ok){NSString *expected=[NSString stringWithFormat:@"%d;;%d;;%llu;;%.3f;;%.3f",result.x,result.y,(unsigned long long)result.ageMs,result.totalMs,result.totalMs];assert([raw isEqualToString:expected]);}
        else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
    };
    for(bool point:{false,true})for(int mode:{0,1})for(double x:{-1e308,double(INT_MIN),-1.5,-0.5,-0.0,0.5,1.5,2.5,double(INT_MAX),double(INT_MAX)+0.5,1e308})for(unsigned t=0;t<5;++t){
        double value=mode?std::vector<double>{-0.00004,0,0.99995,255.00004,255.00006}[t]:std::vector<double>{-0.00006,-0.00004,0.99995,1,1.00006}[t];
        TLinkNativeFrameMultiRequest r;r.colors.frame.frameId=1;r.colors.frame.maxAgeMs=5000;r.colors.frame.pointCoord=point;r.colors.mode=mode;r.setRegion(double(int(t)-2)*0.5,0,double(t),0);r.skip=int(t);r.colors.append(x,1.5,4,2,2);r.colors.append(0,0,0,0,0);
        NSString *threshold=[NSString stringWithFormat:@"%.4f",value],*table=[NSString stringWithFormat:@"%.0f,,%.0f,,4,,2,,2|0,,0,,0,,0,,0",x,1.5];
        r.colors.toleranceUnits=threshold.length;r.colors.toleranceValid=TLinkColorDouble(threshold.UTF8String,r.colors.tolerance);check(r,table,threshold);
    }
    TLinkNativeFrameMultiRequest r;r.colors.frame.frameId=1;r.colors.frame.maxAgeMs=5000;r.colors.append(0,0,0,0,0);
    NSMutableString *table=[NSMutableString stringWithString:@"0,,0,,0,,0,,0"];
    for(unsigned i=1;i<512;++i){r.colors.append(0,0,0,0,0);[table appendString:@"|0,,0,,0,,0,,0"];}
    check(r,table,@"0.0000");r.colors.append(0,0,0,0,0);[table appendString:@"|0,,0,,0,,0,,0"];check(r,table,@"0.0000");
    r=TLinkNativeFrameMultiRequest{};r.colors.frame.frameId=1;r.colors.frame.maxAgeMs=5000;r.colors.append(0,0,255,0,0);r.colors.append(0,0,999,0,0);
    NSString *bad=@"0,,0,,255,,0,,0|0,,0,,999,,0,,0";check(r,bad,@"0.0000"); // parse the late invalid RGB before returning an early mismatch
    r.colors.frame.pointCoord=true;r.setRegion(double(INT_MAX)-1,0,0,0);check(r,bad,@"0.0000"); // ROI conversion before late table error
    r.setRegion(0,0,0,0);r.colors.points[0].dx=INT_MAX;check(r,@"2147483647,,0,,255,,0,,0|0,,0,,999,,0,,0",@"0.0000"); // table before offset conversion
    r.colors.tableValid=true;r.colors.points.resize(1);r.colors.pointCount=1;r.colors.tableUnits=23;check(r,@"2147483647,,0,,255,,0,,0",@"0.0000"); // all offsets before no-anchor result
    r.colors.tableValid=false;r.colors.frame.pointCoord=false;r.colors.append(0,0,999,0,0);
    r=TLinkNativeFrameMultiRequest{};r.colors.frame.frameId=1;r.colors.frame.maxAgeMs=5000;r.colors.append(0,0,255,0,0);r.colors.append(0,0,999,0,0);
    frame->expiresAtMs=colorClock;check(r,bad,@"0.0000");frame->expiresAtMs=colorClock+5000;
    frame->hasBGRA=false;check(r,bad,@"0.0000");frame->hasBGRA=true;frame->bgra.resize(319);check(r,bad,@"0.0000");frame->bgra.resize(320);
    r.colors.frame.frameId=999;check(r,bad,@"0.0000");r.colors.frame.validCoord=false;check(r,bad,@"0.0000");r.colors.frame.validCoord=true;r.colors.frame.frameId=1;
    r.colors.mode=2;check(r,bad,@"0.0000");r.colors.mode=1;r.colors.frame.maxAgeMs=5001;check(r,bad,@"0.0000");
    r=TLinkNativeFrameMultiRequest{};r.colors.frame.frameId=1;r.colors.append(0,0,0,0,0);frame->createdAtMs=colorClock-1001;r.colors.frame.maxAgeMs=0;check(r,@"0,,0,,0,,0,,0",@"0.0000");r.colors.frame.maxAgeMs=5000;check(r,@"0,,0,,0,,0,,0",@"0.0000");frame->createdAtMs=colorClock-10;
    {TLinkColorRequest first({}),second({});check(r,@"0,,0,,0,,0,,0",@"0.0000");}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);check(r,@"0,,0,,0,,0,,0",@"0.0000");}
    TLinkNativeFrameMultiValue result;NSError *error=nil;eraseOnSnapshot=true;
    assert(findFrameColors(r,result,&error)&&gFrameStore.count(1)==0&&result.x==0);eraseOnSnapshot=false;gFrameStore[1]=frame;
    auto cancel=make_shared<TLinkNativeCancellation>();auto budget=make_shared<TLinkNativeBudget>(cancel,0,4096);cancelOnSnapshot=cancel;
    {TLinkNativeBudgetScope scope(budget);assert(!findFrameColors(r,result,&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);}cancelOnSnapshot.reset();
    {TLinkColorRequest first({}),second({});assert(first.admitted()&&second.admitted());}
    {TLinkImageWork first(gImageCompute),second(gImageCompute);assert(first&&second);}
    assert(captures==beforeCapture);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame multi Foundation passed: 220 RAW/numeric ROI/skip cases, signed offsets and four-decimal modes, ROI/table/offset/TTL precedence, 512/513, admissions, held reader/cancel cleanup and no recapture.");
}
static void numericFrameImageCases(const shared_ptr<ZXFrameObject> &frame){
    const auto created=frame->createdAtMs,expires=frame->expiresAtMs;freezeColorClock=true;frame->createdAtMs=colorClock-10;frame->expiresAtMs=colorClock+5000;const unsigned before=captures;
    const auto check=[](const TLinkNativeFrameImageRequest &r){
        NSString *coord=r.validCoord?(r.pointCoord?@"point":@"pixel"):@"typo";
        NSString *wire=[NSString stringWithFormat:@"%d;;%d;;%d;;%d;;%d;;%d;;%.4f;;%.4f;;%.4f;;%.4f;;%d;;%@;;%d",r.frameId,r.imageId,r.x,r.y,r.width,r.height,r.acceptable,r.low,r.high,r.step,r.pixelSkip,coord,r.maxAgeMs];
        NSError *rawError=nil,*numericError=nil;NSString *raw=findFrame(wire,&rawError);TLinkNativeFrameImageValue value;const bool ok=matchImageInFrame(r,value,&numericError);assert(ok==(raw!=nil));
        if(ok){NSString *expected=value.x<0?[NSString stringWithFormat:@"-1;;-1;;0;;0;;-1;;-1;;%.4f;;%llu;;%.3f;;%.3f",value.score,(unsigned long long)value.ageMs,value.totalMs,value.totalMs]:[NSString stringWithFormat:@"%d;;%d;;%d;;%d;;%.2f;;%.2f;;%.4f;;%llu;;%.3f;;%.3f",value.x,value.y,value.width,value.height,value.centerX,value.centerY,value.score,(unsigned long long)value.ageMs,value.totalMs,value.totalMs];assert([raw isEqualToString:expected]);}
        else assert([rawError.localizedDescription isEqualToString:numericError.localizedDescription]);
        assert(!TLinkModernImageSlot()&&TLinkModernImageMemory().stats().total==0);
    };
    for(bool point:{false,true})for(int x:{INT_MIN,-1,0,1,7,INT_MAX})for(int skip:{0,1,1023}){TLinkNativeFrameImageRequest r;r.frameId=1;r.imageId=2;r.maxAgeMs=5000;r.x=x;r.pointCoord=point;r.pixelSkip=skip;check(r);}
    TLinkNativeFrameImageRequest r;r.frameId=1;r.imageId=2;r.maxAgeMs=5000;
    frame->hasGray=false;check(r);frame->hasGray=true;frame->expiresAtMs=colorClock;check(r);frame->expiresAtMs=colorClock+5000;
    r.imageId=999;check(r);r.frameId=999;check(r);r.frameId=1;r.imageId=2;r.validCoord=false;check(r);r.validCoord=true;
    {TLinkImageWork a(gImageCompute),b(gImageCompute);check(r);}
    auto token=make_shared<TLinkNativeCancellation>();auto parent=make_shared<TLinkNativeBudget>(token,0,4096);token->cancel();
    {TLinkNativeBudgetScope scope(parent);TLinkNativeFrameImageValue value;NSError *error=nil;assert(!matchImageInFrame(r,value,&error)&&error);}
    {TLinkImageWork a(gImageCompute),b(gImageCompute);assert(a&&b);}
    assert(captures==before);frame->createdAtMs=created;frame->expiresAtMs=expires;freezeColorClock=false;
    puts("Numeric frame image Foundation passed: 36 RAW/numeric ROI/point/skip cases, exact metadata, frame/image/TTL/coord/busy/cancel order and no recapture.");
}
int main(){@autoreleasepool{
    fputs("Frame color/modern image: actual wire handlers, controlled CV/capture and real Foundation/CoreGraphics\n",stderr);
    auto frame=make_shared<ZXFrameObject>();frame->width=8;frame->height=8;frame->bytesPerRow=40;frame->scale=2;
    frame->createdAtMs=zx_nowMs();frame->expiresAtMs=frame->createdAtMs+5000;frame->hasBGRA=true;frame->hasGray=true;frame->gray=Mat(8,8);frame->bgra.resize(320,0);
    for(int y=0;y<8;++y)for(int x=0;x<8;++x){size_t at=size_t(y)*40+size_t(x)*4;frame->bgra[at]=uint8_t(x);frame->bgra[at+1]=uint8_t(y);frame->bgra[at+2]=uint8_t(x+y);}
    gFrameStore[1]=frame;auto templ=make_shared<ZXImageObject>();templ->gray=Mat(2,2);gImageStore[2]=templ;
    NSError *error=nil;NSString *reply=color(@"1;;pick;;2;;3",&error);assert(!error&&[reply hasPrefix:@"5;;3;;2;;"]);
    reply=color(@"1;;pick;;1;;1;;point;;5000",&error);assert(!error&&[reply hasPrefix:@"4;;2;;2;;"]);
    reply=color(@"1;;pick_many;;2,3|1,1",&error);assert(!error&&[reply hasPrefix:@"2,3,5,3,2|1,1,2,1,1;;"]);
    reply=color(@"1;;search_single;;0;;0;;0;;0;;5;;5;;3;;3;;2;;2;;0",&error);assert(!error&&[reply hasPrefix:@"2;;3;;5;;3;;2;;"]);
    reply=color(@"1;;is_colors;;2,,3,,5,,3,,2;;0;;1",&error);assert(!error&&[reply hasPrefix:@"1;;"]);
    // Signed point offset (-1,0) becomes (-2,0), never clamps to zero.
    reply=color(@"1;;find_multi_point;;1;;1;;1;;1;;-1,,0,,2,,2,,0;;0;;1;;0;;point;;5000",&error);
    assert(!error&&[reply hasPrefix:@"2;;2;;"]);
    for(NSString *bad in @[@"1;;pick;;nan;;0",@"1;;pick;;1junk;;0",@"1;;pick;;0;;0;;pixel;;-1",@"1;;pick;;0;;0;;typo",@"1;;pick_many;;1junk,0",@"1;;is_colors;;0,,0,,999,,0,,0;;0;;1",@"1;;search_single;;0;;0;;0;;0;;0;;1;;0;;1;;0;;1;;2147483647"]){error=nil;assert(!color(bad,&error)&&error);}
    NSMutableArray *items=[NSMutableArray array];for(int i=0;i<513;++i)[items addObject:@"0,0"];
    error=nil;assert(!color([@"1;;pick_many;;" stringByAppendingString:[items componentsJoinedByString:@"|"]],&error)&&error);
    frame->bgra.resize(319);error=nil;assert(!color(@"1;;pick;;0;;0",&error)&&error);frame->bgra.resize(320);
    frame->expiresAtMs=zx_nowMs();error=nil;assert(!color(@"1;;pick;;0;;0;;pixel;;5000",&error)&&[error.localizedDescription containsString:@"frame_expired"]);frame->expiresAtMs=zx_nowMs()+5000;
    error=nil;reply=find(@"2;;0;;0;;0;;0;;1;;1;;1;;1;;0",&error);assert(!error&&[reply hasPrefix:@"0;;0;;2;;2;;"]&&captures==1);
    reply=findFrame(@"1;;2;;0;;0;;0;;0;;1;;1;;1;;1;;0",&error);assert(!error&&[reply hasPrefix:@"0;;0;;2;;2;;"]&&captures==1);
    reply=batch(@"1;;img,2,0,0,0,0,1,1,0@@pick_many,2:3|1/1;;pixel;;5000;;0",&error);
    assert(!error&&[reply hasPrefix:@"img:0,0,2,2,"]&&[reply containsString:@"@@pick_many:2,3,5,3,2|1,1,2,1,1,"]);
    for(NSString *bad in @[@"2;;0;;0;;0;;0;;1;;nan;;1;;1;;0",@"2;;0;;0;;0;;0;;1;;.01;;16;;.000001;;0",@"2;;0;;0;;0;;0;;1;;1;;1;;1;;2147483647"]){error=nil;assert(!find(bad,&error)&&error&&captures==1);}
    error=nil;assert(!batch(@"1;;img,2,0,0,0,0,1,0,0",&error)&&error);
    auto cancel=make_shared<TLinkNativeCancellation>();auto parent=make_shared<TLinkNativeBudget>(cancel,0,4096);cancel->cancel();
    {TLinkNativeBudgetScope scope(parent);error=nil;assert(!color(@"1;;pick;;0;;0",&error)&&[error.localizedDescription containsString:@"cancelled_or_timed_out"]);
     error=nil;assert(!batch(@"1;;pick_many,0:0;;pixel;;5000;;1",&error)&&error&&gFrameStore.count(1)==1);}
    assert(TLinkModernImageMemory().stats().total==0);
    numericFrameImageCases(frame);
    sdkFramePickCases(frame);
    numericFramePickCases(frame);
    numericFramePickManyCases(frame);
    numericFrameSearchCases(frame);
    numericFrameColorsCases(frame);
    numericFrameMultiCases(frame);
    puts("Frame color/modern image Foundation passed: five color modes, signed offsets, strict numbers, padded stride, point scale, TTL, exact replies, batch sharing and pre-cancel cleanup.");
}}
