#pragma once
#import <Foundation/Foundation.h>

// Local UI only. Eligibility is process/platform metadata, NOT a filesystem,
// runtime capability or license probe. Check existing UI policy before submit.
FOUNDATION_EXPORT BOOL TLinkJSExamplesImportAvailable(void);
// Main-thread call after explicit user confirmation. One import at a time;
// accepted requests complete asynchronously on main, with bounded status and
// no paths/file contents. NO means no request was accepted (busy/invalid).
FOUNDATION_EXPORT BOOL TLinkJSExamplesImportSubmit(void (^completion)(NSDictionary *result));

// Shared bounded user-facing result message; no paths or file data.
FOUNDATION_EXPORT NSString *TLinkJSExamplesImportMessage(NSDictionary *result);
