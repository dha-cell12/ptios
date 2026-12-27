// Root native SDK capture via existing typed storage. No task wire or unscoped release.
#include "../../shared/jsruntime/TLinkJSFrameCore.h"
#include "../../shared/TLinkNativeFrameCapture.h"
#include "../../shared/TLinkNativeFrameRelease.h"
#include "../../shared/TLinkNativeBudget.h"
#include "../../shared/TLinkScreenGeometry.h"
// Image.h undefines Objective-C YES/NO for OpenCV; keep this seam typed.
extern bool captureStoredFrame(const TLinkNativeFrameCaptureRequest &,uint32_t &,TLinkNativeFrameCaptureValue &,NSError **);
extern size_t releaseStoredFrames(const TLinkNativeFrameReleaseRequest &);
extern TLinkJSSDK::Frame::Code validateSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::Stop &);
extern TLinkJSSDK::Frame::Code readSDKOwnedRootFramePixels(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const std::vector<TLinkJSSDK::Frame::Point> &,
    std::vector<TLinkJSSDK::Frame::Color> &,const TLinkJSSDK::Frame::Stop &);
extern TLinkJSSDK::Frame::Code findSDKOwnedRootFrameColor(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::FindPlan &,TLinkJSSDK::Frame::Match &,const TLinkJSSDK::Frame::Stop &);
extern TLinkJSSDK::Frame::Code testSDKOwnedRootFrameColors(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::ColorsPlan &,bool &,const TLinkJSSDK::Frame::Stop &);
extern TLinkJSSDK::Frame::Code findSDKOwnedRootFrameMultiColor(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::MultiPlan &,TLinkJSSDK::Frame::MultiMatch &,const TLinkJSSDK::Frame::Stop &);
extern TLinkJSSDK::Image::Code decodeSDKOwnedRootImage(const uint8_t *,size_t,TLinkJSSDK::Image::Encoding,
    TLinkJSSDK::Image::Payload &,const TLinkJSSDK::Image::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootImageAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(48,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
static TLinkJSSDK::Frame::Code TLinkSDKRootFrameAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        NSString *denial=nil;
        return TLinkRootfullLicenseTaskAllowed(19,&denial)&&TLinkRootfullLicenseTaskAllowed(66,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
static TLinkJSSDK::Frame::Code TLinkSDKRootFramePickAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        NSString *denial=nil;const auto code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
        return TLinkRootfullLicenseTaskAllowed(69,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
extern TLinkJSSDK::Frame::Code matchSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Image::Payload &,const TLinkJSSDK::Frame::ImagePlan &,
    TLinkJSSDK::Frame::ImageMatch &,const TLinkJSSDK::Frame::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootMatchAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        NSString *denial=nil;
        Code code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
        code=TLinkSDKRootImageAuthority();if(code!=Code::OK)return code;
        return TLinkRootfullLicenseTaskAllowed(68,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
extern TLinkJSSDK::Frame::Code cropSDKOwnedRootFrameImage(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::Region &,TLinkJSSDK::Image::Payload &,const TLinkJSSDK::Frame::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootCropAuthority(){
    using TLinkJSSDK::Frame::Code;
    const Code code=TLinkSDKRootFrameAuthority();
    return code==Code::OK?TLinkSDKRootImageAuthority():code;
}
extern bool TLinkSDKFrameOCRAvailable();
extern TLinkJSSDK::Frame::Code ocrSDKOwnedRootFrame(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::OCRPlan &,TLinkJSSDK::Frame::OCRValue &,const TLinkJSSDK::Frame::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootOCRAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        if(!TLinkSDKFrameOCRAvailable())return Code::Unsupported;
        const Code code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(91,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
extern TLinkJSSDK::Frame::Code encodeSDKOwnedRootFrameScreenshot(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,const TLinkJSSDK::Frame::ScreenshotPlan &,TLinkJSSDK::Frame::ScreenshotValue &,const TLinkJSSDK::Frame::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootScreenshotAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        const Code code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(29,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
extern TLinkJSSDK::Frame::Code describeSDKOwnedRootFrameGeometry(const TLinkNativeFrameCaptureRequest &,
    const TLinkJSSDK::Frame::NativeValue &,TLinkScreenGeometry::Snapshot &,const TLinkJSSDK::Frame::Stop &);
static TLinkJSSDK::Frame::Code TLinkSDKRootDescribeAuthority(){
    using TLinkJSSDK::Frame::Code;
    @try{
        const Code code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
        NSString *denial=nil;return TLinkRootfullLicenseTaskAllowed(25,&denial)?Code::OK:Code::LicenseRequired;
    }@catch(__unused NSException *exception){return Code::BackendUnavailable;}
}
static TLinkJSSDK::Frame::DriverPtr TLinkSDKRootFrameDriver(const std::string &run){
    using namespace TLinkJSSDK::Frame;
    if(run.empty()||run.size()>96)return {};
    // RuntimeCore's per-run UUID is native-only, not an owner selected by a script.
    TLinkNativeFrameCaptureRequest owner;owner.sessionId=run;owner.runId=run;owner.runtime="sdk-v2-rootnative";
    auto driver=std::make_shared<Driver>();driver->platform=Platform::Rootfull;
    driver->authorize=TLinkSDKRootFrameAuthority;
    driver->capture=[owner](uint32_t ttl,NativeValue &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
            if([Screen isKeeping])return Code::ContextChanged;
            auto request=owner;request.gray=false;request.bgra=true;request.ttlMs=ttl;
            TLinkNativeFrameCaptureValue value;NSError *error=nil;
            const bool ok=captureStoredFrame(request,out.id,value,&error);
            code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFrameAuthority();if(code!=Code::OK)return code;
            if([Screen isKeeping])return Code::ContextChanged;
            if(!ok||out.id!=value.id||!value.hasBGRA)return Code::BackendUnavailable;
            out.width=value.width;out.height=value.height;out.format=Format::BGRA;return Code::OK;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->release=[owner](uint32_t frameId)->int{
        if(!frameId)return -1;
        @try{try{
            auto cleanup=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(2),512,true);
            TLinkNativeBudgetScope scope(cleanup);
            TLinkNativeFrameReleaseRequest request;request.frameId=frameId;request.scoped=true;
            request.sessionId=owner.sessionId;request.runId=owner.runId;request.runtime=owner.runtime;
            return releaseStoredFrames(request)?1:0;
        }catch(...){return -1;}}
        @catch(__unused NSException *exception){return -1;}
    };
    driver->authorizePick=TLinkSDKRootFramePickAuthority;
    driver->pick=[owner](const NativeValue &expected,const std::vector<TLinkJSSDK::Frame::Point> &points,std::vector<Color> &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code!=Code::OK)return code;
            std::vector<Color> pending;code=readSDKOwnedRootFramePixels(owner,expected,points,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out.swap(pending);}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->validatePick=[owner](const NativeValue &expected,const Stop &stop)->Code{
        @try{try{
            Code code=TLinkSDKRootFramePickAuthority();if(code!=Code::OK)return code;
            return validateSDKOwnedRootFrame(owner,expected,stop);
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeScan=TLinkSDKRootFramePickAuthority;
    driver->find=[owner](const NativeValue &expected,const FindPlan &plan,Match &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code!=Code::OK)return code;
            Match pending;code=findSDKOwnedRootFrameColor(owner,expected,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=pending;}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->testColors=[owner](const NativeValue &expected,const ColorsPlan &plan,bool &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code!=Code::OK)return code;
            bool pending=false;code=testSDKOwnedRootFrameColors(owner,expected,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=pending;}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->findMulti=[owner](const NativeValue &expected,const MultiPlan &plan,MultiMatch &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code!=Code::OK)return code;
            MultiMatch pending;code=findSDKOwnedRootFrameMultiColor(owner,expected,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootFramePickAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=pending;}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeMatch=TLinkSDKRootMatchAuthority;
    driver->matchImage=[owner](const NativeValue &expected,const TLinkJSSDK::Image::Payload &image,const ImagePlan &plan,ImageMatch &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootMatchAuthority();if(code!=Code::OK)return code;
            ImageMatch pending;code=matchSDKOwnedRootFrameImage(owner,expected,image,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootMatchAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=pending;}return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->validateMatch=[owner](const NativeValue &expected,const Stop &stop)->Code{
        @try{try{
            const Code code=TLinkSDKRootMatchAuthority();if(code!=Code::OK)return code;
            return validateSDKOwnedRootFrame(owner,expected,stop);
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeCrop=TLinkSDKRootCropAuthority;
    driver->cropImage=[owner](const NativeValue &expected,const Region &region,TLinkJSSDK::Image::Payload &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootCropAuthority();if(code!=Code::OK)return code;
            TLinkJSSDK::Image::Payload pending;code=cropSDKOwnedRootFrameImage(owner,expected,region,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootCropAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=std::move(pending);}return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->validateCrop=[owner](const NativeValue &expected,const Stop &stop)->Code{
        @try{try{
            const Code code=TLinkSDKRootCropAuthority();if(code!=Code::OK)return code;
            return validateSDKOwnedRootFrame(owner,expected,stop);
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeOCR=TLinkSDKRootOCRAuthority;
    driver->ocr=[owner](const NativeValue &expected,const OCRPlan &plan,OCRValue &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootOCRAuthority();if(code!=Code::OK)return code;
            OCRValue pending;code=ocrSDKOwnedRootFrame(owner,expected,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootOCRAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK)out=std::move(pending);return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->validateOCR=[owner](const NativeValue &expected,const Stop &stop)->Code{
        @try{try{
            const Code code=TLinkSDKRootOCRAuthority();if(code!=Code::OK)return code;
            return validateSDKOwnedRootFrame(owner,expected,stop);
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeScreenshot=TLinkSDKRootScreenshotAuthority;
    driver->encodeScreenshot=[owner](const NativeValue &expected,const ScreenshotPlan &plan,ScreenshotValue &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootScreenshotAuthority();if(code!=Code::OK)return code;
            ScreenshotValue pending;code=encodeSDKOwnedRootFrameScreenshot(owner,expected,plan,pending,stop);if(code!=Code::OK)return code;
            code=TLinkSDKRootScreenshotAuthority();if(code==Code::OK)code=stop();
            if(code==Code::OK){out=std::move(pending);}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->validateScreenshot=[owner](const NativeValue &expected,const Stop &stop)->Code{
        @try{try{
            const Code code=TLinkSDKRootScreenshotAuthority();if(code!=Code::OK)return code;
            return validateSDKOwnedRootFrame(owner,expected,stop);
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    driver->authorizeDescribe=TLinkSDKRootDescribeAuthority;
    driver->describeGeometry=[owner](const NativeValue &expected,TLinkScreenGeometry::Snapshot &out,const Stop &stop)->Code{
        @try{try{
            Code code=stop();if(code!=Code::OK)return code;
            code=TLinkSDKRootDescribeAuthority();if(code!=Code::OK)return code;
            // The provider calls checked after reading metadata, then makes the final exact native-store join.
            const Stop checked=[&]{Code state=stop();if(state!=Code::OK)return state;state=TLinkSDKRootDescribeAuthority();return state==Code::OK?stop():state;};
            TLinkScreenGeometry::Snapshot pending;code=describeSDKOwnedRootFrameGeometry(owner,expected,pending,checked);
            if(code==Code::OK){out=pending;}
            return code;
        }catch(...){return Code::BackendUnavailable;}}
        @catch(__unused NSException *exception){return Code::BackendUnavailable;}
    };
    auto image=std::make_shared<TLinkJSSDK::Image::Driver>();
    image->authorize=TLinkSDKRootImageAuthority;image->decode=decodeSDKOwnedRootImage;driver->image=std::move(image);
    return driver;
}
__attribute__((constructor)) static void TLinkRegisterSDKRootFrame(){
    using namespace TLinkJSSDK::Frame;
    Endpoint endpoint;endpoint.platform=Platform::Rootfull;endpoint.authorize=TLinkSDKRootFrameAuthority;
    endpoint.makeRun=TLinkSDKRootFrameDriver;endpoint.authorizePick=TLinkSDKRootFramePickAuthority;
    endpoint.authorizeScan=TLinkSDKRootFramePickAuthority;endpoint.authorizeImage=TLinkSDKRootImageAuthority;endpoint.authorizeMatch=TLinkSDKRootMatchAuthority;endpoint.authorizeCrop=TLinkSDKRootCropAuthority;endpoint.authorizeOCR=TLinkSDKRootOCRAuthority;endpoint.authorizeScreenshot=TLinkSDKRootScreenshotAuthority;endpoint.authorizeDescribe=TLinkSDKRootDescribeAuthority;installEndpoint(std::move(endpoint));
}
