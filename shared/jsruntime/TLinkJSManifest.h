#pragma once
#import <Foundation/Foundation.h>

// A per-run bundle descriptor. Callers must keep this object alive while loading
// modules and evaluate entrySource, never reopen entryPath by its string path.
// This component does not select a runtime or grant any native permission.
@interface TLinkJSManifest : NSObject
@property(nonatomic, copy, readonly) NSDictionary *manifest;
@property(nonatomic, copy, readonly) NSDictionary *infoMetadata;
@property(nonatomic, copy, readonly) NSString *bundlePath;
@property(nonatomic, copy, readonly) NSString *entrySource;
+ (instancetype)openBundle:(NSString *)bundlePath error:(NSError **)error;
+ (instancetype)openBundle:(NSString *)bundlePath underRoot:(NSString *)trustedRoot error:(NSError **)error;
+ (NSDictionary *)readMetadataAtBundle:(NSString *)bundlePath error:(NSError **)error;
- (NSDictionary *)moduleAtRelativePath:(NSString *)relativePath;
@end

// Used both by the bundle reader and the helper's untrusted RPC manifest check.
FOUNDATION_EXPORT BOOL TLinkJSValidateManifestV2(NSDictionary *manifest, NSError **error);
