#pragma once
#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#include "TLinkJSStorageDigestCore.h"
#include "TLinkJSStorageStatDarwin.h"
#include "../TLinkNativeBudget.h"
#include <cerrno>
#include <fcntl.h>
#include <functional>
#include <unistd.h>

namespace TLinkJSSDK { namespace Storage {
constexpr size_t MaxDigestReplyBytes=256;
using DigestGuard=std::function<NSString *()>;
inline NSDictionary *digestFailure(NSString *code){
    // Even a faulty trusted callback cannot publish a path or free-form error.
    if(![code isKindOfClass:NSString.class]||![@[@"invalid_argument",@"permission_denied",@"context_changed",
        @"backend_unavailable",@"output_limit",@"timeout",@"cancelled",@"not_found",@"busy",@"owner_mismatch",
        @"license_required",@"unsupported",@"expired"] containsObject:code])code=@"backend_unavailable";
    return @{@"ok":@NO,@"code":code,@"error":@"Storage observation unavailable",@"retryable":@NO};
}
// The actual digest implementation is the platform's existing CommonCrypto;
// there is no fallback, download or untrusted algorithm selection.
class CommonSHA256 {
    CC_SHA256_CTX context_{};
public:
    bool begin(){return CC_SHA256_Init(&context_)==1;}
    bool update(const uint8_t *bytes,size_t count){
        return bytes&&count<=DigestChunkBytes&&CC_SHA256_Update(&context_,bytes,static_cast<CC_LONG>(count))==1;
    }
    bool finish(std::array<uint8_t,DigestBytes> &out){
        static_assert(DigestBytes==CC_SHA256_DIGEST_LENGTH,"SHA256 bytes");
        return CC_SHA256_Final(out.data(),&context_)==1;
    }
};
inline bool digestDescriptorMatches(int fd,const struct stat &snapshot){
    struct stat current{};
    const int flags=fd>=0?fcntl(fd,F_GETFL):-1;
    return flags>=0&&(flags&O_ACCMODE)==O_RDONLY&&fstat(fd,&current)==0&&sameFileStat(snapshot,current);
}
// The caller retains and revalidates the *same* held storage walk throughout.
// Synchronous only. Borrows an exact read-only fd, never opens, seeks, writes,
// closes, returns data, or accepts a pathname.
inline NSDictionary *digestReadOnlyDescriptor(int fd,const struct stat &snapshot,
    const DigestGuard &stop,const DigestGuard &rejoin){
    @try{try{
        if(!stop||!rejoin)return digestFailure(@"cancelled");
        if(NSString *code=stop())return digestFailure(code);
        const auto initial=statStamp(snapshot);
        if(!initial.valid()||!digestDescriptorMatches(fd,snapshot))return digestFailure(@"context_changed");
        if(initial.size>MaxTransferBytes)return digestFailure(@"output_limit");
        NSString *latched=nil;
        const auto check=[&]{
            if(latched)return false;
            if(NSString *code=stop()){latched=code;return false;}
            if(!digestDescriptorMatches(fd,snapshot)){latched=@"context_changed";return false;}
            if(NSString *code=rejoin()){latched=code;return false;}
            if(!digestDescriptorMatches(fd,snapshot)){latched=@"context_changed";return false;}
            if(NSString *code=stop()){latched=code;return false;}
            return true;
        };
        const auto read=[fd](uint64_t offset,uint8_t *bytes,size_t count)->DigestRead{
            if(offset>MaxTransferBytes||!count||count>DigestChunkBytes)return {DigestReadKind::Error,0};
            const ssize_t size=pread(fd,bytes,count,static_cast<off_t>(offset));
            if(size<0)return {errno==EINTR?DigestReadKind::Interrupted:DigestReadKind::Error,0};
            return {size?DigestReadKind::Data:DigestReadKind::End,static_cast<size_t>(size)};
        };
        CommonSHA256 hash;
        const auto result=boundedDigest(initial.size,read,hash,check);
        switch(result.code){
            case DigestCode::Stopped:return digestFailure(latched?:@"cancelled");
            case DigestCode::ContextChanged:return digestFailure(@"context_changed");
            case DigestCode::OutputLimit:return digestFailure(@"output_limit");
            case DigestCode::BackendUnavailable:return digestFailure(@"backend_unavailable");
            case DigestCode::OK:break;
        }
        const auto hex=digestHex(result.digest),decimal=statSizeDecimal(initial.size);
        NSString *sha=[NSString stringWithUTF8String:hex.c_str()],*size=[NSString stringWithUTF8String:decimal.c_str()];
        if(!sha||!size)return digestFailure(@"backend_unavailable");
        NSDictionary *reply=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"storage_sha256_v2",@"algorithm":@"sha256",@"sha256":sha,@"sizeBytes":size,
            @"atomic":@NO,@"deviceQualified":@NO}};
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        auto budget=TLinkCurrentNativeBudget();
        if(!encoded||encoded.length>MaxDigestReplyBytes||(budget&&!budget->outputAllowed(encoded.length)))return digestFailure(@"output_limit");
        if(!check())return digestFailure(latched?:@"cancelled");
        // Make the final named-chain rejoin the last potentially external
        // callback, then verify the exact held descriptor once more.
        if(NSString *code=rejoin())return digestFailure(code);
        if(!digestDescriptorMatches(fd,snapshot))return digestFailure(@"context_changed");
        return reply;
    }catch(...){return digestFailure(@"backend_unavailable");}}
    @catch(__unused NSException *exception){return digestFailure(@"backend_unavailable");}
}
}}
