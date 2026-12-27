#import "TLinkJSExamplesImport.h"
#import <CommonCrypto/CommonDigest.h>
#import <TargetConditionals.h>
#include "TLinkJSExamplesImportPOSIX.h"
#include <atomic>
#include <chrono>
#include <string>
#include <unistd.h>

namespace {
using namespace TLinkJSSDK::ExamplesImport;
std::atomic<bool> importing{false};
using Clock=std::chrono::steady_clock;
constexpr int ImportWindowSeconds=10;

// This is the existing shared scripts path. /var is the stock iOS alias;
// walk /private/var directly without following any user-controlled symlink.
constexpr const char *ManagedScripts="/private/var/mobile/Library/TLinkauto/scripts";
bool sourceForProcess(std::string &source){
#if TARGET_OS_IPHONE
    if(::geteuid()!=501)return false;
    NSString *identifier=NSBundle.mainBundle.bundleIdentifier;
    if([identifier isEqualToString:@"com.tlinkauto.tlinkauto"]){
#if (defined(TLINK_ROOTLESS_RUNTIME) && TLINK_ROOTLESS_RUNTIME) || (defined(TLINK_ROOTHIDE_RUNTIME) && TLINK_ROOTHIDE_RUNTIME)
        // Those bootstrap-owned resource prefix aliases are not a proven
        // descriptor scope for this importer. Keep their import unsupported.
        return false;
#else
        source="/usr/share/tlinkauto/Examples-JavaScript-v2";return true;
#endif
    }
    if(![identifier isEqualToString:@"com.tlinkauto.streamcontrol"])return false;
    NSData *path=[NSBundle.mainBundle.bundlePath dataUsingEncoding:NSASCIIStringEncoding allowLossyConversion:NO];
    if(!path||!path.length||path.length>512)return false;
    return trollSource(std::string(static_cast<const char *>(path.bytes),path.length),source);
#else
    (void)source;return false;
#endif
}
bool hashMatches(const unsigned char *bytes,size_t length,const char *hex){
    if(!bytes||length==0||length>MaxFileBytes||!validDigest(hex))return false;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    if(!CC_SHA256(bytes,static_cast<CC_LONG>(length),digest))return false;
    constexpr char digits[]="0123456789abcdef";
    unsigned char mismatch=0;
    for(size_t i=0;i<CC_SHA256_DIGEST_LENGTH;++i){
        mismatch|=static_cast<unsigned char>(digits[digest[i]>>4]^hex[i*2]);
        mismatch|=static_cast<unsigned char>(digits[digest[i]&15]^hex[i*2+1]);
    }
    return mismatch==0;
}
NSDictionary *reply(Result result){
    if(result.code==Code::OK)return @{@"code":@"ok",@"bundleCount":@(BundleCount),@"cleanupPending":@NO};
    return @{@"code":[NSString stringWithUTF8String:name(result.code)],@"cleanupPending":@(result.cleanupPending)};
}
}
BOOL TLinkJSExamplesImportAvailable(void){
    @try{try{std::string source;return sourceForProcess(source);}catch(...){return NO;}}
    @catch(NSException *exception){(void)exception;return NO;}
}
BOOL TLinkJSExamplesImportSubmit(void (^completion)(NSDictionary *result)){
    if(![NSThread isMainThread]||!completion)return NO;
    bool expected=false;
    if(!importing.compare_exchange_strong(expected,true,std::memory_order_acq_rel))return NO;
    try{
        const auto deadline=Clock::now()+std::chrono::seconds(ImportWindowSeconds);
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),^{
            @autoreleasepool{
                Result result;
                @try{try{
                    std::string source;
                    if(!sourceForProcess(source))result.code=Code::Unsupported;
                    else{
                        const auto stop=[&]{return Clock::now()>=deadline;};
                        result=importSuite(source,ManagedScripts,501,501,stop,hashMatches);
                    }
                }catch(...){result.code=Code::IOError;}}
                @catch(NSException *exception){(void)exception;result.code=Code::IOError;}
                NSDictionary *value=reply(result);
                dispatch_async(dispatch_get_main_queue(),^{
                    importing.store(false,std::memory_order_release);
                    completion(value);
                });
            }
        });
        return YES;
    }catch(...){importing.store(false,std::memory_order_release);return NO;}
}

NSString *TLinkJSExamplesImportMessage(NSDictionary *result) {
    NSString *code = result[@"code"];
    if ([code isEqualToString:@"ok"]) {
        return [NSString stringWithFormat:@"Imported %@ example bundles into SDK v2 Examples. No script was started.", result[@"bundleCount"] ?: @"the packaged"];
    }
    NSDictionary *messages = @{
        @"invalid_argument": @"The import request is invalid.",
        @"unsupported": @"SDK v2 example import is unavailable on this package variant.",
        @"busy": @"Another example import is in progress. Wait for it to finish.",
        @"permission_denied": @"Example import is not permitted in the current context.",
        @"source_unavailable": @"The packaged SDK v2 examples are unavailable.",
        @"source_invalid": @"The packaged example suite failed validation. Nothing was imported.",
        @"destination_unavailable": @"The managed scripts folder is unavailable or not writable.",
        @"destination_exists": @"SDK v2 Examples already exists. No files were replaced or merged.",
        @"context_changed": @"The import folders changed during the operation. Inspect the scripts list before trying again.",
        @"timeout": @"The example import timed out. Inspect the scripts list before trying again.",
        @"io_error": @"The example import could not finish.",
        @"outcome_uncertain": @"The import may have created SDK v2 Examples. Inspect the scripts list before trying again. Do not retry blindly."
    };
    NSString *message = messages[code ?: @""] ?: @"The example import could not be completed.";
    if ([result[@"cleanupPending"] boolValue])
        message = [message stringByAppendingString:@" A hidden temporary import directory may remain; do not retry blindly."];
    return message;
}
