#import "TLinkJSAppCachedAuthority.h"
#import "../TLinkLicenseVerifier.h"

BOOL TLinkLicenseCachedAutomationAllowed(void) {
    NSDictionary *status = TLinkLicenseCachedStatusDictionary();
    if (!status) return NO;
    if (![status[@"enforcement_enabled"] boolValue]) return YES;
    if (![status[@"licensed"] boolValue]) return NO;
    NSArray *features = [status[@"features"] isKindOfClass:[NSArray class]] ? status[@"features"] : @[];
    return [features containsObject:@"all"] || [features containsObject:@"automation"];
}
