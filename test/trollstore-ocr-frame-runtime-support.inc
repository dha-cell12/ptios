#include "../shared/TLinkOCRFrameIO.h"
#include <spawn.h>
#include <sys/resource.h>
extern char **environ;
static NSString *a1Executable;
static unsigned a1PrepareFault=0,a1TransportFault=0;
static bool a1FinalCancel=false;
static std::shared_ptr<TLinkNativeCancellation> a1Cancellation;
static NSString *TLinkCurrentStreamdExecutablePath(){return a1Executable;}
static NSString *TLinkCleanPayload(NSString *value){return [value stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];}
static NSString *TLinkBase64String(NSString *value){return [[value dataUsingEncoding:NSUTF8StringEncoding] base64EncodedStringWithOptions:0];}
static NSArray<NSString *> *TLinkAvailableTesseractLanguages(){return @[@"eng",@"vie"];}
// Only the opaque vendor engine is replaced. All frame lookup, crop/draw,
// descriptor transport, process spawning/waiting, stop and response parsing are
// compiled from the current production adapter, in both parent and child.
static NSData *TLinkRunTrueTesseractOCR(UIImage *image,NSString *lang,int oem,int psm,NSString *whitelist,int scale,uint64_t age,double prepare,int threshold=0,bool sdkManaged=false){
    if(sdkManaged){
        assert(oem==1);
        const char *fault=getenv("TLINK_A1_FIXTURE_MANAGED_OCR");
        if(fault)return TLinkError([NSString stringWithUTF8String:fault]);
    }
    CFDataRef data=CGDataProviderCopyData(CGImageGetDataProvider(image.CGImage));assert(data&&CFDataGetLength(data)>0);
    const unsigned first=CFDataGetBytePtr(data)[0];CFRelease(data);
    NSString *text=[NSString stringWithFormat:@"FRAME %c tiếng Việt 🚦 %@ %@",first,lang,whitelist];
    return TLinkSuccess([NSString stringWithFormat:@"%@;;98.25;;%llu;;0.125;;%.3f;;1.000;;tesseract_init_source=fixture:%d:%d:%d:%d:%zu:%zu",
        TLinkBase64String(text),(unsigned long long)age,prepare,oem,psm,scale,threshold,CGImageGetWidth(image.CGImage),CGImageGetHeight(image.CGImage)]);
}
static void A1DrawImage(CGContextRef context,CGRect region,CGImageRef image){
    CGContextDrawImage(context,region,image);
    if(a1PrepareFault==1)a1Cancellation->cancel();
    if(a1PrepareFault==2)mono+=1001;
    if(a1PrepareFault==3)[NSException raise:@"fixture" format:@"prepare"];
    if(a1PrepareFault==4)throw std::runtime_error("prepare");
    if(a1PrepareFault==6)sTLinkFrames.release(0,true);
    if(a1PrepareFault==7){
        a1PrepareFault=0;
        for(unsigned i=0;i<4;++i)assert([wire(TLinkHandleFrameCapture(@"1;;0;;5000")) hasPrefix:@"0;;"]);
    }
}
static CGContextRef A1BitmapContext(void *data,size_t width,size_t height,size_t bits,size_t row,CGColorSpaceRef color,uint32_t info){
    if(a1PrepareFault==5)return nullptr;
    return CGBitmapContextCreate(data,width,height,bits,row,color,info);
}
namespace TLinkOCRFrameTransport {
template<class Stop>bool A1ReadAll(int fd,void *bytes,size_t length,uint64_t offset,Stop stop){
    const bool result=readAll(fd,bytes,length,offset,stop);
    if(a1FinalCancel&&fd>=200&&offset==0&&length!=HeaderBytes)a1Cancellation->cancel();
    return result;
}
template<class Stop>bool A1WriteAll(int fd,const void *bytes,size_t length,Stop stop){
    if(fd>=200&&a1TransportFault){
        if(a1TransportFault==1)a1Cancellation->cancel();
        else (void)::write(fd,bytes,std::min<size_t>(length,1));
        return false;
    }
    return writeAll(fd,bytes,length,stop);
}
}
#define CGContextDrawImage A1DrawImage
#define CGBitmapContextCreate A1BitmapContext
#define readAll A1ReadAll
#define writeAll A1WriteAll
#include "FrameOCRUnderTest.inc"
#undef writeAll
#undef readAll
#undef CGBitmapContextCreate
#undef CGContextDrawImage
static int A1WorkerMain(bool sdkManaged=false){
    const char *mode=getenv("TLINK_A1_FIXTURE_WORKER");
    if(mode&&strcmp(mode,"hang")==0){for(;;)pause();}
    if(mode&&strcmp(mode,"crash")==0){raise(SIGKILL);return 70;}
    if(mode&&strcmp(mode,"bad")==0){const char text[]="0;;broken\r\n";(void)write(TLinkOCRFrameTransport::OutputFD,text,sizeof(text)-1);return 0;}
    if(mode&&strcmp(mode,"large")==0){return ftruncate(TLinkOCRFrameTransport::OutputFD,TLinkOCRFrameTransport::MaxResult+1)?71:0;}
    if(mode&&strcmp(mode,"empty")==0)return 0;
    return sdkManaged?TLinkRunSDKTesseractOCRWorker():TLinkRunTesseractOCRWorker();
}
