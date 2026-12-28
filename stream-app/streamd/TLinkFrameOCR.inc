// A1: only the store-owning daemon resolves handles and prepares source pixels.
// The OCR engine remains isolated in a child with two anonymous descriptors.
namespace TLinkFrameOCR {
using namespace TLinkOCRFrameTransport;
struct Request {
    uint32_t frameId=0;int x=0,y=0,width=0,height=0,oem=1,psm=7,scale=2,threshold=0;
    uint64_t maxAge=1000;
    __strong NSString *lang=@"eng",*whitelist=@"",*coord=@"pixel";
};
static bool parse(NSString *body,Request &request){
    if(!body||[body lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>MaxMetadata||!body.UTF8String||strlen(body.UTF8String)!=[body lengthOfBytesUsingEncoding:NSUTF8StringEncoding])return false;
    NSArray<NSString *> *p=TLinkSplitBody(body);if(p.count<13)return false;
    const int indices[]={0,1,2,3,4,6,7,9,10,12};int64_t numbers[10]={};
    const int64_t defaults[]={0,0,0,0,0,1,7,2,0,0};
    for(unsigned i=0;i<10;++i){
        NSString *value=p[indices[i]];
        if(!value.length&&i>=5){numbers[i]=defaults[i];continue;}
        const int64_t low=i==0?1:(i==9?0:INT_MIN),high=i==9?INT64_MAX:INT_MAX;
        if(!integer(value.UTF8String,low,high,numbers[i]))return false;
    }
    request.frameId=uint32_t(numbers[0]);request.x=int(numbers[1]);request.y=int(numbers[2]);request.width=int(numbers[3]);request.height=int(numbers[4]);
    request.oem=int(numbers[5]);request.psm=int(numbers[6]);request.scale=std::max(1,std::min(4,int(numbers[7])));request.threshold=int(numbers[8]);
    request.maxAge=numbers[9]?uint64_t(numbers[9]):1000;
    request.lang=p[5].length?p[5]:@"eng";request.coord=p[11].length?[p[11] lowercaseString]:@"pixel";
    if(request.lang.length>128||request.oem<0||request.oem>3||request.psm<0||request.psm>13||request.threshold<0||request.threshold>2||
        (! [request.coord isEqualToString:@"point"]&&![request.coord isEqualToString:@"pixel"]))return false;
    const char *language=request.lang.UTF8String;
    if(!language||strlen(language)!=[request.lang lengthOfBytesUsingEncoding:NSUTF8StringEncoding])return false;
    for(const char *s=language;*s;++s)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='_'||*s=='+'||*s=='-'))return false;
    if(p[8].length){
        NSData *data=[[NSData alloc] initWithBase64EncodedString:p[8] options:0];
        request.whitelist=data?[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]:nil;
        if(!request.whitelist||data.length>4096||memchr(data.bytes,0,data.length))return false;
    }
    return true;
}
struct Resources {
    TLinkImageWork work;
    __strong TLinkFrameObject *frame=nil;
    std::shared_ptr<TLinkImageCharge> charge;
    File input,output;
    Resources():work(sTLinkVisionCompute){}
};
struct Stop {
    TLinkOCRRequestBudget budget;
    __strong TLinkFrameObject *frame=nil;
    uint64_t maxAge=0;
    const TLinkJSSDK::Frame::Stop *sdk=nullptr;
    explicit Stop(const TLinkJSSDK::Frame::Stop *check=nullptr):budget(TLinkCurrentNativeBudget()),sdk(check){}
    bool stopped(){return budget.stopped()||TLinkFrameStopped()||(frame&&TLinkFrameTooOld(frame,maxAge,nullptr))||
        (sdk&&(*sdk)()!=TLinkJSSDK::Frame::Code::OK);}
    NSData *error(){NSString *error=nil;if(frame&&TLinkFrameTooOld(frame,maxAge,&error))return TLinkError(error);return TLinkError(@"ocr_cancelled_or_timed_out");}
};
struct Bitmap {
    CGImageRef crop=nullptr;CGColorSpaceRef color=nullptr;CGContextRef context=nullptr;
    ~Bitmap(){if(context)CGContextRelease(context);if(color)CGColorSpaceRelease(color);if(crop)CGImageRelease(crop);}
};
static NSMutableData *prepare(TLinkFrameObject *frame,const Region &roi,Stop &stop){
    if(stop.stopped())return nil;
    NSMutableData *gray=[NSMutableData dataWithLength:size_t(roi.width)*roi.height];if(!gray)return nil;
    Bitmap bitmap;bitmap.crop=CGImageCreateWithImageInRect(frame.image.CGImage,CGRectMake(roi.x,roi.y,roi.width,roi.height));
    if(!bitmap.crop||stop.stopped())return nil;
    bitmap.color=CGColorSpaceCreateDeviceGray();if(!bitmap.color)return nil;
    bitmap.context=CGBitmapContextCreate(gray.mutableBytes,roi.width,roi.height,8,roi.width,bitmap.color,kCGImageAlphaNone);
    if(!bitmap.context)return nil;
    CGContextSetGrayFillColor(bitmap.context,1,1);CGContextFillRect(bitmap.context,CGRectMake(0,0,roi.width,roi.height));
    CGContextSetInterpolationQuality(bitmap.context,kCGInterpolationNone);
    CGContextDrawImage(bitmap.context,CGRectMake(0,0,roi.width,roi.height),bitmap.crop);
    return stop.stopped()?nil:gray;
}
static UIImage *image(NSData *gray,const Header &header){
    CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)gray);if(!provider)return nil;
    CGColorSpaceRef color=CGColorSpaceCreateDeviceGray();CGImageRef cg=nullptr;
    @try{
        if(!color)return nil;
        cg=CGImageCreate(header.width,header.height,8,8,header.stride,color,kCGImageAlphaNone,provider,nullptr,false,kCGRenderingIntentDefault);
        return cg?[UIImage imageWithCGImage:cg scale:1 orientation:UIImageOrientationUp]:nil;
    }@finally{if(cg)CGImageRelease(cg);if(color)CGColorSpaceRelease(color);CGDataProviderRelease(provider);}
}
static bool responseValid(NSData *data){
    if(!data.length||data.length>MaxResult||memchr(data.bytes,0,data.length))return false;
    NSString *wire=[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding];
    if(![wire hasSuffix:@"\r\n"])return false;
    NSString *line=[wire substringToIndex:wire.length-2];
    if([line rangeOfCharacterFromSet:NSCharacterSet.newlineCharacterSet].location!=NSNotFound)return false;
    if([line hasPrefix:@"-1;;"]||[line hasPrefix:@"1;;"])return true;
    if(![line hasPrefix:@"0;;"])return false;
    NSArray<NSString *> *parts=[[line substringFromIndex:3] componentsSeparatedByString:@";;"];
    if(parts.count!=7||![parts[6] hasPrefix:@"tesseract_init_source="])return false;
    NSData *text=[[NSData alloc] initWithBase64EncodedString:parts[0] options:0];
    if(!text||![[NSString alloc] initWithData:text encoding:NSUTF8StringEncoding])return false;
    int64_t age=0;if(!integer([parts[2] UTF8String],0,INT64_MAX,age))return false;
    for(unsigned i=1;i<=5;++i){
        const char *s=[parts[i] UTF8String];char *end=nullptr;if(!s||!*s)return false;
        const double number=strtod(s,&end);if(!end||*end||!std::isfinite(number)||(i>1&&number<0)||(i==1&&(number < -1||number>100)))return false;
    }
    return true;
}
struct SpawnSetup {
    posix_spawn_file_actions_t actions;posix_spawnattr_t attributes;
    bool hasActions=false,hasAttributes=false;
    ~SpawnSetup(){if(hasActions)posix_spawn_file_actions_destroy(&actions);if(hasAttributes)posix_spawnattr_destroy(&attributes);}
    bool setup(Resources &resources){
        if(posix_spawn_file_actions_init(&actions))return false;hasActions=true;
        if(posix_spawnattr_init(&attributes))return false;hasAttributes=true;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
        if(posix_spawnattr_setflags(&attributes,POSIX_SPAWN_CLOEXEC_DEFAULT))return false;
#endif
        return !posix_spawn_file_actions_adddup2(&actions,resources.input.get(),InputFD)&&
            !posix_spawn_file_actions_adddup2(&actions,resources.output.get(),OutputFD);
    }
};
static NSData *runRequest(const Request &request,NSString *body,Stop &stop,TLinkFrameObject *expected=nil){
    auto resources=std::make_shared<Resources>();if(!resources->work)return TLinkError(@"ocr_busy");
    // No store/main mutex is held while drawing, transporting or waiting.
    resources->frame=TLinkFrameForId(request.frameId);TLinkFrameObject *frame=resources->frame;
    if(!frame)return TLinkError(@"frame_not_found");
    if(expected&&frame!=expected)return TLinkError(@"frame_owner_mismatch");
    const auto caller=TLinkCurrentFrameOwner();
    if(frame->owner.valid()&&(!frame->owner.matches(caller)||!sTLinkFrameRequestOwner||frame.ownerGeneration!=sTLinkFrameRequestOwner->generation))return TLinkError(@"frame_owner_mismatch");
    // An owned caller may not borrow another raw client's unowned snapshot.
    if(caller.valid()&&!frame->owner.valid())return TLinkError(@"frame_owner_mismatch");
    TLinkFrameReadScope read(frame,request.maxAge);stop.frame=frame;stop.maxAge=request.maxAge;
    if(stop.stopped())return stop.error();
    Region roi;
    if(!frame.image.CGImage||CGImageGetWidth(frame.image.CGImage)!=size_t(frame.width)||CGImageGetHeight(frame.image.CGImage)!=size_t(frame.height)||
        !region(frame.width,frame.height,frame.scale,[request.coord isEqualToString:@"point"],request.x,request.y,request.width,request.height,roi))return TLinkError(@"empty_ocr_region");
    TLinkOCRImagePlan plan;if(!TLinkOCRPlanImage(roi.width,roi.height,request.scale,true,plan))return TLinkError(@"ocr_scaled_image_too_large max_pixels=4000000 reduce_roi_or_scale");
    const size_t pixels=size_t(roi.width)*roi.height;
    // Charge parent gray + anonymous backing + child gray, scaled image/PNG/PIX
    // representations and threshold scratch conservatively. Opaque engine memory
    // is additional; the two-operation gate remains held until child retirement.
    const size_t bytes=pixels*3+size_t(plan.pixels)*20+MaxMetadata+HeaderBytes+MaxResult*2+65536;
    resources->charge=sTLinkVisionMemory.reserve(TLinkImageKind::Image,bytes);
    if(!resources->charge)return TLinkError(@"image_memory_limit");
    const uint64_t started=TLinkNativeNowNs();
    NSMutableData *gray=prepare(frame,roi,stop);
    if(stop.stopped())return stop.error();if(!gray)return TLinkError(@"ocr_region_copy_failed");
    NSData *metadata=[body dataUsingEncoding:NSUTF8StringEncoding];if(!metadata.length||metadata.length>MaxMetadata)return TLinkError(@"ocr_worker_payload_encode_failed");
    Header header;header.width=uint32_t(roi.width);header.height=uint32_t(roi.height);header.stride=header.width;header.metadata=uint32_t(metadata.length);header.pixels=uint32_t(gray.length);
    header.ageMs=TLinkFrameAge(frame);header.prepareNs=TLinkNativeNowNs()-started;
    uint8_t encoded[HeaderBytes];encode(header,encoded);
    if(!resources->input.create()||!resources->output.create())return TLinkError(@"ocr_worker_temp_failed");
    const auto stopped=[&]{return stop.stopped();};
    if(!writeAll(resources->input.get(),encoded,sizeof(encoded),stopped)||!writeAll(resources->input.get(),metadata.bytes,metadata.length,stopped)||!writeAll(resources->input.get(),gray.bytes,gray.length,stopped))return stop.stopped()?stop.error():TLinkError(@"ocr_worker_transport_failed");
    gray=nil;
    NSString *executable=TLinkCurrentStreamdExecutablePath();if(!executable.length)return TLinkError(@"ocr_worker_executable_path_failed");
    TLinkVPNHelperChild::Owner child(TLinkVPNHelperChild::posixOps(),resources);
    if(!child.admitted()||!child.ready())return TLinkError(@"ocr_worker_reaper_unavailable");
    SpawnSetup setup;if(!setup.setup(*resources))return TLinkError(@"ocr_worker_spawn_setup_failed");
    if(stop.stopped())return stop.error();
    if(stop.sdk&&!expected)return TLinkError(@"frame_owner_mismatch");
    const char *mode=stop.sdk?"--sdk-tesseract-ocr-worker":"--tesseract-ocr-worker";
    char *const argv[]={(char *)executable.fileSystemRepresentation,(char *)mode,nullptr};
    pid_t pid=-1;const int error=posix_spawn(&pid,executable.fileSystemRepresentation,&setup.actions,&setup.attributes,argv,environ);
    if(error||pid<=0)return TLinkError(@"ocr_worker_spawn_failed");
    child.adopted(pid); // Adopt before any throwing Objective-C or stop predicate.
    const TLinkVPNHelperChild::Stop predicate(&stop,[](void *context){return static_cast<Stop *>(context)->stopped();});
    const auto result=child.wait(3000,25,predicate);
    if(stop.stopped()||result.reason==TLinkVPNHelperChild::Reason::Stopped)return stop.error();
    if(result.reason!=TLinkVPNHelperChild::Reason::Finished||!result.retired)return TLinkError(@"ocr_worker_wait_failed");
    if(!WIFEXITED(result.status)||WEXITSTATUS(result.status)!=0)return TLinkError(@"ocr_worker_crashed");
    uint64_t length=0;
    if(!size(resources->output.get(),MaxResult,length)||!length)return TLinkError(@"ocr_worker_invalid_response");
    NSMutableData *response=[NSMutableData dataWithLength:size_t(length)];
    if(!response||!readAll(resources->output.get(),response.mutableBytes,response.length,0,stopped))return stop.stopped()?stop.error():TLinkError(@"ocr_worker_invalid_response");
    if(!responseValid(response))return TLinkError(@"ocr_worker_invalid_response");
    if(!stop.sdk&&!TLinkNativeOutputAllowed(response.length))return TLinkError(@"ocr_response_too_large");
    return stop.stopped()?stop.error():response;
}
static NSData *run(NSString *body){
    Stop stop;if(stop.stopped())return stop.error();
    if(body.length>MaxMetadata||[body lengthOfBytesUsingEncoding:NSUTF8StringEncoding]>MaxMetadata)return TLinkError(@"input_too_large");
    NSString *raw=TLinkCleanPayload(body);
    if([[raw lowercaseString] isEqualToString:@"check_langs"]){
        NSData *result=TLinkSuccess([NSString stringWithFormat:@"check_langs;;%@",TLinkBase64String([TLinkAvailableTesseractLanguages() componentsJoinedByString:@","])]);
        if(result.length>MaxResult||!TLinkNativeOutputAllowed(result.length))return TLinkError(@"ocr_response_too_large");
        return stop.stopped()?stop.error():result;
    }
    Request request;if(!parse(body,request))return TLinkError(@"tesseract_invalid_options frame_id;;x;;y;;w;;h;;lang;;oem;;psm;;whitelist_b64;;scale_up;;threshold_mode;;coord;;max_age_ms");
    return runRequest(request,body,stop);
}
}

