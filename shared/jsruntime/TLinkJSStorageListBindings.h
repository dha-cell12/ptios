#pragma once
#include "TLinkJSStorageBindings.h"
#include "TLinkJSStorageListCore.h"
#include <cmath>

namespace TLinkJSSDK { namespace Storage {
inline bool storageListLimit(id value,size_t &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    const double number=[value doubleValue];
    if(!std::isfinite(number)||number<1||number>Listing::MaxLimit||std::floor(number)!=number)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        const NSDecimal exact=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(number) exponent:0 isNegative:NO] decimalValue];
        if(NSDecimalIsNotANumber(&actual)||NSDecimalCompare(&actual,&exact)!=NSOrderedSame)return false;
    }else if(![(NSNumber *)value isEqualToNumber:@(uint64_t(number))])return false;
    out=size_t(number);return true;
}
inline NSDictionary *invokeList(id input,TLinkJSManifest *bundle,const Stop &stop){
    @autoreleasepool{@try{try{
        if(![input isKindOfClass:NSDictionary.class]||[input count]!=2)return failure(@"invalid_argument");
        id path=input[@"path"];size_t limit=0;
        if(![path isKindOfClass:NSString.class]||!storageListLimit(input[@"limit"],limit))return failure(@"invalid_argument");
        if(!stop)return failure(@"cancelled");
        if(NSString *code=stop())return failure(code);
        if(!bundle)return failure(@"unsupported");
        auto parent=TLinkCurrentNativeBudget();auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),Listing::MaxReplyBytes);
        TLinkNativeBudgetScope scope(budget);
        NSString *(^check)(void)=^NSString *{
            if(NSString *code=stop())return code;
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return @"cancelled";case TLinkNativeStop::Deadline:return @"timeout";
                case TLinkNativeStop::OutputLimit:return @"output_limit";case TLinkNativeStop::None:return nil;
            }return @"cancelled";
        };
        if(NSString *code=check())return failure(code);
        Admission admission;if(!admission)return failure(@"busy");
        NSDictionary *reply=[bundle listStorageAtRelativePath:path limit:limit stop:check];
        // The manifest held the exact chain until after encoding/rejoin.
        // Poll only the pure budget here; do not re-enter caller callbacks.
        switch(budget->reason()){
            case TLinkNativeStop::Cancelled:return failure(@"cancelled");
            case TLinkNativeStop::Deadline:return failure(@"timeout");
            case TLinkNativeStop::OutputLimit:return failure(@"output_limit");
            case TLinkNativeStop::None:return reply?:failure(@"backend_unavailable");
        }
        return failure(@"cancelled");
    }catch(...){return failure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return failure(@"backend_unavailable");}}
}
}}
