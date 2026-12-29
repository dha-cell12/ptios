#pragma once
#import <Foundation/Foundation.h>

// SDK app observation only: refresh may be scheduled, but never wait for a cold snapshot.
FOUNDATION_EXPORT BOOL TLinkLicenseCachedAutomationAllowed(void);
// Root-only; only existing, non-exempt automation tasks can enter this lane.
FOUNDATION_EXPORT BOOL TLinkRootfullLicenseCachedAutomationTaskAllowed(NSInteger taskType);