static int TLinkRunTesseractOCRWorkerMode(bool sdkManaged){
    using namespace TLinkOCRFrameTransport;
    @autoreleasepool{
        // Limit even a malformed vendor result before it can fill the backing file.
        struct rlimit outputLimit={MaxResult,MaxResult};if(setrlimit(RLIMIT_FSIZE,&outputLimit))return 64;
        try{@try{
            uint64_t length=0;uint8_t wire[HeaderBytes];Header header;
            const auto running=[]{return false;};
            if(!size(InputFD,HeaderBytes+MaxMetadata+kTLinkOCRMaxScaledPixels,length)||
                !readAll(InputFD,wire,sizeof(wire),0,running)||!decode(wire,sizeof(wire),length,header))return 65;
            NSMutableData *metadata=[NSMutableData dataWithLength:header.metadata],*gray=[NSMutableData dataWithLength:header.pixels];
            if(!metadata||!gray||!readAll(InputFD,metadata.mutableBytes,metadata.length,HeaderBytes,running)||
                !readAll(InputFD,gray.mutableBytes,gray.length,HeaderBytes+header.metadata,running))return 65;
            NSString *body=[[NSString alloc] initWithData:metadata encoding:NSUTF8StringEncoding];TLinkFrameOCR::Request request;
            TLinkOCRImagePlan plan;
            if(!TLinkFrameOCR::parse(body,request)||!TLinkOCRPlanImage(header.width,header.height,request.scale,true,plan))return 65;
            if(sdkManaged&&request.oem!=1)return 65;
            UIImage *image=TLinkFrameOCR::image(gray,header);if(!image)return 66;
            NSData *response=TLinkRunTrueTesseractOCR(image,request.lang,request.oem,request.psm,request.whitelist,request.scale,header.ageMs,header.prepareNs/1e6,request.threshold,sdkManaged);
            if(!TLinkFrameOCR::responseValid(response))return 66;
            return writeAll(OutputFD,response.bytes,response.length,running)?0:67;
        }@catch(NSException *exception){(void)exception;return 66;}}catch(...){return 66;}
    }
}
int TLinkRunTesseractOCRWorker(void){return TLinkRunTesseractOCRWorkerMode(false);}
int TLinkRunSDKTesseractOCRWorker(void){return TLinkRunTesseractOCRWorkerMode(true);}
static NSData *TLinkHandleTesseractOCRCompat(NSString *body){
    return TLinkFrameGuarded([&]{return TLinkFrameOCR::run(body);});
}


