#import <Foundation/Foundation.h>
NS_ASSUME_NONNULL_BEGIN
typedef void (^TLinkDiagnosticLogStreamHandler)(NSDictionary *event);
// Local app handle. Retain while subscribed; dropping the handle cancels it.
// Handler runs serially off main. Cancel is nonblocking/reentrant. A data
// callback admitted before cancellation may finish; one terminal event follows.
@interface TLinkDiagnosticLogStream : NSObject
- (instancetype)init NS_UNAVAILABLE;
+ (instancetype)new NS_UNAVAILABLE;
- (void)cancel;
@end
NS_ASSUME_NONNULL_END
