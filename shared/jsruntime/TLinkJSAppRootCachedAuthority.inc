#import "TLinkJSAppCachedAuthority.h"
#import "../TLinkRootfullLicensePolicy.h"

BOOL TLinkRootfullLicenseCachedAutomationTaskAllowed(NSInteger taskType) {
    if (TLinkRootfullLicenseTaskIsExempt(taskType)) return NO;
    if (![TLinkRootfullLicenseFeatureForTask(taskType) isEqualToString:@"automation"]) return NO;
    return TLinkLicenseCachedAutomationAllowed();
}
