#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include <sys/stat.h>

#ifdef __cplusplus
#import "TLinkJSFileModePlan.h"
#endif

NS_ASSUME_NONNULL_BEGIN

@interface TLinkJSFileHandle : NSObject

@property(nonatomic, readonly) NSUInteger handleId;
@property(nonatomic, copy, readonly) NSString *path;
@property(nonatomic, copy, readonly) NSString *mode;
@property(nonatomic, readonly, getter=isClosed) BOOL closed;

+ (nullable instancetype)openPath:(NSString *)path
                             mode:(NSString *)mode
                         handleId:(NSUInteger)handleId
                 maxTransferBytes:(NSUInteger)maxTransferBytes
                            error:(NSString * _Nullable * _Nullable)error;

#ifdef __cplusplus
+ (nullable instancetype)openPath:(NSString *)path
                     preparedMode:(const TLinkJSFileModePlan &)plan
                         handleId:(NSUInteger)handleId
                 maxTransferBytes:(NSUInteger)maxTransferBytes
                            error:(NSString * _Nullable * _Nullable)error;
#endif

// BEGIN SDK v2 adopted read-only descriptor.
// Consumes fd on all outcomes. This entry point never opens a pathname.
+ (nullable instancetype)adoptReadOnlyDescriptor:(int)fd
                                        handleId:(NSUInteger)handleId
                                maxTransferBytes:(NSUInteger)maxTransferBytes
                                           error:(NSString * _Nullable * _Nullable)error;
- (BOOL)sdkReadOnlyDescriptorStillEligible;
// Exact current owned descriptor metadata; never reopens by path or seeks.
- (BOOL)sdkReadOnlyDescriptorStat:(struct stat *)snapshot;
// END SDK v2 adopted read-only descriptor.

// BEGIN SDK v2 positional read.
// The expected exact descriptor stamp belongs to this adopted handle. Never seeks.
- (nullable NSData *)sdkReadOnlyDescriptorReadAt:(uint64_t)offset
                                          count:(NSUInteger)count
                                       expected:(const struct stat *)expected
                                           stop:(NSString * _Nullable (^)(void))stop
                                         status:(NSString * _Nullable * _Nullable)status;
// END SDK v2 positional read.

- (NSDictionary *)readRequest:(nullable id)request;
// Explicit representations retain the read(request) byte/line/limit semantics.
- (NSDictionary *)readTextRequest:(nullable id)request;
- (NSDictionary *)readBase64Request:(nullable id)request;
- (NSDictionary *)readLine;
- (NSDictionary *)writeText:(NSString *)text;
- (NSDictionary *)writeBase64:(NSString *)base64;
- (NSDictionary *)seekWhence:(NSString *)whence offset:(long long)offset;
- (NSDictionary *)tell;
- (NSDictionary *)flush;
- (NSDictionary *)close;

@end

FOUNDATION_EXPORT BOOL TLinkJSFileModeIsValid(NSString *mode);
FOUNDATION_EXPORT BOOL TLinkJSFileModeWrites(NSString *mode);
FOUNDATION_EXPORT JSValue *TLinkJSFileHandleCreateJSObject(
    JSContext *context,
    TLinkJSFileHandle *handle,
    void (^ _Nullable didClose)(NSUInteger handleId));

NS_ASSUME_NONNULL_END
