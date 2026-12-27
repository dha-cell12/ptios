#import <Foundation/Foundation.h>
#import "../shared/jsruntime/TLinkJSExamplesImport.h"
#include <cassert>
#include <iostream>

int main(){
    @autoreleasepool{
        assert([NSThread isMainThread]);
        // Desktop fixture deliberately has no iOS production bundle identity
        // or managed scripts path. Never exercise actual device writes here.
        assert(!TLinkJSExamplesImportAvailable());
        NSString *uncertain=TLinkJSExamplesImportMessage(@{@"code":@"outcome_uncertain",@"cleanupPending":@YES});
        assert([uncertain containsString:@"Do not retry blindly"]&&[uncertain containsString:@"hidden temporary import directory may remain"]);
        assert([TLinkJSExamplesImportMessage(@{@"code":@"destination_exists"}) containsString:@"No files were replaced or merged"]);
        __block BOOL finished=NO;
        const BOOL submitted=TLinkJSExamplesImportSubmit(^(NSDictionary *reply){
            assert([NSThread isMainThread]);
            assert([reply[@"code"] isEqual:@"unsupported"]);
            assert([reply[@"cleanupPending"] isEqual:@NO]&&reply.count==2);
            assert(!reply[@"bundleCount"]&&!reply[@"path"]);
            finished=YES;
        });
        assert(submitted);
        assert(!TLinkJSExamplesImportSubmit(^(__unused NSDictionary *reply){assert(false);}));
        NSDate *limit=[NSDate dateWithTimeIntervalSinceNow:5];
        while(!finished&&[limit timeIntervalSinceNow]>0){
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        assert(finished);
        std::cout<<"SDK v2 examples import native adapter main delivery / admission / unsupported PASS"<<std::endl;
    }
}
