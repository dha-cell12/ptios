#import <Foundation/Foundation.h>
#include "../shared/jsruntime/TLinkJSStorageDigestDarwin.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include <unistd.h>
namespace S=TLinkJSSDK::Storage;
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
static void writeBytes(NSString *path,const void *data,NSUInteger size){
    assert([[NSData dataWithBytes:data length:size] writeToFile:path atomically:YES]);
}
static NSDictionary *observe(NSString *path,NSString *expected,const S::DigestGuard &stop=[](){return (NSString *)nil;}){
    const int fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    assert(fd>=0);struct stat snapshot{};assert(fstat(fd,&snapshot)==0);
    assert(lseek(fd,2,SEEK_SET)==2);
    const auto rejoin=[&]()->NSString *{struct stat named{};return lstat(path.fileSystemRepresentation,&named)==0&&S::sameFileStat(snapshot,named)?nil:@"context_changed";};
    NSDictionary *reply=S::digestReadOnlyDescriptor(fd,snapshot,stop,rejoin);
    assert(lseek(fd,0,SEEK_CUR)==2&&close(fd)==0); // Never changes positional reader offset.
    if(expected){
        assert(code(reply,@"ok")&&[reply[@"ok"] boolValue]);
        NSDictionary *value=reply[@"value"];
        assert(([value isEqual:@{@"schema":@"storage_sha256_v2",@"algorithm":@"sha256",@"sha256":expected,
            @"sizeBytes":[@(snapshot.st_size) stringValue],@"atomic":@NO,@"deviceQualified":@NO}]));
    }
    return reply;
}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:root withIntermediateDirectories:YES attributes:nil error:nil]);
    @try{
        NSString *path=[root stringByAppendingPathComponent:@"owned.bin"];
        writeBytes(path,"",0);
        observe(path,@"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        writeBytes(path,"abc",3);
        observe(path,@"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        const uint8_t binary[]={0,0xff,0x80};writeBytes(path,binary,sizeof(binary));
        observe(path,@"f742b965f156c10374bc23aea96e3a8aff8facd6fc079defeaa30219ad86f211");
        std::vector<uint8_t> bytes(S::DigestChunkBytes+1,'x');writeBytes(path,bytes.data(),bytes.size());
        observe(path,@"e5c8309afda18ec4ec225ada92dab2d5768f7d845d8cebf2b9968392a6bfd6de");
        bytes.assign(TLinkJSSDK::MaxTransferBytes,'a');writeBytes(path,bytes.data(),bytes.size());
        observe(path,@"85a84a75886e8a526dbec4e16e3375faa307b4aead79c9ed3264c0477a6f6eba");
        bytes.push_back('a');writeBytes(path,bytes.data(),bytes.size());
        NSDictionary *reply=observe(path,nil);assert(code(reply,@"output_limit")&&!reply[@"value"]);
        writeBytes(path,"abc",3);
        reply=observe(path,nil,[]{return @"cancelled";});assert(code(reply,@"cancelled")&&!reply[@"value"]);
        reply=observe(path,nil,[]{return @"PRIVATE_PATH_CANARY";});
        NSData *failureJSON=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        NSString *failureText=[[NSString alloc] initWithData:failureJSON encoding:NSUTF8StringEncoding];
        assert(code(reply,@"backend_unavailable")&&!reply[@"value"]&&[failureText rangeOfString:@"PRIVATE_PATH_CANARY"].location==NSNotFound);
        const auto live=[](){return (NSString *)nil;};
        int fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW);assert(fd>=0);
        struct stat snapshot{};assert(fstat(fd,&snapshot)==0);
        unsigned joins=0;
        reply=S::digestReadOnlyDescriptor(fd,snapshot,live,[&]()->NSString *{
            if(++joins==7)assert(truncate(path.fileSystemRepresentation,1)==0);
            return nil;
        });
        assert(joins==7&&code(reply,@"context_changed")&&!reply[@"value"]);assert(close(fd)==0);
        // The last held-chain rejoin, after both boxing and the output budget,
        // also fails closed if the same descriptor is modified.
        writeBytes(path,"abc",3);fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW);assert(fd>=0&&fstat(fd,&snapshot)==0);
        joins=0;reply=S::digestReadOnlyDescriptor(fd,snapshot,live,[&]()->NSString *{
            if(++joins==8)assert(truncate(path.fileSystemRepresentation,1)==0);
            return nil;
        });
        assert(joins==8&&code(reply,@"context_changed")&&!reply[@"value"]);assert(close(fd)==0);
        writeBytes(path,"abc",3);fd=open(path.fileSystemRepresentation,O_RDONLY|O_NOFOLLOW);assert(fd>=0&&fstat(fd,&snapshot)==0);
        NSString *moved=[root stringByAppendingPathComponent:@"moved.bin"];
        joins=0;reply=S::digestReadOnlyDescriptor(fd,snapshot,live,[&]()->NSString *{
            if(++joins==3){assert(rename(path.fileSystemRepresentation,moved.fileSystemRepresentation)==0);writeBytes(path,"abc",3);}
            struct stat named{};return lstat(path.fileSystemRepresentation,&named)==0&&S::sameFileStat(snapshot,named)?nil:@"context_changed";
        });
        assert(joins==3&&code(reply,@"context_changed")&&!reply[@"value"]);assert(close(fd)==0);
        fd=open(path.fileSystemRepresentation,O_RDWR|O_NOFOLLOW);assert(fd>=0&&fstat(fd,&snapshot)==0);
        reply=S::digestReadOnlyDescriptor(fd,snapshot,live,live);assert(code(reply,@"context_changed")&&!reply[@"value"]);assert(close(fd)==0);
        NSString *alias=[root stringByAppendingPathComponent:@"alias.bin"];
        assert(link(path.fileSystemRepresentation,alias.fileSystemRepresentation)==0);
        reply=observe(path,nil);assert(code(reply,@"context_changed")&&!reply[@"value"]);
        assert(unlink(alias.fileSystemRepresentation)==0);
        fd=open(root.fileSystemRepresentation,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);assert(fd>=0&&fstat(fd,&snapshot)==0);
        reply=S::digestReadOnlyDescriptor(fd,snapshot,live,live);assert(code(reply,@"context_changed")&&!reply[@"value"]);assert(close(fd)==0);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("Storage SHA256 actual CommonCrypto vectors, exact EOF/stamp, descriptor ownership/non-mutation, no output on races PASS (controlled Apple fixture).");
}return 0;}
