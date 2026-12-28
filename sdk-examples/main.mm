#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#import <TargetConditionals.h>
#import "../shared/TLinkJailbreakPath.h"
#include "../shared/jsruntime/TLinkJSExamplesMigrationPOSIX.h"
#include <chrono>
#include <memory>

using namespace TLinkJSSDK::ExamplesMigration;
#if TARGET_OS_IPHONE
static std::string canonical(NSString *path){
    if(!path.length)return {};
    std::unique_ptr<char,decltype(&free)> resolved(realpath(path.fileSystemRepresentation,nullptr),&free);
    return resolved?std::string(resolved.get()):std::string();
}
static bool sha256(const unsigned char *bytes,size_t length,const char *expected){
    if(!bytes||length>MaxFileBytes||!validDigest(expected))return false;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    if(!CC_SHA256(bytes,static_cast<CC_LONG>(length),digest))return false;
    const char hex[]="0123456789abcdef";unsigned char mismatch=0;
    for(size_t i=0;i<sizeof(digest);++i){mismatch|=hex[digest[i]>>4]^expected[2*i];mismatch|=hex[digest[i]&15]^expected[2*i+1];}
    return mismatch==0;
}
#endif
int main(int argc,char **argv){
    @autoreleasepool{
        if(argc!=2||std::strcmp(argv[1],"--install")){fprintf(stderr,"usage: tlinkauto-sdk-examples --install\n");return 64;}
#if !TARGET_OS_IPHONE
        fprintf(stderr,"Device package installation only\n");return 69;
#else
        if(geteuid()!=0){fprintf(stderr,"Package installer root context required\n");return 77;}
        @try{try{
            const std::string source=canonical(TLinkJailbreakPath(@"/usr/share/tlinkauto/Examples-JavaScript-v2"));
            NSString *mobile=@"/var/mobile";
#if !defined(TLINK_ROOTLESS_RUNTIME) || !TLINK_ROOTLESS_RUNTIME
            if(access("/rootfs/var/mobile",F_OK)==0)mobile=@"/rootfs/var/mobile";
#endif
            // Resolve only the stock/bootstrap mobile alias. User-owned data
            // descendants are opened by the descriptor walk with O_NOFOLLOW.
            const std::string base=canonical(mobile);
            const std::string destination=base.empty()?std::string():base+"/Library/TLinkauto/scripts";
            const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
            const auto result=installAndRetire(source,destination,501,501,[&]{return std::chrono::steady_clock::now()>=deadline;},sha256);
            printf("{\"code\":\"%s\",\"expectedBundles\":33,\"inventorySHA256\":\"%s\",\"removedV1\":%zu,\"preservedEditedV1\":%zu,\"alreadyInstalled\":%s,\"cleanupPending\":%s}\n",
                name(result.code),InventorySHA256,result.removed,result.preserved,result.alreadyInstalled?"true":"false",result.cleanupPending?"true":"false");
            return result.code==Code::OK&&!result.cleanupPending?0:1;
        }catch(...){fprintf(stderr,"SDK v2 example migration failed\n");return 1;}}
        @catch(NSException *exception){(void)exception;fprintf(stderr,"SDK v2 example migration failed\n");return 1;}
#endif
    }
}
