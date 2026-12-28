#include "../shared/TLinkSystemStatusNative.h" // S1 production sampler/codec.
#include "../shared/TLinkDeviceSettingsNative.h" // S2a production read-only sampler/codec.
#include "../shared/TLinkScreenDescribeNative.h" // D1 production orchestration.
#include "../shared/TLinkScreenGeometryNative.h" // G1 production sampler/codec.
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <dispatch/dispatch.h>
#import <Accelerate/Accelerate.h>
#import <ImageIO/ImageIO.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSManifest.h"
#include "../shared/TLinkFrameLifecycle.h"
#include "../shared/TLinkRecordedReplay.h" // Extracted TLinkScriptSession owns a recorded replay plan.
#include "../shared/jsruntime/TLinkJSFrameCore.h"
#include "../shared/jsruntime/TLinkJSFramePixels.h"
#include "../shared/TLinkNativeDispatch.h"
#include "../shared/TLinkImageRegion.h"
#include "../shared/TLinkColorPixels.h"
#include "../shared/TLinkVPNHelperChild.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <climits>
#include <cstdio>
#include <stdexcept>
#include <thread>

static void A0DecodeEffect();
static bool A0DecodeRefused();
static NSData *A0PrepareResponse(NSData *data);
enum {UIImageOrientationUp=0};
@interface UIImage:NSObject
@property(nonatomic,assign) CGImageRef CGImage;
@property(nonatomic,assign) CGFloat scale;
+ (instancetype)imageWithCGImage:(CGImageRef)image scale:(CGFloat)scale orientation:(NSInteger)orientation;
+ (instancetype)imageWithContentsOfFile:(NSString *)path;
@end
@implementation UIImage
- (void)dealloc {if(_CGImage)CGImageRelease(_CGImage);}
+ (instancetype)imageWithCGImage:(CGImageRef)image scale:(CGFloat)scale orientation:(NSInteger)orientation{
    (void)orientation;UIImage *value=[UIImage new];value.CGImage=CGImageRetain(image);value.scale=scale;return value;
}
+ (instancetype)imageWithContentsOfFile:(NSString *)path{
    A0DecodeEffect();if(A0DecodeRefused())return nil;
    CGImageSourceRef source=CGImageSourceCreateWithURL((__bridge CFURLRef)[NSURL fileURLWithPath:path],nullptr);
    if(!source)return nil;
    CGImageRef image=CGImageSourceCreateImageAtIndex(source,0,nullptr);CFRelease(source);
    if(!image)return nil;
    UIImage *value=[self imageWithCGImage:image scale:1 orientation:UIImageOrientationUp];CGImageRelease(image);return value;
}
@end
@interface UIScreen:NSObject
@property(nonatomic,assign) CGFloat scale;
+ (instancetype)mainScreen;
@end
@implementation UIScreen
+ (instancetype)mainScreen {static UIScreen *screen;static dispatch_once_t once;dispatch_once(&once,^{screen=[UIScreen new];screen.scale=2;});return screen;}
@end
@class TLinkJSFileHandle;
#include "FrameSessionUnderTest.inc"
@interface FailingFrameSession:TLinkScriptSession
@property(nonatomic,assign) BOOL failIdentity;
@end
@implementation FailingFrameSession
- (NSString *)sessionId {if(self.failIdentity)[NSException raise:@"fixture" format:@"owner identity"];return [super sessionId];}
@end
@interface MatchingFrameSession:TLinkScriptSession
@property(nonatomic,assign) unsigned probes,stopAfter;
@end
@implementation MatchingFrameSession
- (BOOL)stopRequested {
    if(self.stopAfter&&++_probes>=self.stopAfter)[super setStopRequested:YES];
    return [super stopRequested];
}
@end
@interface MatchingFrameData:NSData
@property(nonatomic,strong) NSData *backing;
@property(nonatomic,strong) MatchingFrameSession *session;
@end
@implementation MatchingFrameData
- (NSUInteger)length{return self.backing.length;}
- (const void *)bytes{self.session.stopAfter=4;self.session.probes=0;return self.backing.bytes;}
@end
@interface CaptureOutcome:NSObject
@property(nonatomic,strong) UIImage *image;
@property(nonatomic,strong) NSData *rgbaData;
@property(nonatomic,copy) NSString *diagnostics;
@property(nonatomic,assign) int width,height,bytesPerRow,result;
@end
@implementation CaptureOutcome
@end
static const int CaptureResultFail=1;
static std::atomic<uint64_t> mono{100};
static uint64_t wall=5000;
static bool closeDuringCapture=false,advanceRunDuringCapture=false,failRGBA=false;
static bool stopDuringCapture=false,stopDuringRender=false,stopDuringSuccess=false;
static std::shared_ptr<TLinkNativeCancellation> cancelInCapture;
static std::shared_ptr<TLinkNativeCancellation> cancelInRender;
static unsigned scopeFault=0,successFault=0;
static TLinkScriptSession *nestedSession,*effectSession;
static dispatch_semaphore_t captureEntered,captureResume;
static std::atomic<unsigned> captureCalls{0},renderCalls{0};
static unsigned renderFault=0;
static uint8_t imageRenderValue=0;
static CaptureOutcome *captureFixture;
static uint64_t fixtureNowMs(){return mono.load();}
static uint64_t TLinkNowMs(){return wall;}
static NSArray<NSString *> *TLinkSplitBody(NSString *body){return [body componentsSeparatedByString:@";;"];}
static NSData *TLinkSuccess(NSString *body){
    if(stopDuringSuccess){@synchronized(effectSession){effectSession.stopRequested=YES;}}
    if(successFault==1)[NSException raise:@"fixture" format:@"response"];
    if(successFault==2)throw std::runtime_error("response");
    if(successFault==3)return nil;
    if(successFault==4)mono+=2;
    return A0PrepareResponse([[NSString stringWithFormat:@"0;;%@\r\n",body] dataUsingEncoding:NSUTF8StringEncoding]);
}
static NSData *TLinkError(NSString *body){return [[NSString stringWithFormat:@"-1;;%@\r\n",body] dataUsingEncoding:NSUTF8StringEncoding];}
#include "FrameTaskResultUnderTest.inc"
#include "FrameSessionStopUnderTest.inc"
#include "FrameTypesUnderTest.inc"
#include "FrameStoreUnderTest.inc"
#include "../stream-app/streamd/TLinkScreenDescribeTroll.inc"
#include "FrameImageSizeUnderTest.inc"
static NSData *TLinkRGBADataFromImage(UIImage *image,int *width,int *height,int *row){
    ++renderCalls;if(failRGBA)return nil;
    if(renderFault==1)[NSException raise:@"fixture" format:@"RGBA"];
    if(renderFault==2)throw std::runtime_error("RGBA");
    if(renderFault==3)mono+=2;
    if(stopDuringRender){@synchronized(effectSession){effectSession.stopRequested=YES;}}
    if(cancelInRender)cancelInRender->cancel();
    *width=int(CGImageGetWidth(image.CGImage));*height=int(CGImageGetHeight(image.CGImage));*row=*width*4;
    NSMutableData *result=[NSMutableData dataWithLength:size_t(*row)*size_t(*height)];
    memset(result.mutableBytes,imageRenderValue,result.length);return result;
}
static CaptureOutcome *TLinkRunCaptureOnMain(){
    ++captureCalls;
    if(captureEntered){dispatch_semaphore_signal(captureEntered);assert(dispatch_semaphore_wait(captureResume,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);}
    if(stopDuringCapture){@synchronized(effectSession){effectSession.stopRequested=YES;}}
    if(cancelInCapture)cancelInCapture->cancel();
    if(scopeFault==1)[NSException raise:@"fixture" format:@"owner unwind"];
    if(scopeFault==2)throw std::runtime_error("owner unwind");
    if(scopeFault==3){
        scopeFault=0;const auto previous=sTLinkFrameRequestOwner;
        (void)TLinkScriptRunOwnedFrameTask(nestedSession,66,@"1;;1;;5000");
        assert(sTLinkFrameRequestOwner==previous);
    }
    if(closeDuringCapture&&sTLinkFrameRequestOwner){
        TLinkScriptSession *session=sTLinkFrameRequestOwner->session;
        TLinkReleaseScriptFrameOwner(session,YES,NO);
        if(advanceRunDuringCapture)assert(TLinkOpenScriptFrameRun(session,session.currentRun+1));
    }
    return captureFixture;
}
#include "FramePreparationUnderTest.inc"
#include "SDKImageRGBAUnderTest.inc"
static BOOL sdkFrameLicensed=YES;
static BOOL TLinkLicenseFeatureAllowed(NSString *feature,NSString **error){(void)feature;(void)error;return sdkFrameLicensed;}
#include "FrameCaptureUnderTest.inc"
#include "FrameReleaseUnderTest.inc"
static NSString *wire(NSData *data){return [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]?:@"";}
#include "FramePixelTypesUnderTest.inc"
#include "FrameClampUnderTest.inc"
static bool a0FailCrop=false;
static CGImageRef A0CreateCrop(CGImageRef image,CGRect rect){
    if(a0FailCrop)return nullptr;
    return CGImageCreateWithImageInRect(image,rect);
}
#define CGImageCreateWithImageInRect A0CreateCrop
#include "FrameImageCropUnderTest.inc"
#undef CGImageCreateWithImageInRect
#include "FrameImageScreenUnderTest.inc"
#define TLinkReadRGBA ActualFrameReadRGBA
#include "FramePixelPrimitivesUnderTest.inc"
#undef TLinkReadRGBA
static unsigned pixelReads=0,stopAtPixel=0;
static BOOL TLinkReadRGBA(NSData *data,int width,int height,int row,int x,int y,int *r,int *g,int *b){
    const BOOL result=ActualFrameReadRGBA(data,width,height,row,x,y,r,g,b);++pixelReads;
    if(stopAtPixel&&pixelReads==stopAtPixel){@synchronized(effectSession){effectSession.stopRequested=YES;}}
    return result;
}
#include "FrameMatcherUnderTest.inc"
#include "FrameComputeUnderTest.inc"
#include "FrameImageHandlerUnderTest.inc"
#ifdef TLINK_TEST_FRAME_OCR
#include "trollstore-ocr-frame-runtime-support.inc"
#else
// The generic frame-only fixture does not link the isolated OCR worker.
// Dedicated TLINK_TEST_FRAME_OCR builds the actual current adapter and engine stub.
static TLinkJSSDK::Frame::Code TLinkSDKRunOwnedFrameOCR(TLinkFrameObject *,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::OCRPlan &,
    TLinkJSSDK::Frame::OCRValue &,const TLinkJSSDK::Frame::Stop &){return TLinkJSSDK::Frame::Code::Unsupported;}
#endif
#include "../stream-app/streamd/TLinkScreenGeometryTroll.inc"
static bool describeSwitchFrame=false,describeAdvanceRun=false;
static NSData *TLinkHandleTaskLine(const char *line){
    NSString *text=[NSString stringWithUTF8String:line];
    const int taskType=[[text substringToIndex:2] intValue];NSString *body=[text substringFromIndex:2];
    if(taskType==77||taskType==78){
        NSDictionary *result=taskType==77?@{@"ok":@YES,@"foreground_context":@{@"ok":@YES,@"bundle_id":@"testhost",@"pid":@12,@"generation":@1,@"source":@"fixture"}}:
            @{@"ok":@YES,@"bundle_id":@"testhost",@"pid":@12,@"partial":@NO,@"truncated":@NO,@"elements":@[@{@"label":@"FRAME A"}]};
#ifdef TLINK_TEST_FRAME_OCR
        if(taskType==78&&describeSwitchFrame){
            NSMutableData *gray=[NSMutableData dataWithLength:16];memset(gray.mutableBytes,66,16);
            TLinkOCRFrameTransport::Header header;header.width=4;header.height=4;header.stride=4;captureFixture.image=TLinkFrameOCR::image(gray,header);
        }
#else
        (void)describeSwitchFrame;
#endif
        if(taskType==78&&describeAdvanceRun)assert(TLinkOpenScriptFrameRun(effectSession,2));
        return TLinkSuccess([[NSJSONSerialization dataWithJSONObject:result options:0 error:nil] base64EncodedStringWithOptions:0]);
    }
    if(taskType==25){
#include "FrameSettingsUnderTest.inc"
#include "FrameStatusUnderTest.inc"
    }
    if(taskType==25&&[body hasPrefix:@"geometry_v2;;"])return TLinkFrameGuarded([&]{return TLinkHandleScreenGeometry(body);});
#include "FrameImageDispatchUnderTest.inc"
#include "FrameDispatchUnderTest.inc"
#ifdef TLINK_TEST_FRAME_OCR
#include "FrameOCRDispatchUnderTest.inc"
#endif
    return TLinkError(@"unsupported_fixture_task");
}
static bool POCPerformTouchFromRawData(const unsigned char *data,size_t bytes){(void)data;(void)bytes;return false;}
static void TLinkRecordLegacyTouchIndicatorEvents(NSString *payload,NSString *source){(void)payload;(void)source;}
#include "FrameScriptEntryUnderTest.inc"
static uint32_t frameId(NSString *reply){
    NSArray *parts=[reply componentsSeparatedByString:@";;"];
    return parts.count>1&&[parts[0] isEqual:@"0"]?uint32_t([parts[1] intValue]):0;
}
static uint32_t capture(NSString *options){return frameId(wire(TLinkFrameGuarded([&]{return TLinkHandleFrameCapture(options);})));}
static TLinkScriptSession *session(NSString *identifier){
    TLinkScriptSession *value=[TLinkScriptSession new];value.sessionId=identifier;assert(TLinkOpenScriptFrameRun(value,1));return value;
}
static void clearFrames(){(void)TLinkFrameGuarded([&]{return TLinkHandleFrameRelease(@"all");});}
static void initializeCapture(){
    CGColorSpaceRef color=CGColorSpaceCreateDeviceRGB();assert(color);
    CGContextRef context=CGBitmapContextCreate(nullptr,2,2,8,8,color,kCGImageAlphaPremultipliedLast|kCGBitmapByteOrder32Big);assert(context);
    CGImageRef image=CGBitmapContextCreateImage(context);assert(image);
    CGContextRelease(context);CGColorSpaceRelease(color);
    UIImage *owner=[UIImage new];owner.CGImage=image;
    captureFixture=[CaptureOutcome new];captureFixture.image=owner;
    captureFixture.width=2;captureFixture.height=2;captureFixture.bytesPerRow=8;
    captureFixture.rgbaData=[NSMutableData dataWithLength:16];
}
static void sdkImageCases(){
    using namespace TLinkJSSDK;
    @autoreleasepool{
        NSData *png=[[NSData alloc] initWithBase64EncodedString:@"iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFElEQVR4nGP4z8DAAMIM/////w8AH+4F+7C4l8kAAAAASUVORK5CYII=" options:0];
        auto a=session(@"sdk-image"),b=session(@"sdk-image-other");
        auto driver=TLinkSDKFrameDriver(a),otherDriver=TLinkSDKFrameDriver(b);
        assert(driver&&driver->image&&otherDriver&&otherDriver->image);
        auto run=std::make_shared<Image::Run>(driver->image),other=std::make_shared<Image::Run>(otherDriver->image);
        const auto baseline=sTLinkVisionMemory.stats().total;
        const auto legacyCount=sTLinkImages.count();
        const auto captures=captureCalls.load();
        const Image::Stop stop=[] {return Image::Code::OK;};
        const Image::Run::Producer produce=[&](const Image::Driver &d,Image::Payload &out,const Image::Stop &check){
            return d.decode(static_cast<const uint8_t *>(png.bytes),png.length,Image::Encoding::PNG,out,check);
        };
        const auto opened=run->open(produce,stop);
        assert(opened.code==Image::Code::OK&&opened.width==2&&opened.height==2);
        assert(sTLinkImages.count()==legacyCount&&sTLinkVisionMemory.stats().total>baseline&&captureCalls==captures);
        assert(other->close(opened.token).code==Image::Code::OwnerMismatch);
        assert(run->admitPublication(opened.token,stop)==Image::Code::OK);
        Image::Lease lease;assert(run->acquire(opened.token,lease,stop)==Image::Code::OK&&lease.value.format==Image::Format::RGBA);
        bool sawRed=false,sawGreen=false,sawBlue=false,sawWhite=false;
        for(size_t p=0;p<lease.value.length;p+=4){
            const auto *c=lease.value.bytes+p;assert(c[3]==255);
            sawRed|=c[0]==255&&c[1]==0&&c[2]==0;sawGreen|=c[0]==0&&c[1]==255&&c[2]==0;
            sawBlue|=c[0]==0&&c[1]==0&&c[2]==255;sawWhite|=c[0]==255&&c[1]==255&&c[2]==255;
        }
        assert(sawRed&&sawGreen&&sawBlue&&sawWhite);
        const auto frameBaseline=sTLinkVisionMemory.stats().frames;
        // ARC snapshots returned by the native frame adapters may survive store
        // removal until this pool drains. Check final charges after that boundary.
        @autoreleasepool{
        NSData *original=captureFixture.rgbaData;captureFixture.rgbaData=[NSData dataWithBytes:lease.value.bytes length:lease.value.length];
        Frame::Run frames(driver,run);const auto frame=frames.capture(5000,stop);
        captureFixture.rgbaData=original;assert(frame.code==Frame::Code::OK);
        Frame::ImagePlan plan;plan.region={0,0,2,2};plan.minScorePermille=1000;
        const auto matched=frames.matchImage(frame.token,lease,plan,stop);assert(matched.code==Frame::Code::OK&&matched.value.matched&&matched.value.scorePermille==1000);
        const auto crop=frames.crop(frame.token,{0,0,1,2},stop);assert(crop.code==Image::Code::OK&&crop.width==1&&crop.height==2);
        Image::Lease cropLease;assert(run->acquire(crop.token,cropLease,stop)==Image::Code::OK&&cropLease.origin==Image::Origin::Crop&&cropLease.originFrame==frame.token);
        assert(cropLease.value.bytes!=lease.value.bytes&&std::equal(cropLease.value.bytes,cropLease.value.bytes+4,lease.value.bytes)&&
            std::equal(cropLease.value.bytes+4,cropLease.value.bytes+8,lease.value.bytes+8));
        // Native screenshot encoder uses this retained RGBA frame, never another capture.
        Frame::ScreenshotPlan screenshot;screenshot.hasRegion=true;screenshot.region={0,0,1,2};
        const auto screenshotBaseline=sTLinkVisionMemory.stats().images;
        Frame::ScreenshotValue encoded;
        assert(driver->encodeScreenshot&&driver->validateScreenshot&&
            driver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::OK);
        assert(encoded.width==1&&encoded.height==2&&encoded.format==Frame::ScreenshotFormat::PNG&&encoded.charge&&
            encoded.bytes.size()>8&&encoded.bytes[0]==0x89&&encoded.bytes[1]=='P'&&encoded.bytes[2]=='N'&&encoded.bytes[3]=='G');
        NSData *pngOutput=[NSData dataWithBytes:encoded.bytes.data() length:encoded.bytes.size()];
        CGImageSourceRef pngSource=CGImageSourceCreateWithData((__bridge CFDataRef)pngOutput,nullptr);assert(pngSource);
        CGImageRef pngImage=CGImageSourceCreateImageAtIndex(pngSource,0,nullptr);assert(pngImage&&CGImageGetWidth(pngImage)==1&&CGImageGetHeight(pngImage)==2);
        CGImageRelease(pngImage);CFRelease(pngSource);
        assert(sTLinkVisionMemory.stats().images>screenshotBaseline);
        encoded=Frame::ScreenshotValue{};assert(sTLinkVisionMemory.stats().images==screenshotBaseline);
        screenshot.format=Frame::ScreenshotFormat::JPEG;screenshot.quality=85;screenshot.hasRegion=false;screenshot.region={};
        assert(driver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::OK&&encoded.width==2&&encoded.height==2&&
            encoded.bytes.size()>2&&encoded.bytes[0]==0xff&&encoded.bytes[1]==0xd8&&encoded.charge);
        encoded=Frame::ScreenshotValue{};assert(sTLinkVisionMemory.stats().images==screenshotBaseline);
        assert(otherDriver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::OwnerMismatch&&!encoded.charge);
        sdkFrameLicensed=NO;
        assert(driver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::LicenseRequired&&!encoded.charge);
        sdkFrameLicensed=YES;
        screenshot.hasRegion=true;screenshot.region={0,0,3,2};
        assert(driver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::InvalidArgument&&!encoded.charge);
        assert(captureCalls==captures+1);
        assert(frames.close(frame.token).code==Frame::Code::OK);
        screenshot.hasRegion=false;screenshot.region={};
        assert(driver->encodeScreenshot(frame.value,screenshot,encoded,stop)==Frame::Code::Expired&&!encoded.charge);
        assert(sTLinkVisionMemory.stats().images==screenshotBaseline);
        assert(run->localLease(cropLease)==Image::Code::OK&&frames.crop(frame.token,{0,0,1,1},stop).code==Frame::Code::Expired);
        assert(run->close(crop.token).code==Image::Code::OK);cropLease=Image::Lease{};
        lease=Image::Lease{};
        assert(!sTLinkFrames.count()&&sTLinkImages.count()==legacyCount);
        }
        assert(sTLinkVisionMemory.stats().frames==frameBaseline);
        assert(TLinkOpenScriptFrameRun(a,a.currentRun+1));
        assert(run->admitPublication(opened.token,stop)==Image::Code::ContextChanged);
        assert(run->open(produce,stop).code==Image::Code::ContextChanged);
        assert(run->close(opened.token).code==Image::Code::OK&&run->close(opened.token).already);
        assert(sTLinkVisionMemory.stats().total==baseline&&sTLinkImages.count()==legacyCount);
        auto next=TLinkSDKFrameDriver(a);Image::Run nextRun(next->image);
        sdkFrameLicensed=NO;assert(nextRun.open(produce,stop).code==Image::Code::LicenseRequired);sdkFrameLicensed=YES;
        const auto nextImage=nextRun.open(produce,stop);assert(nextImage.code==Image::Code::OK);
        nextRun.closeAll();assert(sTLinkVisionMemory.stats().total==baseline&&captureCalls==captures+1);
    }
}
static void sdkFrameCases(){
    using namespace TLinkJSSDK::Frame;
    @autoreleasepool{
        auto a=session(@"sdk-a"),b=session(@"sdk-b");
        const auto unrelated=frameId(TLinkScriptRunOwnedFrameTask(b,66,@"1;;1;;5000"));assert(unrelated);
        auto driver=TLinkSDKFrameDriver(a);assert(driver);Run run(driver);
        Stop stop=[]{return Code::OK;};Clock clock=fixtureNowMs;
        // Stop after worker admission but at main capture admission: no physical producer call.
        NativeValue skipped;unsigned polls=0;const auto beforeCapture=captureCalls.load();
        const auto refused=driver->capture(1000,skipped,[&]{return ++polls>=2?Code::Cancelled:Code::OK;});
        assert(refused==Code::Cancelled&&!skipped.id&&captureCalls==beforeCapture&&TLinkFrameForId(unrelated));
        NSData *oldPixels=captureFixture.rgbaData;
        const uint8_t pattern[]={11,22,33,255,44,55,66,255,77,88,99,255,100,111,122,255};
        captureFixture.rgbaData=[NSData dataWithBytes:pattern length:sizeof(pattern)];
        successFault=1; // Typed capture must never prepare a legacy response string.
        const auto made=run.capture(1000,stop,clock);successFault=0;
        assert(made.code==Code::OK&&made.value.format==Format::RGBA&&made.value.width==2&&made.value.height==2);
        assert(TLinkFrameForId(made.value.id)->owner.session=="sdk-a");
        assert(TLinkFrameForId(made.value.id).ownerGeneration==a.frameRunGeneration);
        captureFixture.rgbaData=oldPixels;
        const auto beforeReads=captureCalls.load(),beforeRender=renderCalls.load();
        const std::vector<TLinkJSSDK::Frame::Point> points={{1,1},{0,0},{1,1}};
        auto colors=run.pick(made.token,points,stop,clock);assert(colors.code==Code::OK&&colors.colors.size()==3);
        assert(colors.colors[0].red==100&&colors.colors[0].green==111&&colors.colors[0].blue==122&&colors.colors[1].red==11&&colors.colors[2].red==100);
        assert(run.pick(made.token,{{0,0},{2,0}},stop,clock).code==Code::InvalidArgument);
        NativeValue foreign=made.value;foreign.id=unrelated;std::vector<Color> withheld;
        assert(driver->pick(foreign,points,withheld,stop)==Code::OwnerMismatch&&withheld.empty());
        // S3q reads immutable G1 metadata only. Held pixel bytes may be absent
        // without forcing materialization or an unrelated live observation.
        TLinkScreenGeometry::Snapshot geometry;
        {
            TLinkFrameObject *held=TLinkFrameForId(made.value.id);assert(held);
            const auto original=held->geometry;NSData *heldPixels=held.rgbaData;held.rgbaData=nil;
            assert(driver->describeGeometry(made.value,geometry,stop)==Code::OK);
            held.rgbaData=heldPixels;
            assert(geometry.captured&&geometry.pixels.width==2&&geometry.pixels.height==2&&
                geometry.generation==original.generation&&geometry.observedMs==original.observedMs&&
                TLinkScreenGeometry::equal(geometry.sample,original.sample)&&geometry.contextStable==original.contextStable&&
                geometry.uiMappingVerified==original.uiMappingVerified&&geometry.captureOrientation==original.captureOrientation);
        }
        TLinkScreenGeometry::Snapshot withheldGeometry;
        assert(driver->describeGeometry(foreign,withheldGeometry,stop)==Code::OwnerMismatch&&!withheldGeometry.captured);
        NativeValue wrongGeometry=made.value;wrongGeometry.width=1;
        assert(driver->describeGeometry(wrongGeometry,withheldGeometry,stop)==Code::ContextChanged&&!withheldGeometry.captured);
        assert(driver->describeGeometry(made.value,withheldGeometry,[]{return Code::Cancelled;})==Code::Cancelled&&!withheldGeometry.captured);
        FindPlan search;search.region={0,0,2,2};search.color={100,111,122};Match hit;
        const auto found=run.findColor(made.token,search,stop,clock);assert(found.code==Code::OK&&found.value.matched&&found.value.point.x==1&&found.value.point.y==1);
        search.step=2;const auto missing=run.findColor(made.token,search,stop,clock);assert(missing.code==Code::OK&&!missing.value.matched);
        ColorsPlan sample;sample.points={{1,1,100,111,122},{0,0,11,22,33}};
        auto confirmed=run.isColors(made.token,sample,stop,clock);assert(confirmed.code==Code::OK&&confirmed.value.matched);
        sample.points[0].red=255;auto mismatch=run.isColors(made.token,sample,stop,clock);assert(mismatch.code==Code::OK&&!mismatch.value.matched);
        sample.points.back().x=2;assert(run.isColors(made.token,sample,stop,clock).code==Code::InvalidArgument);
        assert(driver->find(foreign,search,hit,stop)==Code::OwnerMismatch&&!hit.matched);
        MultiPlan multi;multi.region={1,1,1,1};multi.points={{0,0,100,111,122},{-1,-1,11,22,33}};
        const auto anchor=run.findMultiColor(made.token,multi,stop,clock);
        assert(anchor.code==Code::OK&&anchor.value.matched&&anchor.value.point.x==1&&anchor.value.point.y==1);
        multi.points[1].red=255;const auto multiMiss=run.findMultiColor(made.token,multi,stop,clock);assert(multiMiss.code==Code::OK&&!multiMiss.value.matched);
        multi.points[1].dx=-2;assert(run.findMultiColor(made.token,multi,stop,clock).code==Code::InvalidArgument);
        MultiMatch withheldMulti;multi.points[1].dx=-1;assert(driver->findMulti(foreign,multi,withheldMulti,stop)==Code::OwnerMismatch&&!withheldMulti.matched);
        assert(captureCalls==beforeReads&&renderCalls==beforeRender);
        sdkFrameLicensed=NO;const auto denied=run.capture(1000,stop,clock);assert(denied.code==Code::LicenseRequired);
        assert(run.pick(made.token,points,stop,clock).code==Code::LicenseRequired);
        assert(driver->describeGeometry(made.value,withheldGeometry,stop)==Code::LicenseRequired&&!withheldGeometry.captured);
        assert(run.close(made.token).code==Code::OK&&!TLinkFrameForId(made.value.id)&&TLinkFrameForId(unrelated));
        sdkFrameLicensed=YES;
        const auto older=run.capture(1000,stop,clock);assert(older.code==Code::OK);
        assert(TLinkOpenScriptFrameRun(a,2));assert(run.capture(1000,stop,clock).code==Code::ContextChanged);
        assert(run.pick(older.token,points,stop,clock).code==Code::ContextChanged);
        assert(driver->describeGeometry(older.value,withheldGeometry,stop)==Code::ContextChanged&&!withheldGeometry.captured);
        assert(run.close(older.token).code==Code::OK&&TLinkFrameForId(unrelated));
        auto nextDriver=TLinkSDKFrameDriver(a);Run next(nextDriver);const auto nextFrame=next.capture(1000,stop,clock);assert(nextFrame.code==Code::OK);
        unsigned readPolls=0;std::vector<Color> noPrefix;
        const auto evicted=nextDriver->pick(nextFrame.value,points,noPrefix,[&]{
            if(++readPolls==4){sTLinkFrames.release(nextFrame.value.id,false);}
            return Code::OK;
        });
        assert(evicted==Code::Expired&&noPrefix.empty()&&TLinkFrameForId(unrelated));
        const auto finalFrame=next.capture(1000,stop,clock);assert(finalFrame.code==Code::OK);
        unsigned finalPolls=0;const auto finalStatus=nextDriver->validatePick(finalFrame.value,[&]{
            if(++finalPolls==3){sTLinkFrames.release(finalFrame.value.id,false);}
            return Code::OK;
        });
        assert(finalStatus==Code::Expired&&TLinkFrameForId(unrelated));
        const auto scanFrame=next.capture(1000,stop,clock);assert(scanFrame.code==Code::OK);
        unsigned scanPolls=0;Match noHit;const auto scanStatus=nextDriver->find(scanFrame.value,search,noHit,[&]{
            if(++scanPolls==4){sTLinkFrames.release(scanFrame.value.id,false);}
            return Code::OK;
        });
        assert(scanStatus==Code::Expired&&!noHit.matched&&TLinkFrameForId(unrelated));
        assert(next.close(nextFrame.token).code==Code::OK);
        const auto geometryFrame=next.capture(1000,stop,clock);assert(geometryFrame.code==Code::OK);
        unsigned geometryPolls=0;
        assert(nextDriver->describeGeometry(geometryFrame.value,withheldGeometry,[&]{
            if(++geometryPolls==2)sTLinkFrames.release(geometryFrame.value.id,false);
            return Code::OK;
        })==Code::Expired&&!withheldGeometry.captured&&TLinkFrameForId(unrelated));
        next.closeAll();assert(sTLinkFrames.count()==1);run.closeAll();
        TLinkReleaseScriptFrameOwner(b,YES,NO);assert(sTLinkFrames.count()==0);
    }
    assert(sTLinkVisionMemory.stats().frames==0);
}
static void lifetimeCases(){
    @autoreleasepool{
        const uint32_t identifier=capture(@"1;;1;;5000");assert(identifier);
        TLinkFrameObject *held=TLinkFrameForId(identifier);assert(held);
        assert(held.frameId==identifier);
        assert(held.createdAtMs==wall&&held.createdMonoMs==mono.load());
        const size_t charged=sTLinkVisionMemory.stats().frames;assert(charged>=32);
        wall=1;assert(!TLinkFrameTooOld(held,1,nullptr));
        wall=UINT64_MAX/2;assert(!TLinkFrameTooOld(held,1,nullptr));
        mono+=5000;
        assert(TLinkFrameTooOld(held,0,nullptr)&&!TLinkFrameForId(identifier));
        assert(sTLinkVisionMemory.stats().frames==charged); // ARC reader survives store retirement.
        held=nil;
    }
    assert(sTLinkVisionMemory.stats().frames==0);
    mono+=10000;wall=5000;
    @autoreleasepool{
        const uint32_t identifier=capture(@"1;;0;;5000");assert(identifier);
        TLinkFrameObject *value=TLinkFrameForId(identifier);value.rgbaData=nil;
        NSString *error=nil;const unsigned before=renderCalls;
        mono+=5000;assert(!TLinkEnsureFrameRGBA(value,&error)&&renderCalls==before);
        clearFrames();
    }
    assert(sTLinkVisionMemory.stats().frames==0);
}
static void ownerCases(){
    mono+=10000;TLinkScriptSession *a=session(@"a"),*b=session(@"b");
    @autoreleasepool{
        const uint32_t aId=frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;1;;5000"));
        const uint32_t bId=frameId(TLinkScriptRunOwnedFrameTask(b,66,@"1;;1;;5000"));assert(aId&&bId);
        assert(TLinkFrameForId(aId)->owner.session=="a"&&TLinkFrameForId(bId)->owner.session=="b");
        NSString *refused=wire(TLinkHandleFrameRelease(@"owned"));assert([refused containsString:@"frame_owner_required"]);
        a.stopRequested=YES;
        __weak TLinkScriptSession *weakSession=a;NSMutableDictionary *device=[NSMutableDictionary dictionary];
#include "FrameOwnedBindingUnderTest.inc"
        NSDictionary *(^release)(void)=(NSDictionary *(^)(void))device[@"releaseOwnedFrames"];
        NSDictionary *reply=release();assert([reply[@"ok"] boolValue]);
        assert(!TLinkFrameForId(aId)&&TLinkFrameForId(bId));
        (void)TLinkHandleFrameRelease(@"scoped");assert(sTLinkFrames.count()==0); // Legacy alias stays global.
    }
    assert(sTLinkVisionMemory.stats().frames==0);
    a.stopRequested=NO;a.frameRunOpen=YES;closeDuringCapture=true;advanceRunDuringCapture=true;
    NSString *late=TLinkScriptRunOwnedFrameTask(a,66,@"1;;1;;5000");
    assert([late containsString:@"frame_cancelled"]&&sTLinkFrames.count()==0);
    closeDuringCapture=false;advanceRunDuringCapture=false;
    assert(frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;1;;5000")));
    TLinkReleaseScriptFrameOwner(a,YES,YES);assert(sTLinkFrames.count()==0);
    for(unsigned fault=1;fault<=2;++fault){
        assert(TLinkOpenScriptFrameRun(a,a.currentRun));
        scopeFault=fault;
        NSString *failure=TLinkScriptRunOwnedFrameTask(a,66,@"1;;1;;5000");
        assert([failure containsString:@"frame_processing_failed"]&&!sTLinkFrameRequestOwner);
    }
    scopeFault=0;a.frameRunOpen=YES;nestedSession=b;b.frameRunOpen=YES;
    scopeFault=3;assert(frameId(TLinkScriptRunOwnedFrameTask(a,66,@"1;;1;;5000")));
    assert(!sTLinkFrameRequestOwner&&sTLinkFrames.count()==2);clearFrames();nestedSession=nil;
    FailingFrameSession *faulty=[FailingFrameSession new];[faulty setSessionId:@"faulty"];assert(TLinkOpenScriptFrameRun(faulty,1));
    assert(frameId(TLinkScriptRunOwnedFrameTask(faulty,66,@"1;;1;;5000")));
    faulty.failIdentity=YES;
    assert(TLinkReleaseScriptFrameOwner(faulty,YES,NO)==NSNotFound&&!faulty.frameRunOpen);
    faulty.failIdentity=NO;
    assert(TLinkReleaseScriptFrameOwner(faulty,YES,NO)==1&&sTLinkFrames.count()==0);
    TLinkScriptSession *invalid=session(@"");
    assert(!frameId(TLinkScriptRunOwnedFrameTask(invalid,66,@"1;;1;;5000"))&&sTLinkFrames.count()==0);
}
static void faultAndTimerCases(){
    mono+=10000;clearFrames();
    const unsigned before=captureCalls;
    {
        auto cancellation=std::make_shared<TLinkNativeCancellation>();cancellation->cancel();
        TLinkNativeBudgetScope scope(std::make_shared<TLinkNativeBudget>(cancellation,0,1024));
        assert(!capture(@"1;;1;;5000")&&captureCalls==before);
    }
    const uint64_t valid=mono.load();mono=UINT64_MAX;assert(!capture(@"1;;1;;5000")&&captureCalls==before);mono=valid;
    captureFixture.width=INT_MAX;assert(!capture(@"1;;1;;5000"));captureFixture.width=2;
    @autoreleasepool{
        captureFixture.rgbaData=nil;
        for(unsigned fault=1;fault<=2;++fault){renderFault=fault;assert(!capture(@"1;;1;;5000"));}
        renderFault=0;captureFixture.rgbaData=[NSMutableData dataWithLength:16];
    }
    assert(sTLinkVisionMemory.stats().frames==0);
    {
        auto full=sTLinkVisionMemory.reserve(TLinkImageKind::Frame,96*1024*1024);assert(full);
        assert(!capture(@"1;;1;;5000")&&sTLinkFrames.count()==0);
    }
    NSString *ns=wire(TLinkFrameGuarded([]()->NSData *{TLinkImageWork work(sTLinkVisionCompute);[NSException raise:@"fixture" format:@"render"];return nil;}));
    NSString *cpp=wire(TLinkFrameGuarded([]()->NSData *{TLinkImageWork work(sTLinkVisionCompute);throw std::runtime_error("render");}));
    assert([ns containsString:@"frame_processing_failed"]&&[cpp containsString:@"frame_processing_failed"]);
    {TLinkImageWork first(sTLinkVisionCompute),second(sTLinkVisionCompute);assert(first&&second);}
    @autoreleasepool{
        assert(capture(@"1;;1;;5"));mono+=6;
    }
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(sTLinkFrames.count()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    assert(sTLinkFrames.count()==0); // No lookup or next task is needed to expire it.
    mono=UINT64_MAX-2;
    @autoreleasepool{assert(capture(@"1;;1;;5000"));mono=UINT64_MAX;}
    const auto saturatedDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(sTLinkFrames.count()&&std::chrono::steady_clock::now()<saturatedDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    assert(sTLinkFrames.count()==0); // UINT64_MAX expiry is not an empty-store sentinel.
}
static void productionCancellationCases(){
    mono=1000000;clearFrames();TLinkScriptSession *a=session(@"production");effectSession=a;
    const unsigned before=captureCalls;
    a.stopRequested=YES;
    assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&captureCalls==before);
    a.stopRequested=NO;
    stopDuringCapture=true;
    assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    stopDuringCapture=false;a.stopRequested=NO;captureFixture.rgbaData=nil;
    stopDuringRender=true;
    assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    stopDuringRender=false;a.stopRequested=NO;captureFixture.rgbaData=[NSMutableData dataWithLength:16];
    stopDuringSuccess=true;
    assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    stopDuringSuccess=false;a.stopRequested=NO;
    @autoreleasepool{
        NSDictionary *created=TLinkScriptTaskResult(a,66,@"1;;1;;5000");assert([created[@"ok"] boolValue]);
        const auto identifier=frameId(created[@"raw"]);assert(identifier);
        pixelReads=0;stopAtPixel=1;
        NSString *body=[NSString stringWithFormat:@"%u;;pick_many;;0,0|1,1;;pixel;;0",identifier];
        assert(![TLinkScriptTaskResult(a,69,body)[@"ok"] boolValue]&&pixelReads==1);
        a.stopRequested=NO;pixelReads=0;
        body=[NSString stringWithFormat:@"%u;;pick_many,0:0|1:1@@pick_many,0:0;;pixel;;0;;0",identifier];
        assert(![TLinkScriptTaskResult(a,70,body)[@"ok"] boolValue]&&pixelReads==1);
        stopAtPixel=0;a.stopRequested=NO;
        stopDuringSuccess=true;
        body=[NSString stringWithFormat:@"%u;;pick;;0;;0;;pixel;;0",identifier];
        assert(![TLinkScriptTaskResult(a,69,body)[@"ok"] boolValue]);
        stopDuringSuccess=false;
        // Cleanup bypasses cancellation even through the real TaskResult adapter.
        assert([TLinkScriptTaskResult(a,67,@"all")[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    }
    a.stopRequested=NO;
    {
        auto cancellation=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancellation,0,4096,false,true);
        TLinkNativeBudgetScope budget(parent);cancellation->cancel();
        const unsigned count=captureCalls;
        assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&captureCalls==count);
        assert(TLinkCurrentNativeBudget()==parent&&parent->response().empty());
        assert([TLinkScriptTaskResult(a,67,@"scoped")[@"ok"] boolValue]);
    }
    {
        auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,4096);
        TLinkNativeBudgetScope budget(parent);const unsigned count=captureCalls;
        assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&captureCalls==count);
    }
    {
        cancelInCapture=std::make_shared<TLinkNativeCancellation>();
        auto parent=std::make_shared<TLinkNativeBudget>(cancelInCapture,0,4096);
        TLinkNativeBudgetScope budget(parent);
        assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]&&sTLinkFrames.count()==0);
        assert(TLinkCurrentNativeBudget()==parent);cancelInCapture.reset();
    }
    // Request is genuinely in flight on another thread when its run is closed.
    captureEntered=dispatch_semaphore_create(0);captureResume=dispatch_semaphore_create(0);
    __strong NSDictionary *late=nil;
    std::thread old([&]{@autoreleasepool{late=TLinkScriptTaskResult(a,66,@"1;;1;;5000");}});
    assert(dispatch_semaphore_wait(captureEntered,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);
    const uint64_t generation=a.frameRunGeneration;
    TLinkReleaseScriptFrameOwner(a,YES,NO);assert(TLinkOpenScriptFrameRun(a,a.currentRun));
    assert(a.frameRunGeneration>generation); // Same numeric run, different generation.
    dispatch_semaphore_signal(captureResume);old.join();captureEntered=nil;captureResume=nil;
    assert(![late[@"ok"] boolValue]&&sTLinkFrames.count()==0);
    assert([TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]);
    clearFrames();a.frameRunGeneration=UINT64_MAX;
    assert(!TLinkOpenScriptFrameRun(a,2)&&!a.frameRunOpen);
    effectSession=nil;
}
static void matchingCancellationCases(){
    mono+=10000;MatchingFrameSession *a=[MatchingFrameSession new];a.sessionId=@"matcher";assert(TLinkOpenScriptFrameRun(a,1));
    @autoreleasepool{
        const auto identifier=frameId(TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"raw"]);assert(identifier);
        TLinkFrameObject *frame=TLinkFrameForId(identifier);
        MatchingFrameData *pixels=[MatchingFrameData new];pixels.backing=frame.rgbaData;pixels.session=a;frame.rgbaData=pixels;
        const uint32_t templ=frameId(TLinkScriptTaskResult(a,48,@"1;;0;;0;;2;;2")[@"raw"]);assert(templ);
        NSString *body=[NSString stringWithFormat:@"%u;;%u;;0;;0;;2;;2;;0.9;;1;;1;;1;;0;;pixel;;0",identifier,templ];
        NSDictionary *result=TLinkScriptTaskResult(a,68,body);
        assert(![result[@"ok"] boolValue]&&a.probes>=a.stopAfter&&a.stopRequested);
        a.stopAfter=0;clearFrames();sTLinkImages.release(0,true);
    }
    assert(sTLinkVisionMemory.stats().total==0);
}
static void publicationCases(){
    mono+=10000;clearFrames();TLinkScriptSession *a=session(@"publication");effectSession=a;
    @autoreleasepool{
        uint32_t identifiers[4];
        for(auto &identifier:identifiers){identifier=frameId(TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"raw"]);assert(identifier);}
        TLinkFrameObject *reader=TLinkFrameForId(identifiers[0]);
        const size_t baseline=sTLinkVisionMemory.stats().frames,oneFrame=reader->payloadCharge->bytes();
        assert(oneFrame&&baseline==4*oneFrame);
        auto check=[&]{assert(sTLinkFrames.count()==4);for(auto identifier:identifiers)assert(TLinkFrameForId(identifier));assert(sTLinkVisionMemory.stats().frames==baseline);};
        {
            auto full=sTLinkVisionMemory.reserve(TLinkImageKind::Frame,96*1024*1024-baseline);assert(full);
            assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]);
            for(auto identifier:identifiers)assert(TLinkFrameForId(identifier));
        }
        check();captureFixture.rgbaData=nil;
        for(unsigned fault=1;fault<=3;++fault){
            renderFault=fault;assert(![TLinkScriptTaskResult(a,66,@"1;;1;;1")[@"ok"] boolValue]);renderFault=0;check();
        }
        captureFixture.rgbaData=[NSMutableData dataWithLength:16];
        for(unsigned fault=1;fault<=4;++fault){
            successFault=fault;
            assert(![TLinkScriptTaskResult(a,66,@"1;;1;;1")[@"ok"] boolValue]);
            successFault=0;check();
        }
        stopDuringSuccess=true;
        assert(![TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"ok"] boolValue]);
        stopDuringSuccess=false;a.stopRequested=NO;check();
        const auto next=frameId(TLinkScriptTaskResult(a,66,@"1;;1;;5000")[@"raw"]);assert(next);
        assert(!TLinkFrameForId(identifiers[0])&&reader&&sTLinkVisionMemory.stats().frames==baseline+oneFrame);
        clearFrames();reader=nil;
    }
    assert(sTLinkVisionMemory.stats().total==0);effectSession=nil;
    // Concurrent requests use the actual two-slot admission and bounded store.
    std::vector<std::thread> workers;
    for(unsigned worker=0;worker<8;++worker)workers.emplace_back([worker]{@autoreleasepool{
        TLinkScriptSession *owner=session([NSString stringWithFormat:@"parallel-%u",worker]);
        for(unsigned n=0;n<64;++n){@autoreleasepool{
            NSDictionary *result=TLinkScriptTaskResult(owner,66,@"1;;1;;5000");
            assert([result[@"ok"] boolValue]||[result[@"raw"] containsString:@"image_compute_busy"]);
        }}
    }});
    for(auto &worker:workers){worker.join();}
    clearFrames();
    assert(sTLinkVisionMemory.stats().total==0);
}
#include "trollstore-frame-image-transaction-runtime-fixture.inc"
#ifdef TLINK_TEST_FRAME_OCR
#include "trollstore-ocr-frame-runtime-fixture.inc"
#endif
#include "screen-geometry-troll-runtime-fixture.inc"
#include "screen-describe-troll-runtime-fixture.inc"
#include "system-status-troll-runtime-fixture.inc"
#include "device-settings-troll-runtime-fixture.inc"
int main(int argc,char *argv[]){@autoreleasepool{
#ifdef TLINK_TEST_FRAME_OCR
    a1Executable=[NSString stringWithUTF8String:argv[0]];
    if(argc==2&&strcmp(argv[1],"--tesseract-ocr-worker")==0)return A1WorkerMain();
    if(argc==2&&strcmp(argv[1],"--sdk-tesseract-ocr-worker")==0)return A1WorkerMain(true);
#else
    (void)argc;(void)argv;
#endif
    initializeCapture();TLinkEnsureVisionStores();sdkImageCases();sdkFrameCases();lifetimeCases();ownerCases();
    productionCancellationCases();matchingCancellationCases();publicationCases();imageTransactionCases();faultAndTimerCases();
#ifdef TLINK_TEST_FRAME_OCR
    ocrFrameCases();
#endif
    trollGeometryCases();
    trollDescribeCases();
    trollSystemStatusCases();
    trollDeviceSettingsCases();
    clearFrames();sTLinkImages.release(0,true);
    dispatch_semaphore_t stopped=dispatch_semaphore_create(0);
    dispatch_source_t timer=sTLinkFrameExpiryTimer;
    dispatch_source_set_cancel_handler(timer,^{dispatch_semaphore_signal(stopped);});
    @synchronized([TLinkFrameObject class]){sTLinkFrameExpiryTimer=nil;}
    dispatch_source_cancel(timer);
    assert(dispatch_semaphore_wait(stopped,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);
    captureFixture=nil;
}assert(sTLinkVisionMemory.stats().total==0);
    puts("TrollStore frame Foundation passed: production session/TaskResult/entry/frame dispatch, real native parent budgets, session/run/generation stop in capture/materialization/SAD/color/batch/final response, transactional count eviction and full-budget/render/TTL/response-fault refusal, held readers, concurrent admission, legacy/owned cleanup and real GCD expiry. UIKit capture/device qualification pending; A1 worker fixture runs separately when enabled.");
}