// BEGIN SDK v2 S3n typed stored-frame OCR. Internal metadata crosses only the
// existing anonymous worker FD, never the task router or external responses.
static TLinkJSSDK::Frame::Code TLinkSDKRunOwnedFrameOCR(TLinkFrameObject *frame,
    const TLinkJSSDK::Frame::NativeValue &expected,const TLinkJSSDK::Frame::OCRPlan &plan,
    TLinkJSSDK::Frame::OCRValue &out,const TLinkJSSDK::Frame::Stop &check){
    using namespace TLinkJSSDK::Frame;
    using TLinkFrameOCR::Request;
    if(!frame||!validOCRPlan(expected,plan))return Code::InvalidArgument;
    if(!check)return Code::Cancelled;
    Code code=check();if(code!=Code::OK)return code;
    Request request;request.frameId=expected.id;request.x=plan.region.x;request.y=plan.region.y;
    request.width=plan.region.width;request.height=plan.region.height;request.oem=1;
    request.psm=plan.psm;request.scale=plan.scaleUp;request.threshold=plan.thresholdMode;request.maxAge=0;
    request.lang=[[NSString alloc] initWithBytes:plan.language.data() length:plan.language.size() encoding:NSUTF8StringEncoding];
    request.whitelist=[[NSString alloc] initWithBytes:plan.whitelist.data() length:plan.whitelist.size() encoding:NSUTF8StringEncoding];
    if(!request.lang||!request.whitelist)return Code::InvalidArgument;
    // The worker only consumes language/options and the transported gray image;
    // numeric fields use canonical decimal and the whitelist is encoded.
    NSString *metadata=[NSString stringWithFormat:@"%u;;%d;;%d;;%d;;%d;;%@;;1;;%d;;%@;;%d;;%d;;pixel;;0",
        request.frameId,request.x,request.y,request.width,request.height,request.lang,request.psm,
        TLinkBase64String(request.whitelist),request.scale,request.threshold];
    TLinkFrameOCR::Stop stop(&check);
    NSData *response=TLinkFrameOCR::runRequest(request,metadata,stop,frame);
    code=check();if(code!=Code::OK)return code;
    if(!TLinkFrameOCR::responseValid(response))return Code::BackendUnavailable;
    NSString *wire=[[NSString alloc] initWithData:response encoding:NSUTF8StringEncoding];
    if(![wire hasPrefix:@"0;;"]){
        if([wire isEqualToString:@"-1;;ocr_busy\r\n"]||[wire isEqualToString:@"-1;;image_memory_limit\r\n"]||
            [wire isEqualToString:@"1;;ocr_busy\r\n"]||[wire isEqualToString:@"1;;image_memory_limit\r\n"])return Code::Busy;
        if(stop.budget.stopped()||[wire isEqualToString:@"-1;;ocr_cancelled_or_timed_out\r\n"])return Code::Timeout;
        if([wire isEqualToString:@"-1;;ocr_model_missing\r\n"])return Code::OCRModelMissing;
        if([wire isEqualToString:@"-1;;ocr_model_corrupt\r\n"])return Code::OCRModelCorrupt;
        if([wire isEqualToString:@"-1;;ocr_language_unsupported\r\n"])return Code::OCRLanguageUnsupported;
        if([wire isEqualToString:@"-1;;ocr_engine_init_failed\r\n"])return Code::OCREngineInitFailed;
        if([wire containsString:@"ocr_response_too_large"])return Code::OutputLimit;
        return Code::BackendUnavailable;
    }
    NSArray<NSString *> *parts=[[wire substringWithRange:NSMakeRange(3,wire.length-5)] componentsSeparatedByString:@";;"];
    if(parts.count!=7)return Code::BackendUnavailable;
    NSData *text=[[NSData alloc] initWithBase64EncodedString:parts[0] options:0];
    if(!text)return Code::BackendUnavailable;
    if(text.length>MaxOCRTextBytes)return Code::OutputLimit;
    OCRValue pending;if(text.length)pending.text.assign(static_cast<const char *>(text.bytes),text.length);
    const char *number=parts[1].UTF8String;char *end=nullptr;
    if(!number)return Code::BackendUnavailable;
    pending.confidence=strtod(number,&end);
    if(!end||*end||!validOCRValue(pending))return Code::BackendUnavailable;
    code=check();if(code==Code::OK)out=std::move(pending);return code;
}
// END SDK v2 S3n typed stored-frame OCR.
