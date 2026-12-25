#import <Foundation/Foundation.h>
NS_ASSUME_NONNULL_BEGIN
// Local read-only diagnostic companion to TLinkLogStore. Synchronous bounded
// I/O: call off main. IDs belong to this reader's latest successful inventory,
// expire after 60 seconds, and select only metadata-validated owned IPS files.
@interface TLinkDiagnosticCrashReports : NSObject
+ (instancetype)sharedReader;
+ (NSDictionary *)capabilities;
- (NSDictionary *)inventoryWithOptions:(nullable NSDictionary *)options;
- (NSDictionary *)readWithOptions:(NSDictionary *)options;
@end
NS_ASSUME_NONNULL_END
