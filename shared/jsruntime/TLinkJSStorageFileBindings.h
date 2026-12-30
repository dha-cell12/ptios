#pragma once
#include "TLinkJSStorageBindings.h"
#include "TLinkJSStorageStatDarwin.h"
#include "TLinkJSFileReadAtCore.h"
#import "../TLinkJSFileHandle.h"
#include <thread>
#include <sys/stat.h>
#include <cmath>
#include <array>

namespace TLinkJSSDK { namespace Storage {
inline NSDictionary *ok(id value){return @{@"ok":@YES,@"code":@"ok",@"value":value?:NSNull.null};}
inline bool integerNumber(id value,double minimum,double maximum,double &out){
    if(![value isKindOfClass:NSNumber.class]||CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID())return false;
    const double n=[value doubleValue];if(!std::isfinite(n)||std::floor(n)!=n||n<minimum||n>maximum)return false;
    if([value isKindOfClass:NSDecimalNumber.class]){
        const NSDecimal actual=[(NSDecimalNumber *)value decimalValue];
        const NSDecimal expected=[[NSDecimalNumber decimalNumberWithMantissa:uint64_t(std::fabs(n)) exponent:0 isNegative:n<0] decimalValue];
        if(NSDecimalIsNotANumber(&actual)||NSDecimalCompare(&actual,&expected)!=NSOrderedSame)return false;
    }
    out=n;return true;
}
inline TLinkNativeBudgetPtr fileBudget(){
    auto parent=TLinkCurrentNativeBudget();
    return parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(5),parent):
        std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),MaxReplyBytes);
}
inline NSString *fileStop(const Stop &stop,const TLinkNativeBudgetPtr &budget){
    if(!stop)return @"cancelled";if(NSString *code=stop())return code;
    switch(budget->reason()){
        case TLinkNativeStop::Cancelled:return @"cancelled";case TLinkNativeStop::Deadline:return @"timeout";
        case TLinkNativeStop::OutputLimit:return @"output_limit";case TLinkNativeStop::None:return nil;
    }return @"cancelled";
}
inline bool fileOutput(NSDictionary *reply,const TLinkNativeBudgetPtr &budget){
    NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
    return encoded&&encoded.length<=MaxReplyBytes&&budget->outputAllowed(encoded.length);
}
class FileRun {
    struct Entry {TLinkJSFileHandle *handle=nil;NSString *path=nil;struct stat identity{};};
    std::array<Entry,MaxOpenFiles> entries_{};
    HandleSlots slots_;
    TLinkJSManifest *bundle_;
    const std::thread::id owner_=std::this_thread::get_id();
    bool active_=true;
    bool owned()const{return owner_==std::this_thread::get_id();}
    NSDictionary *retire(size_t slot) noexcept {
        TLinkJSFileHandle *handle=entries_[slot].handle;
        entries_[slot]=Entry{};slots_.retire(slot);
        try{@try{
            NSDictionary *closed=handle?[handle close]:nil;
            return handle&&![closed[@"ok"] boolValue]?failure(@"backend_unavailable"):ok(@{@"closed":@YES,@"alreadyClosed":@(!handle)});
        }@catch(__unused NSException *exception){return failure(@"backend_unavailable");}}
        catch(...){return failure(@"backend_unavailable");}
    }
    bool eligible(const Entry &entry,NSString *(^check)(void)){
        NSError *error=nil;
        return [entry.handle sdkReadOnlyDescriptorStillEligible]&&
            [bundle_ storageReadOnlyPath:entry.path matchesIdentity:&entry.identity stop:check error:&error];
    }
public:
    explicit FileRun(TLinkJSManifest *bundle):bundle_(bundle){}
    FileRun(const FileRun &)=delete;FileRun &operator=(const FileRun &)=delete;
    ~FileRun(){closeAll();}
    void closeAll() noexcept {
        active_=false;
        for(size_t i=0;i<entries_.size();++i)if(entries_[i].handle)retire(i);
        bundle_=nil;
    }
    NSDictionary *open(id path,id mode,const Stop &stop){
        @autoreleasepool{@try{try{
            if(!owned())return failure(@"owner_mismatch");
            if(!active_||!bundle_)return failure(@"cancelled");
            if(![path isKindOfClass:NSString.class]||![mode isKindOfClass:NSString.class]||![@[@"r",@"rb"] containsObject:mode])return failure(@"invalid_argument");
            auto budget=fileBudget();TLinkNativeBudgetScope scope(budget);
            NSString *(^check)(void)=^NSString *{return fileStop(stop,budget);};
            if(NSString *code=check())return failure(code);
            Admission admission;if(!admission)return failure(@"busy");
            uint64_t token=0;const size_t slot=slots_.reserve(token);if(slot==HandleSlots::Invalid)return failure(@"busy");
            struct Guard{FileRun &run;size_t slot;bool keep=false;~Guard(){if(!keep)run.retire(slot);}} guard{*this,slot,false};
            NSError *error=nil;struct stat identity{};
            const int fd=[bundle_ openStorageReadOnlyDescriptor:path stop:check identity:&identity error:&error];
            if(fd<0)return failure(check()?:error.userInfo[@"code"]?:@"backend_unavailable");
            // The shared engine consumes this exact fd on every outcome. Never reopen by path.
            NSString *adoptionError=nil;
            TLinkJSFileHandle *handle=[TLinkJSFileHandle adoptReadOnlyDescriptor:fd handleId:NSUInteger(token)
                maxTransferBytes:MaxTransferBytes error:&adoptionError];
            if(!handle)return failure(check()?:@"backend_unavailable");
            entries_[slot].handle=handle;entries_[slot].path=[path copy];entries_[slot].identity=identity;
            if(!eligible(entries_[slot],check))return failure(check()?:@"context_changed");
            NSDictionary *reply=ok(@{@"token":@(token)});
            if(!fileOutput(reply,budget))return failure(@"output_limit");
            if(NSString *code=check())return failure(code);
            guard.keep=true;return reply;
        }catch(...){return failure(@"backend_unavailable");}}
        @catch(__unused NSException *exception){return failure(@"backend_unavailable");}}
    }
    NSDictionary *call(id tokenValue,id method,id arguments,const Stop &stop){
        @autoreleasepool{@try{try{
            if(!owned())return failure(@"owner_mismatch");
            double number=0;if(!integerNumber(tokenValue,1,double(MaxHandleToken),number)||
                ![method isKindOfClass:NSString.class]||![arguments isKindOfClass:NSArray.class])return failure(@"invalid_argument");
            const uint64_t token=uint64_t(number);const size_t slot=slots_.find(token);
            const NSUInteger count=[arguments count];
            if([method isEqual:@"close"]){
                if(count)return failure(@"invalid_argument");
                if(slot==HandleSlots::Invalid)return slots_.issued(token)?ok(@{@"closed":@YES,@"alreadyClosed":@YES}):failure(@"owner_mismatch");
                return retire(slot); // Exact owner cleanup does not depend on stop or output admission.
            }
            if(!active_)return failure(@"cancelled");
            if(slot==HandleSlots::Invalid)return failure(slots_.issued(token)?@"expired":@"owner_mismatch");
            const bool text=[method isEqual:@"readText"],base64=[method isEqual:@"readBase64"],line=[method isEqual:@"readLine"];
            const bool seek=[method isEqual:@"seek"],tell=[method isEqual:@"tell"],stat=[method isEqual:@"stat"];
            const bool positional=[method isEqual:@"readAtBase64"];
            double offset=0,positionalCount=0;
            if(text||base64){if(count!=1||!integerNumber(arguments[0],0,MaxTransferBytes,offset))return failure(@"invalid_argument");}
            else if(positional){
                if(count!=2||!integerNumber(arguments[0],0,double(FileReadAt::MaxOffset),offset)||
                    !integerNumber(arguments[1],0,double(FileReadAt::MaxCount),positionalCount)||
                    !FileReadAt::valid(uint64_t(offset),size_t(positionalCount)))return failure(@"invalid_argument");
            }
            else if(seek){if(count!=2||![@[@"set",@"cur",@"end"] containsObject:arguments[0]]||
                !integerNumber(arguments[1],-double(MaxHandleToken),double(MaxHandleToken),offset))return failure(@"invalid_argument");}
            else if((!line&&!tell&&!stat)||count)return failure(@"invalid_argument");
            if(stat&&(![bundle_.manifest[@"requiredCapabilities"] containsObject:@"file.stat"]&&
                ![bundle_.manifest[@"optionalCapabilities"] containsObject:@"file.stat"]))return failure(@"permission_denied");
            if(positional){
                NSArray *required=bundle_.manifest[@"requiredCapabilities"],*optional=bundle_.manifest[@"optionalCapabilities"];
                if((![required containsObject:@"storage.open"]&&![optional containsObject:@"storage.open"])||
                    (![required containsObject:@"file.readAtBase64"]&&![optional containsObject:@"file.readAtBase64"]))return failure(@"permission_denied");
            }
            auto budget=fileBudget();TLinkNativeBudgetScope scope(budget);
            NSString *(^check)(void)=^NSString *{return fileStop(stop,budget);};
            if(NSString *code=check()){retire(slot);return failure(code);}
            Admission admission;if(!admission)return failure(@"busy");
            // Any observed identity drift retires the handle; no content is published.
            auto &entry=entries_[slot];if(!eligible(entry,check)){retire(slot);return failure(check()?:@"context_changed");}
            if(positional){
                struct stat first{},last{};NSError *error=nil;
                if(![entry.handle sdkReadOnlyDescriptorStat:&first]||
                    ![bundle_ storageReadOnlyPath:entry.path matchesStat:&first stop:check error:&error]||
                    ![entry.handle sdkReadOnlyDescriptorStat:&last]||!sameFileStat(first,last)){
                    retire(slot);return failure(check()?:@"context_changed");
                }
                const uint64_t at=uint64_t(offset),size=uint64_t(first.st_size);
                const NSUInteger requested=NSUInteger(positionalCount);
                NSString *status=nil;
                NSData *data=[entry.handle sdkReadOnlyDescriptorReadAt:at count:requested expected:&first stop:check status:&status];
                if(!data){retire(slot);return failure(check()?:status?:@"backend_unavailable");}
                const uint64_t expected=at>=size?0:std::min<uint64_t>(requested,size-at);
                if(data.length!=expected){retire(slot);return failure(@"context_changed");}
                const uint64_t next=at+data.length;
                NSString *encoded=[data base64EncodedStringWithOptions:0];
                if(!encoded||encoded.length!=((data.length+2)/3)*4){retire(slot);return failure(@"backend_unavailable");}
                NSDictionary *reply=ok(@{@"schema":@"file_read_at_base64_v2",@"base64":encoded,@"bytes":@(data.length),
                    @"offset":[@(at) stringValue],@"nextOffset":[@(next) stringValue],@"eof":@(next>=size)});
                if(!fileOutput(reply,budget))return failure(@"output_limit");
                if(NSString *code=check()){retire(slot);return failure(code);}
                // Post-boxing exact descriptor and named-file rejoin. No data
                // escapes after a same-inode content or ancestor change.
                if(![bundle_ storageReadOnlyPath:entry.path matchesStat:&first stop:check error:&error]||
                    ![entry.handle sdkReadOnlyDescriptorStat:&last]||!sameFileStat(first,last)){
                    retire(slot);return failure(check()?:@"context_changed");
                }
                if(NSString *code=check()){retire(slot);return failure(code);}
                return reply;
            }
            if(stat){
                struct stat first{},last{};
                NSError *error=nil;
                if(![entry.handle sdkReadOnlyDescriptorStat:&first]||
                    ![bundle_ storageReadOnlyPath:entry.path matchesStat:&first stop:check error:&error]||
                    ![entry.handle sdkReadOnlyDescriptorStat:&last]||!sameFileStat(first,last)){
                    retire(slot);return failure(check()?:@"context_changed");
                }
                NSDictionary *value=statValue(first);
                if(!value){retire(slot);return failure(@"backend_unavailable");}
                NSDictionary *reply=ok(value);
                if(!fileOutput(reply,budget))return failure(@"output_limit");
                if(NSString *code=check()){retire(slot);return failure(code);}
                // Rejoin the owned descriptor and named stamp after output boxing.
                if(![bundle_ storageReadOnlyPath:entry.path matchesStat:&first stop:check error:&error]||
                    ![entry.handle sdkReadOnlyDescriptorStat:&last]||!sameFileStat(first,last)){
                    retire(slot);return failure(check()?:@"context_changed");
                }
                if(NSString *code=check()){retire(slot);return failure(code);}
                return reply;
            }
            NSDictionary *result=nil;
            if(text)result=[entry.handle readTextRequest:@(offset)];
            else if(base64)result=[entry.handle readBase64Request:@(offset)];
            else if(line)result=[entry.handle readTextRequest:@"line"];
            else if(seek)result=[entry.handle seekWhence:arguments[0] offset:static_cast<long long>(offset)];
            else result=[entry.handle tell];
            if(!eligible(entry,check)){retire(slot);return failure(check()?:@"context_changed");}
            if(NSString *code=check()){retire(slot);return failure(code);}
            if(![result[@"ok"] boolValue])return failure(@"backend_unavailable");
            NSDictionary *reply=nil;
            if(seek||tell)reply=ok(@{@"offset":[result[@"offset"] stringValue]?:@""});
            else{
                if(!base64&&![result[@"encoding"] isEqual:@"utf8"])return failure(@"invalid_argument");
                reply=ok(@{(base64?@"base64":@"text"):result[base64?@"base64":@"data"]?:@"",
                    @"bytes":result[@"bytes"]?:@0,@"eof":result[@"eof"]?:@NO,@"truncated":result[@"truncated"]?:@NO});
            }
            if(!fileOutput(reply,budget))return failure(@"output_limit");
            if(NSString *code=check()){retire(slot);return failure(code);}
            return reply;
        }catch(...){return failure(@"backend_unavailable");}}
        @catch(__unused NSException *exception){return failure(@"backend_unavailable");}}
    }
};
}}
