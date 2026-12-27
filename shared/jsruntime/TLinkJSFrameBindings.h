#pragma once
#include "TLinkJSFrameCore.h"
#include "TLinkJSWaitImageProbe.h"
#include "TLinkJSWaitTextProbe.h"
#include "TLinkJSStorageFileBindings.h"
#include "../TLinkNativeBudget.h"
#include <climits>
#import <Foundation/Foundation.h>

namespace TLinkJSSDK { namespace Frame {
inline NSDictionary *failure(Code code){return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:App::name(code)],
    @"error":@"Owned frame unavailable",@"retryable":@NO};}
inline Code budgetCode(const Stop &stop,const TLinkNativeBudgetPtr &budget){
    if(!stop)return Code::Cancelled;
    const Code code=stop();if(code!=Code::OK)return code;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return Code::Cancelled;case TLinkNativeStop::Deadline:return Code::Timeout;
        case TLinkNativeStop::OutputLimit:return Code::OutputLimit;case TLinkNativeStop::None:return Code::OK;
    }return Code::Cancelled;
}
inline NSDictionary *invokeCapture(const std::shared_ptr<Run> &run,id options,const Stop &stop){
    @try{try{
        if(!run||![options isKindOfClass:NSDictionary.class]||[options count]!=2||![options[@"format"] isEqual:@"native"])return Frame::failure(Code::InvalidArgument);
        double ttl=0;if(!Storage::integerNumber(options[@"ttlMs"],1,MaxTTL,ttl))return Frame::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),1024);
        TLinkNativeBudgetScope scope(budget);
        const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
        const Result captured=run->capture(uint32_t(ttl),check);
        if(captured.code!=Code::OK)return Frame::failure(captured.code);
        struct Guard{Run &run;uint64_t token;bool keep=false;~Guard(){if(!keep)run.close(token);}} guard{*run,captured.token,false};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"token":@(captured.token),
            @"width":@(captured.value.width),@"height":@(captured.value.height),
            @"pixelFormat":captured.value.format==Format::BGRA?@"BGRA":@"RGBA",
            @"coordinateSpace":@"frame-pixels",@"ttlMs":@(captured.ttl),@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitPublication(captured.token,check);if(code!=Code::OK)return Frame::failure(code);
        guard.keep=true;return reply;
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokePick(const std::shared_ptr<Run> &run,Operation op,id tokenValue,id arguments,const Stop &stop){
    @try{try{
        double token=0;if(!run||!pickOperation(op)||!Storage::integerNumber(tokenValue,1,double(MaxToken),token)||
            ![arguments isKindOfClass:NSArray.class])return Frame::failure(Code::InvalidArgument);
        const NSUInteger count=[arguments count];if(!count||count>MaxPickPoints||(op==Operation::FramePickColor&&count!=1))return Frame::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        // Existing task69 C01 ceiling, bounded output, and caller deadline/cancel.
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),MaxColorReplyBytes);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        std::vector<Point> points;points.reserve(count);
        for(id entry in (NSArray *)arguments){
            double x=0,y=0;if(![entry isKindOfClass:NSDictionary.class]||[entry count]!=2||
                !Storage::integerNumber(entry[@"x"],0,2147483647.0,x)||!Storage::integerNumber(entry[@"y"],0,2147483647.0,y))return Frame::failure(Code::InvalidArgument);
            points.push_back(Point{int(x),int(y)});
        }
        if(!budget->outputAllowed(128+64*points.size()))return Frame::failure(Code::OutputLimit);
        const auto found=run->pick(uint64_t(token),points,check);if(found.code!=Code::OK)return Frame::failure(found.code);
        NSMutableArray *colors=[NSMutableArray arrayWithCapacity:found.colors.size()];
        for(const auto &pixel:found.colors){
            code=check();if(code!=Code::OK)return Frame::failure(code);
            [colors addObject:@{@"x":@(pixel.x),@"y":@(pixel.y),@"red":@(pixel.red),@"green":@(pixel.green),@"blue":@(pixel.blue)}];
        }
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":op==Operation::FramePickColor?colors[0]:[colors copy]};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>MaxColorReplyBytes||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitPickPublication(uint64_t(token),check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}
}
inline bool readScanInt(id value,int minimum,int maximum,int &out){
    double number=0;if(!Storage::integerNumber(value,minimum,maximum,number))return false;
    out=int(number);return true;
}
inline bool readScanRGB(id value,RGB &rgb){
    return [value isKindOfClass:NSDictionary.class]&&[value count]==3&&readScanInt(value[@"red"],0,255,rgb.red)&&
        readScanInt(value[@"green"],0,255,rgb.green)&&readScanInt(value[@"blue"],0,255,rgb.blue);
}
inline NSDictionary *invokeScan(const std::shared_ptr<Run> &run,Operation op,id tokenValue,id arguments,const Stop &stop){
    @try{try{
        double token=0;if(!run||(op!=Operation::FrameFindColor&&op!=Operation::FrameIsColors)||!Storage::integerNumber(tokenValue,1,double(MaxToken),token)||![arguments isKindOfClass:NSDictionary.class])return Frame::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),1024);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        ScanResult result;
        if(op==Operation::FrameFindColor){
            FindPlan plan;id region=arguments[@"region"];
            if([arguments count]!=4||![region isKindOfClass:NSDictionary.class]||[region count]!=4||
                !readScanInt(region[@"x"],0,INT_MAX,plan.region.x)||!readScanInt(region[@"y"],0,INT_MAX,plan.region.y)||
                !readScanInt(region[@"width"],1,INT_MAX,plan.region.width)||!readScanInt(region[@"height"],1,INT_MAX,plan.region.height)||
                !readScanRGB(arguments[@"color"],plan.color)||!readScanInt(arguments[@"tolerance"],0,255,plan.tolerance)||
                !readScanInt(arguments[@"step"],1,MaxFindStep,plan.step))return Frame::failure(Code::InvalidArgument);
            if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
            result=run->findColor(uint64_t(token),plan,check);
        }else{
            ColorsPlan plan;id points=arguments[@"points"];
            if([arguments count]!=2||![points isKindOfClass:NSArray.class]||![points count]||[points count]>MaxPickPoints||
                !readScanInt(arguments[@"tolerance"],0,255,plan.tolerance))return Frame::failure(Code::InvalidArgument);
            plan.points.reserve([points count]);
            for(id raw in (NSArray *)points){
                Color p;if(![raw isKindOfClass:NSDictionary.class]||[raw count]!=5||
                    !readScanInt(raw[@"x"],0,INT_MAX,p.x)||!readScanInt(raw[@"y"],0,INT_MAX,p.y)||
                    !readScanInt(raw[@"red"],0,255,p.red)||!readScanInt(raw[@"green"],0,255,p.green)||!readScanInt(raw[@"blue"],0,255,p.blue))return Frame::failure(Code::InvalidArgument);
                plan.points.push_back(p);
            }
            if(!budget->outputAllowed(128))return Frame::failure(Code::OutputLimit);
            result=run->isColors(uint64_t(token),plan,check);
        }
        if(result.code!=Code::OK)return Frame::failure(result.code);
        id value=@(result.value.matched);
        if(op==Operation::FrameFindColor){
            const auto &p=result.value.point;
            id point=result.value.matched?(id)@{@"x":@(p.x),@"y":@(p.y),@"red":@(p.red),@"green":@(p.green),@"blue":@(p.blue)}:NSNull.null;
            value=@{@"matched":@(result.value.matched),@"point":point};
        }
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitScanPublication(op,uint64_t(token),check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}
}
inline NSDictionary *invokeMulti(const std::shared_ptr<Run> &run,id tokenValue,id arguments,const Stop &stop){
    @autoreleasepool { @try{try{
        double token=0;if(!run||!Storage::integerNumber(tokenValue,1,double(MaxToken),token)||![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=4)return Frame::failure(Code::InvalidArgument);
        MultiPlan plan;id region=arguments[@"region"],points=arguments[@"points"];
        if(![region isKindOfClass:NSDictionary.class]||[region count]!=4||
            !readScanInt(region[@"x"],0,INT_MAX,plan.region.x)||!readScanInt(region[@"y"],0,INT_MAX,plan.region.y)||
            !readScanInt(region[@"width"],1,INT_MAX,plan.region.width)||!readScanInt(region[@"height"],1,INT_MAX,plan.region.height)||
            ![points isKindOfClass:NSArray.class]||![points count]||[points count]>MaxPickPoints||
            !readScanInt(arguments[@"tolerance"],0,255,plan.tolerance)||!readScanInt(arguments[@"step"],1,MaxFindStep,plan.step))return Frame::failure(Code::InvalidArgument);
        for(id raw in (NSArray *)points){
            OffsetColor p;if(![raw isKindOfClass:NSDictionary.class]||[raw count]!=5||
                !readScanInt(raw[@"dx"],-INT_MAX,INT_MAX,p.dx)||!readScanInt(raw[@"dy"],-INT_MAX,INT_MAX,p.dy)||
                !readScanInt(raw[@"red"],0,255,p.red)||!readScanInt(raw[@"green"],0,255,p.green)||!readScanInt(raw[@"blue"],0,255,p.blue))return Frame::failure(Code::InvalidArgument);
            plan.points.push_back(p);
        }
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),1024);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
        const auto found=run->findMultiColor(uint64_t(token),plan,check);if(found.code!=Code::OK)return Frame::failure(found.code);
        id point=found.value.matched?(id)@{@"x":@(found.value.point.x),@"y":@(found.value.point.y),@"space":@"frame-pixels"}:NSNull.null;
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"matched":@(found.value.matched),@"point":point}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitScanPublication(Operation::FrameFindMultiColor,uint64_t(token),check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline bool readOCRString(id value,size_t cap,std::string &out){
    if(![value isKindOfClass:NSString.class]||[value length]>cap)return false;
    NSData *data=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!data||data.length>cap)return false;
    std::string text;if(data.length)text.assign(static_cast<const char *>(data.bytes),data.length);
    if(!validOCRString(text,cap))return false;
    out.swap(text);return true;
}
inline bool readOCRPlan(id arguments,OCRPlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=6)return false;
    id region=arguments[@"region"];
    return [region isKindOfClass:NSDictionary.class]&&[region count]==4&&
        readScanInt(region[@"x"],0,INT_MAX,plan.region.x)&&readScanInt(region[@"y"],0,INT_MAX,plan.region.y)&&
        readScanInt(region[@"width"],1,INT_MAX,plan.region.width)&&readScanInt(region[@"height"],1,INT_MAX,plan.region.height)&&
        readOCRString(arguments[@"language"],50,plan.language)&&readOCRString(arguments[@"whitelist"],MaxOCRWhitelistBytes,plan.whitelist)&&
        readScanInt(arguments[@"psm"],6,8,plan.psm)&&readScanInt(arguments[@"scaleUp"],1,4,plan.scaleUp)&&
        readScanInt(arguments[@"thresholdMode"],0,2,plan.thresholdMode)&&validOCROptions(plan);
}
inline NSString *ocrText(const std::string &text){
    if(text.empty())return @"";
    size_t prefix=0;const auto *bytes=reinterpret_cast<const uint8_t *>(text.data());
    while(text.size()-prefix>=3&&bytes[prefix]==0xef&&bytes[prefix+1]==0xbb&&bytes[prefix+2]==0xbf)prefix+=3;
    NSString *suffix=prefix==text.size()?@"":[[NSString alloc] initWithBytes:bytes+prefix length:text.size()-prefix encoding:NSUTF8StringEncoding];
    if(!suffix||!prefix)return suffix;
    return [[@"" stringByPaddingToLength:prefix/3 withString:@"\ufeff" startingAtIndex:0] stringByAppendingString:suffix];
}
inline NSDictionary *invokeOCR(const std::shared_ptr<Run> &run,id tokenValue,id arguments,const Stop &stop){
    @autoreleasepool{@try{try{
        double token=0;OCRPlan plan;
        if(!run||!Storage::integerNumber(tokenValue,1,double(MaxToken),token)||!readOCRPlan(arguments,plan))return Frame::failure(Code::InvalidArgument);
        if(!stop)return Frame::failure(Code::Cancelled);
        Code code=stop();if(code!=Code::OK)return Frame::failure(code);
        uint64_t leaseDeadline=0;code=run->ocrDeadline(uint64_t(token),leaseDeadline);if(code!=Code::OK)return Frame::failure(code);
        const uint64_t deadline=std::min(TLinkNativeDeadline(5),leaseDeadline);
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline,MaxOCRReplyBytes);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(128))return Frame::failure(Code::OutputLimit);
        const auto result=run->ocr(uint64_t(token),plan,check);if(result.code!=Code::OK)return Frame::failure(result.code);
        NSString *text=ocrText(result.value.text);if(!text)return Frame::failure(Code::BackendUnavailable);
        id confidence=result.value.confidence==-1?(id)NSNull.null:@(result.value.confidence);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"engine":@"tesseract",@"text":text,@"confidence":confidence}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>MaxOCRReplyBytes||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitOCRPublication(uint64_t(token),check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline bool readImagePlan(id arguments,ImagePlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=3)return false;
    id region=arguments[@"region"];
    return [region isKindOfClass:NSDictionary.class]&&[region count]==4&&
        readScanInt(region[@"x"],0,INT_MAX,plan.region.x)&&readScanInt(region[@"y"],0,INT_MAX,plan.region.y)&&
        readScanInt(region[@"width"],1,INT_MAX,plan.region.width)&&readScanInt(region[@"height"],1,INT_MAX,plan.region.height)&&
        readScanInt(arguments[@"minScorePermille"],0,1000,plan.minScorePermille)&&readScanInt(arguments[@"step"],1,MaxFindStep,plan.step);
}
inline bool imageOriginAllowed(const Image::Lease &lease,bool assetDeclared,bool cropDeclared){
    return (lease.origin==Image::Origin::Asset&&assetDeclared)||(lease.origin==Image::Origin::Crop&&cropDeclared);
}
inline NSDictionary *invokeMatch(const std::shared_ptr<Run> &run,const std::shared_ptr<Image::Run> &images,
    id frameValue,id imageValue,id arguments,bool assetDeclared,bool cropDeclared,const Stop &stop){
    @autoreleasepool{@try{try{
        double frameToken=0,imageToken=0;ImagePlan plan;
        if(!run||!images||!Storage::integerNumber(frameValue,1,double(MaxToken),frameToken)||
            !Storage::integerNumber(imageValue,1,double(Image::MaxToken),imageToken)||!readImagePlan(arguments,plan))return Frame::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),1024);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(512))return Frame::failure(Code::OutputLimit);
        Image::Lease lease;code=images->acquire(uint64_t(imageToken),lease,check);if(code!=Code::OK)return Frame::failure(code);
        if(!imageOriginAllowed(lease,assetDeclared,cropDeclared))return Frame::failure(Code::PermissionDenied);
        const auto result=run->matchImage(uint64_t(frameToken),lease,plan,check);if(result.code!=Code::OK)return Frame::failure(result.code);
        const auto &match=result.value;
        id rect=match.matched?(id)@{@"x":@(match.point.x),@"y":@(match.point.y),@"width":@(lease.value.width),
            @"height":@(lease.value.height),@"space":@"frame-pixels"}:NSNull.null;
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"matched":@(match.matched),@"rect":rect,
            @"scorePermille":@(match.scorePermille)}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>512||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitMatchPublication(uint64_t(frameToken),lease,check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline NSDictionary *invokeWaitImageProbe(const std::shared_ptr<Run> &run,const std::shared_ptr<Image::Run> &images,
    id imageValue,id arguments,id deadlineValue,bool assetDeclared,bool cropDeclared,const Stop &stop){
    @autoreleasepool{@try{try{
        double imageToken=0,deadlineNumber=0;ImagePlan plan;
        if(!run||!images||!Storage::integerNumber(imageValue,1,double(Image::MaxToken),imageToken)||
            !Storage::integerNumber(deadlineValue,0,double(MaxToken),deadlineNumber)||!readImagePlan(arguments,plan))return Frame::failure(Code::InvalidArgument);
        const auto deadline=imageProbeDeadline(uint64_t(deadlineNumber),TLinkNativeNowNs());
        if(deadline.code!=Code::OK)return Frame::failure(deadline.code);
        auto parent=TLinkCurrentNativeBudget();
        auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline.ceilingNs,parent):std::make_shared<TLinkNativeBudget>(nullptr,deadline.ceilingNs,512);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(128))return Frame::failure(Code::OutputLimit);
        // Validate the existing handle and its origin before any screen acquisition.
        Image::Lease lease;code=images->acquire(uint64_t(imageToken),lease,check);if(code!=Code::OK)return Frame::failure(code);
        if(!imageOriginAllowed(lease,assetDeclared,cropDeclared))return Frame::failure(Code::PermissionDenied);
        const auto result=probeImage(*run,lease,plan,check,
            [&]{
                auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),budget);TLinkNativeBudgetScope stage(child);
                // Capture can synchronously dispatch its admission callback to the native main queue.
                // Image::Run is owner-thread-only; validate its lease here and in probeImage around capture.
                Result rejected;rejected.code=images->localLease(lease);if(rejected.code!=Code::OK)return rejected;
                const Stop captureStop=[&]{return budgetCode(stop,child);};
                return run->capture(MaxTTL,captureStop);
            },[&](uint64_t frameToken){
                auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),budget);TLinkNativeBudgetScope stage(child);
                const Stop matchStop=[&]{return budgetCode(stop,child);};
                return run->matchImage(frameToken,lease,plan,matchStop);
            });
        if(result.code!=Code::OK)return Frame::failure(result.code);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@(result.matched)};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>128||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        // Probe already retired its frame; only current image authority and caller stop remain.
        code=run->admitImageProbe(lease,plan,check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline bool readTextPlan(id arguments,TextPlan &plan){
    if(![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=4||
        !readOCRString(arguments[@"expected"],MaxWaitTextBytes,plan.expected))return false;
    id mode=arguments[@"matchMode"],casing=arguments[@"caseMode"],threshold=arguments[@"minConfidence"];
    if(![mode isKindOfClass:NSString.class]||![casing isKindOfClass:NSString.class])return false;
    if([mode isEqual:@"contains"])plan.mode=TextMatchMode::Contains;
    else if([mode isEqual:@"equals"])plan.mode=TextMatchMode::Equals;
    else return false;
    if([casing isEqual:@"exact"])plan.casing=TextCaseMode::Exact;
    else if([casing isEqual:@"ascii-insensitive"])plan.casing=TextCaseMode::ASCIIInsensitive;
    else return false;
    if(threshold==NSNull.null)plan.minConfidence=-1;
    else if(!readScanInt(threshold,0,100,plan.minConfidence))return false;
    return validTextPlan(plan);
}
inline NSDictionary *invokeWaitTextProbe(const std::shared_ptr<Run> &run,id ocrOptions,id textOptions,id deadlineValue,const Stop &stop){
    @autoreleasepool{@try{try{
        double deadlineNumber=0;OCRPlan plan;TextPlan search;
        if(!run||!Storage::integerNumber(deadlineValue,0,double(MaxToken),deadlineNumber)||
            !readOCRPlan(ocrOptions,plan)||!readTextPlan(textOptions,search))return Frame::failure(Code::InvalidArgument);
        // Same absolute monotonic conversion and 8s per-observation ceiling as visual wait.image.
        const auto deadline=imageProbeDeadline(uint64_t(deadlineNumber),TLinkNativeNowNs());
        if(deadline.code!=Code::OK)return Frame::failure(deadline.code);
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(deadline.ceilingNs,parent):
            std::make_shared<TLinkNativeBudget>(nullptr,deadline.ceilingNs,MaxOCRReplyBytes);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(128))return Frame::failure(Code::OutputLimit);
        const auto result=probeText(*run,plan,search,check,
            [&]{
                auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),budget);TLinkNativeBudgetScope stage(child);
                // Native capture admission can run on the UIKit main queue; this
                // callback must not consult owner-thread Frame::Run state.
                const Stop captureStop=[&]{return budgetCode(stop,child);};
                return run->capture(MaxTTL,captureStop);
            },[&](uint64_t frameToken){
                uint64_t leaseDeadline=0;const auto state=run->ocrDeadline(frameToken,leaseDeadline);
                if(state!=Code::OK)return TextProbeResult{state,false};
                auto child=std::make_shared<TLinkNativeBudget>(std::min(TLinkNativeDeadline(5),leaseDeadline),budget);
                TLinkNativeBudgetScope stage(child);const Stop ocrStop=[&]{return budgetCode(stop,child);};
                return observeOCRText(*run,frameToken,plan,search,ocrStop);
            });
        if(result.code!=Code::OK)return Frame::failure(result.code);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@(result.matched)};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>128||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitOCRProbe(plan,check);return code==Code::OK?reply:Frame::failure(code);
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline NSDictionary *invokeCrop(const std::shared_ptr<Run> &run,const std::shared_ptr<Image::Run> &images,id frameValue,id arguments,const Stop &stop){
    @autoreleasepool{@try{try{
        double frameToken=0;Region region;
        if(!run||!images||!Storage::integerNumber(frameValue,1,double(MaxToken),frameToken)||
            ![arguments isKindOfClass:NSDictionary.class]||[arguments count]!=4||
            !readScanInt(arguments[@"x"],0,INT_MAX,region.x)||!readScanInt(arguments[@"y"],0,INT_MAX,region.y)||
            !readScanInt(arguments[@"width"],1,INT_MAX,region.width)||!readScanInt(arguments[@"height"],1,INT_MAX,region.height))
            return Frame::failure(Code::InvalidArgument);
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(3),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(3),512);
        TLinkNativeBudgetScope scope(budget);const Stop check=[&]{return budgetCode(stop,budget);};
        Code code=check();if(code!=Code::OK)return Frame::failure(code);
        if(!budget->outputAllowed(256))return Frame::failure(Code::OutputLimit);
        const auto result=run->crop(uint64_t(frameToken),region,check);if(result.code!=Code::OK)return Frame::failure(result.code);
        struct Guard{Image::Run &images;uint64_t token;bool keep=false;~Guard(){if(!keep)images.close(token);}} guard{*images,result.token,false};
        Image::Lease lease;code=images->acquire(result.token,lease,check);if(code!=Code::OK)return Frame::failure(code);
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{@"token":@(result.token),@"width":@(result.width),
            @"height":@(result.height),@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(!encoded||encoded.length>256||!budget->outputAllowed(encoded.length))return Frame::failure(Code::OutputLimit);
        code=run->admitCropPublication(uint64_t(frameToken),lease,check);if(code!=Code::OK)return Frame::failure(code);
        guard.keep=true;return reply;
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}}
}
inline NSDictionary *invokeClose(const std::shared_ptr<Run> &run,id value){
    @try{try{
        double token=0;if(!run||!Storage::integerNumber(value,1,double(MaxToken),token))return Frame::failure(Code::InvalidArgument);
        const auto result=run->close(uint64_t(token));if(result.code!=Code::OK)return Frame::failure(result.code);
        return @{@"ok":@YES,@"code":@"ok",@"value":@{@"closed":@YES,@"alreadyClosed":@(result.already)}};
    }catch(...){return Frame::failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return Frame::failure(Code::BackendUnavailable);}
}
}}
