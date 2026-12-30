#pragma once
#import <Foundation/Foundation.h>
#include <sys/stat.h>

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
// Read-only storage paths are relative to bundle/storage/. No directory creation.
// operation: readText, readJSON, exists, stat. The synchronous stop callback is required.
- (NSDictionary *)storageAtRelativePath:(NSString *)relativePath operation:(NSString *)operation stop:(NSString *(^)(void))stop;
// Read-only, nonrecursive managed storage directory metadata. Empty path is
// the storage-root sentinel; no directory is created or content opened.
- (NSDictionary *)listStorageAtRelativePath:(NSString *)relativePath limit:(NSUInteger)limit stop:(NSString *(^)(void))stop;
// Native-only bounded pinned bundle/assets snapshot; never returns a path.
- (NSData *)imageAssetAtRelativePath:(NSString *)relativePath stop:(NSString *(^)(void))stop error:(NSError **)error;
// Native-only: caller owns a successfully returned read-only descriptor.
- (int)openStorageReadOnlyDescriptor:(NSString *)relativePath stop:(NSString *(^)(void))stop identity:(struct stat *)identity error:(NSError **)error;
- (BOOL)storageReadOnlyPath:(NSString *)relativePath matchesIdentity:(const struct stat *)identity stop:(NSString *(^)(void))stop error:(NSError **)error;
// Native-only: rejoin a current owned descriptor observation with the exact named file/stamp.
- (BOOL)storageReadOnlyPath:(NSString *)relativePath matchesStat:(const struct stat *)snapshot stop:(NSString *(^)(void))stop error:(NSError **)error;
// Native-only, underRoot-admitted bundles; never overwrites or removes.
- (NSDictionary *)createStorageAtRelativePath:(NSString *)relativePath data:(NSData *)data requireJSON:(BOOL)requireJSON stop:(NSString *(^)(void))stop;
// Native-only screenshot transaction; validates and pins its destination before capture.
// The synchronous producer returns a verified PNG/JPEG, never script-supplied bytes.
- (NSDictionary *)createScreenshotAtRelativePath:(NSString *)relativePath format:(NSString *)format
    produce:(NSData *(^)(NSError **))produce authorize:(NSString *(^)(void))authorize stop:(NSString *(^)(void))stop;
@end

// Used both by the bundle reader and the helper's untrusted RPC manifest check.
FOUNDATION_EXPORT BOOL TLinkJSValidateManifestV2(NSDictionary *manifest, NSError **error);
