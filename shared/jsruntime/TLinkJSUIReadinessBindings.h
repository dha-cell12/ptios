#pragma once
#import <Foundation/Foundation.h>
#include "TLinkJSUIReadinessCore.h"
#include "../TLinkNativeBudget.h"

namespace TLinkJSSDK { namespace UIReady {
constexpr size_t MaxSnapshotReplyBytes=65536;
inline const char *codeName(Code code){
    switch(code){
        case Code::OK:return "ok";case Code::InvalidArgument:return "invalid_argument";case Code::Unsupported:return "unsupported";
        case Code::PermissionDenied:return "permission_denied";case Code::OwnerMismatch:return "owner_mismatch";
        case Code::ContextChanged:return "context_changed";case Code::Cancelled:return "cancelled";case Code::Timeout:return "timeout";
        case Code::OutputLimit:return "output_limit";case Code::BackendUnavailable:return "backend_unavailable";
        case Code::Expired:return "expired";case Code::Unverified:return "unverified";case Code::Ambiguous:return "ambiguous";
    }return "backend_unavailable";
}
inline NSDictionary *failure(Code code){
    return @{@"ok":@NO,@"code":[NSString stringWithUTF8String:codeName(code)],
        @"error":@"UI observation unavailable",@"retryable":@NO};
}
// Controlled serializer prerequisite; intentionally not installed in any
// shipping JS host. The exact native identity and candidate tokens are never
// accessed by this output adapter. Counts of excluded/rejected/scanned
// nodes remain native-only; no count describing hidden rows is published.
inline NSDictionary *boxSnapshot(const CaptureResult &observed,const Context &expected,const EndpointPtr &endpoint,
    const Stop &stop,const Clock &clock){
    @autoreleasepool{@try{try{
        if(observed.code!=Code::OK)return failure(observed.code);
        Guard guard(expected,endpoint,stop,clock);Code code=rejoin(observed.snapshot,expected,endpoint,guard);
        if(code!=Code::OK)return failure(code);
        const auto &snapshot=*observed.snapshot;
        if(snapshot.rows().size()>MaxRows||snapshot.scanned()>MaxScanned)return failure(Code::BackendUnavailable);
        NSMutableArray *rows=[NSMutableArray arrayWithCapacity:snapshot.rows().size()];
        for(size_t i=0;i<snapshot.rows().size();++i){
            const auto &row=snapshot.rows()[i];
            if(!validRow(row,expected.geometry))return failure(Code::BackendUnavailable);
            NSString *role=[NSString stringWithUTF8String:roleName(row.role)];
            if(!role)return failure(Code::BackendUnavailable);
            [rows addObject:@{@"index":@(i),@"role":role,@"bounds":@{@"x":@(row.rect.x),@"y":@(row.rect.y),
                @"width":@(row.rect.width),@"height":@(row.rect.height)}}];
        }
        NSDictionary *value=@{@"schema":@"ui_public_snapshot_prerequisite_v1",@"coordinateSpace":@"ui-points",
            @"rows":[rows copy],@"count":@(snapshot.rows().size()),@"completePublicScope":@(snapshot.complete()),
            @"partial":@(!snapshot.complete()),@"truncated":@(snapshot.truncated()),
            @"atomic":@NO,@"hitVerified":@NO,@"deviceQualified":@NO};
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":value};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        auto budget=TLinkCurrentNativeBudget();
        if(!encoded||encoded.length>MaxSnapshotReplyBytes||(budget&&!budget->outputAllowed(encoded.length)))return failure(Code::OutputLimit);
        code=rejoin(observed.snapshot,expected,endpoint,guard);if(code!=Code::OK)return failure(code);
        if(budget){
            switch(budget->reason()){
                case TLinkNativeStop::Cancelled:return failure(Code::Cancelled);
                case TLinkNativeStop::Deadline:return failure(Code::Timeout);
                case TLinkNativeStop::OutputLimit:return failure(Code::OutputLimit);
                case TLinkNativeStop::None:break;
            }
        }
        return reply;
    }catch(...){return failure(Code::BackendUnavailable);}}
    @catch(__unused NSException *exception){return failure(Code::BackendUnavailable);}}
}
}}
