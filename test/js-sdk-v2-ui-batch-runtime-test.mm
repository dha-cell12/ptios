#import <Foundation/Foundation.h>
// Same include order as the shipping SDK bootstrap.
#include "../shared/jsruntime/TLinkJSDeferredReadinessBindings.h"
#include "../shared/jsruntime/TLinkJSUIBatchBindings.h"
#include <cassert>
#include <cstdio>

namespace U=TLinkJSSDK::UIReady;
namespace B=TLinkJSSDK::UIBatch;
int main(){
    @autoreleasepool {
        // Native reader/linkage is compiled here, but a missing registration,
        // unauthorized context, or malformed target never touches AXRuntime.
        B::Request req;
        assert(B::request(@"snapshot",@"example.alpha",NSNull.null,req)&&req.bundle=="example.alpha");
        assert(B::request(@"find",@"example.beta",@{@"role":@"button",@"text":@"start",@"match":@"exact"},req));
        assert(B::request(@"at",@"example.alpha",@{@"x":@10,@"y":@20,@"space":@"ui-points"},req));
        assert(!B::request(@"at",@"example.alpha",@{@"x":@10,@"y":@20,@"space":@"touch-pixels"},req));
        assert(!B::request(@"snapshot",@"com.apple.springboard",NSNull.null,req));
        assert(!B::request(@"find",@"example.alpha",@{@"text":@"",@"extra":@YES},req));
        U::Code status=U::Code::OK;
        auto native=TLinkJSSDK::AXPublicControl::NativeSource::open({}, {}, {},status);
        assert(!native&&status!=U::Code::OK);
        const U::Owner owner{"fixture","run",1};
        assert([B::invoke(@"snapshot",@"example.alpha",NSNull.null,owner,{},[]{return U::Code::OK;})[@"code"] isEqual:@"unsupported"]);
        unsigned calls=0;
        const B::ScopeFactory refused=[&](const U::Owner &,const std::string &,const U::Stop &,B::NativeScope &){
            ++calls;return U::Code::PermissionDenied;
        };
        NSDictionary *response=B::invoke(@"snapshot",@"example.beta",NSNull.null,owner,
            B::nativeFactory(refused),[]{return U::Code::OK;});
        assert([response[@"code"] isEqual:@"permission_denied"]&&calls==1);
    }
    std::puts("Native AX common batch Foundation: target parsing, unsupported/no-scope and denied no-access PASS.");
}
