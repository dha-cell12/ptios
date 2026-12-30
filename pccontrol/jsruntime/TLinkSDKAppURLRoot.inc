// SDK v2 scheme-only Root observation. No legacy task or UI launch route.
#include "../../shared/jsruntime/TLinkJSAppURLDarwin.h"
#include "../../shared/TLinkRootfullLicensePolicy.h"
#import "../../shared/TLinkLicenseVerifier.h"

namespace TLinkSDKRootAppURL {
namespace URL=TLinkJSSDK::AppURL;
static URL::Code authority(){
    @autoreleasepool{@try{try{
        return TLinkRootfullLicenseTaskAllowed(19,nullptr)&&TLinkRootfullLicenseTaskAllowed(25,nullptr)?
            URL::Code::OK:URL::Code::LicenseRequired;
    }catch(...){return URL::Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return URL::Code::BackendUnavailable;}}
}
static URL::Code cachedMainAuthority(){
    // Never trigger a blocking license discovery on the UI queue. The caller
    // performed full task policy before enqueue and repeats it after return.
    // The live cache is read afresh at each UI boundary, fail closed if absent.
    @autoreleasepool{@try{try{
        if(TLinkRootfullLicenseTaskIsExempt(19)||TLinkRootfullLicenseTaskIsExempt(25)||
            ![TLinkRootfullLicenseFeatureForTask(19) isEqual:@"script"]||
            ![TLinkRootfullLicenseFeatureForTask(25) isEqual:@"automation"])return URL::Code::LicenseRequired;
        NSDictionary *status=TLinkLicenseCachedStatusDictionary();
        if(![status isKindOfClass:NSDictionary.class])return URL::Code::LicenseRequired;
        id enforcement=status[@"enforcement_enabled"];
        if(![enforcement isKindOfClass:NSNumber.class]||
            ([enforcement doubleValue]!=0&&[enforcement doubleValue]!=1))return URL::Code::LicenseRequired;
        if(![enforcement boolValue])return URL::Code::OK;
        id licensed=status[@"licensed"];
        if(![licensed isKindOfClass:NSNumber.class]||[licensed doubleValue]!=1)return URL::Code::LicenseRequired;
        NSArray *features=[status[@"features"] isKindOfClass:NSArray.class]?status[@"features"]:@[];
        return [features containsObject:@"all"]||
            ([features containsObject:@"script"]&&[features containsObject:@"automation"])?
            URL::Code::OK:URL::Code::LicenseRequired;
    }catch(...){return URL::Code::BackendUnavailable;}}
    @catch(__unused NSException *exception){return URL::Code::BackendUnavailable;}}
}
}
__attribute__((constructor)) static void TLinkRegisterSDKAppURLRoot(){
    namespace URL=TLinkJSSDK::AppURL;
    URL::Endpoint endpoint;endpoint.platform=URL::Platform::Rootfull;
    endpoint.support=URL::Darwin::rootSupport;
    endpoint.authorize=TLinkSDKRootAppURL::authority;
    endpoint.observe=[](const URL::Owner &owner,const URL::Plan &plan,const URL::Stop &current){
        return URL::Darwin::readRoot(owner,plan,current,TLinkSDKRootAppURL::cachedMainAuthority);
    };
    URL::installEndpoint(std::move(endpoint));
}
