#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSManifest.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSStorageBindings.h"
#include <sys/stat.h>
#include <unistd.h>
#include <cassert>
#include <cstdio>
namespace S=TLinkJSSDK::Storage;
using TLinkJSSDK::Operation;
static void save(NSString *root,NSString *path,NSData *data){
    NSString *target=[root stringByAppendingPathComponent:path];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:target.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([data writeToFile:target atomically:YES]);
}
static void text(NSString *root,NSString *path,NSString *value){save(root,path,[value dataUsingEncoding:NSUTF8StringEncoding]);}
static NSDictionary *manifest(){return @{@"name":@"Storage fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
    @"requiredCapabilities":@[@"storage.readText",@"storage.readJSON",@"storage.exists"],@"optionalCapabilities":@[@"storage.stat",@"storage.sha256"]};}
static NSDictionary *query(TLinkJSManifest *bundle,Operation operation,id path){return S::invoke(operation,path,bundle,[]{return (NSString *)nil;});}
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        NSString *project=[root stringByAppendingPathComponent:@"Fixture.tl"];
        save(project,@"manifest.json",[NSJSONSerialization dataWithJSONObject:manifest() options:0 error:nil]);
        text(project,@"main.js",@"this.entered=true;this.text=device.storage.readText('hello.txt');this.json=device.storage.readJSON('config.json');this.exists=device.storage.exists('hello.txt');this.absent=device.storage.exists('absent.txt');this.invalid=device.storage.readText('../manifest.json');this.stat=device.storage.stat('empty.txt');this.digest=device.storage.sha256('empty.txt');");
        text(project,@"storage/hello.txt",@"Tiếng Việt 👩🏽‍💻");text(project,@"storage/config.json",@"{\"name\":\"fixture\",\"null\":null}");
        text(project,@"storage/empty.txt",@"");text(project,@"storage/bom.txt",@"\ufefftext");
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project error:&error];assert(bundle);
        assert([query(bundle,Operation::StorageReadText,@"hello.txt")[@"value"] isEqual:@"Tiếng Việt 👩🏽‍💻"]);
        assert([query(bundle,Operation::StorageReadText,@"empty.txt")[@"value"] isEqual:@""]);
        const NSDictionary *emptyStat=@{@"schema":@"storage_stat_v2",@"kind":@"file",@"sizeBytes":@"0",@"atomic":@NO,@"deviceQualified":@NO};
        assert([query(bundle,Operation::StorageStat,@"empty.txt")[@"value"] isEqual:emptyStat]);
        const NSDictionary *emptyDigest=@{@"schema":@"storage_sha256_v2",@"algorithm":@"sha256",
            @"sha256":@"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",@"sizeBytes":@"0",
            @"atomic":@NO,@"deviceQualified":@NO};
        assert([query(bundle,Operation::StorageSha256,@"empty.txt")[@"value"] isEqual:emptyDigest]);
        assert(code(query(bundle,Operation::StorageSha256,@"absent.txt"),@"not_found"));
        assert(code(query(bundle,Operation::StorageSha256,@"../manifest.json"),@"invalid_argument"));
        assert(code(query(bundle,Operation::StorageStat,@"absent.txt"),@"not_found")&&!query(bundle,Operation::StorageStat,@"absent.txt")[@"value"]);
        assert(code(query(bundle,Operation::StorageStat,@"../manifest.json"),@"invalid_argument"));
        NSString *deniedProject=[root stringByAppendingPathComponent:@"Denied.tl"];
        NSMutableDictionary *deniedManifest=[manifest() mutableCopy];deniedManifest[@"optionalCapabilities"]=@[];
        save(deniedProject,@"manifest.json",[NSJSONSerialization dataWithJSONObject:deniedManifest options:0 error:nil]);
        text(deniedProject,@"main.js",@"module.exports=0;");text(deniedProject,@"storage/data",@"abc");
        TLinkJSManifest *deniedBundle=[TLinkJSManifest openBundle:deniedProject error:&error];assert(deniedBundle);
        assert(code(query(deniedBundle,Operation::StorageStat,@"data"),@"permission_denied"));
        assert(code(query(deniedBundle,Operation::StorageStat,@"missing"),@"permission_denied"));
        assert(code(query(deniedBundle,Operation::StorageSha256,@"data"),@"permission_denied"));
        assert(code(query(deniedBundle,Operation::StorageSha256,@"missing"),@"permission_denied"));
        assert([query(bundle,Operation::StorageReadText,@"bom.txt")[@"value"] isEqual:@"\ufefftext"]);
        assert([query(bundle,Operation::StorageReadJSON,@"config.json")[@"value"][@"name"] isEqual:@"fixture"]);
        assert([query(bundle,Operation::StorageExists,@"hello.txt")[@"value"] boolValue]);
        assert(code(query(bundle,Operation::StorageReadText,@"absent.txt"),@"not_found"));
        assert(![query(bundle,Operation::StorageExists,@"absent/child.txt")[@"value"] boolValue]);
        for(id path in @[@1,@YES,NSNull.null,@{},@"",@"/etc/passwd",@"../manifest.json",@"x/../main.js",@"x//y",@"x/",@"x\\y",@"x:y",@"x\ny"])
            assert(code(query(bundle,Operation::StorageReadText,path),@"invalid_argument"));
        const unichar surrogate=0xd800;
        assert(code(query(bundle,Operation::StorageReadText,[NSString stringWithCharacters:&surrogate length:1]),@"invalid_argument"));
        assert(code(query(bundle,Operation::StorageWriteText,@"hello.txt"),@"invalid_argument"));
        const uint8_t malformed[]={0xc3,0x28};save(project,@"storage/binary",[NSData dataWithBytes:malformed length:2]);
        assert(code(query(bundle,Operation::StorageReadText,@"binary"),@"invalid_argument"));
        assert([query(bundle,Operation::StorageExists,@"binary")[@"value"] boolValue]);
        for(NSString *json in @[@"null",@"true",@"42",@"\"text\""]){
            text(project,@"storage/scalar.json",json);assert(code(query(bundle,Operation::StorageReadJSON,@"scalar.json"),@"ok"));
        }
        for(NSString *json in @[@"{broken}",@"{\"key\":1,\"k\\u0065y\":2}",@"\ufeff{}"]){
            text(project,@"storage/bad.json",json);assert(code(query(bundle,Operation::StorageReadJSON,@"bad.json"),@"invalid_argument"));
        }
        NSMutableString *deep=[NSMutableString string];for(unsigned i=0;i<65;++i)[deep appendString:@"["];
        [deep appendString:@"0"];for(unsigned i=0;i<65;++i)[deep appendString:@"]"];
        text(project,@"storage/deep.json",deep);assert(code(query(bundle,Operation::StorageReadJSON,@"deep.json"),@"output_limit"));
        NSMutableString *allowed=[NSMutableString string];for(unsigned i=0;i<64;++i)[allowed appendString:@"["];
        [allowed appendString:@"0"];for(unsigned i=0;i<64;++i)[allowed appendString:@"]"];
        text(project,@"storage/depth64.json",allowed);assert(code(query(bundle,Operation::StorageReadJSON,@"depth64.json"),@"ok"));
        text(project,@"storage/stringDepth.json",[@"\"" stringByAppendingString:[[@"[" stringByPaddingToLength:100 withString:@"[" startingAtIndex:0] stringByAppendingString:@"\""]]);
        assert(code(query(bundle,Operation::StorageReadJSON,@"stringDepth.json"),@"ok"));
        const uint8_t rawBOM[]={0xef,0xbb,0xbf,0xef,0xbb,0xbf,'x',0};
        save(project,@"storage/rawBOM",[NSData dataWithBytes:rawBOM length:sizeof(rawBOM)]);
        NSString *exact=query(bundle,Operation::StorageReadText,@"rawBOM")[@"value"];
        assert(exact.length==4&&[exact characterAtIndex:0]==0xfeff&&[exact characterAtIndex:1]==0xfeff&&[exact characterAtIndex:2]=='x'&&[exact characterAtIndex:3]==0);
        assert(code(query(bundle,Operation::StorageReadJSON,@"rawBOM"),@"invalid_argument"));
        NSMutableArray *components=[NSMutableArray array];for(unsigned i=0;i<65;++i)[components addObject:@"a"];
        assert(code(query(bundle,Operation::StorageExists,[components componentsJoinedByString:@"/"]),@"invalid_argument"));

        text(project,@"storage/large.txt",[@"x" stringByPaddingToLength:TLinkJSSDK::MaxTransferBytes withString:@"x" startingAtIndex:0]);
        assert([query(bundle,Operation::StorageReadText,@"large.txt")[@"value"] length]==TLinkJSSDK::MaxTransferBytes);
        save(project,@"storage/oversized",[NSMutableData dataWithLength:TLinkJSSDK::MaxTransferBytes+1]);
        assert(code(query(bundle,Operation::StorageReadText,@"oversized"),@"output_limit"));
        assert(code(query(bundle,Operation::StorageSha256,@"oversized"),@"output_limit"));
        assert([query(bundle,Operation::StorageExists,@"oversized")[@"value"] boolValue]);
        NSDictionary *largeStat=query(bundle,Operation::StorageStat,@"oversized")[@"value"];
        assert([largeStat[@"sizeBytes"] isEqual:[@(TLinkJSSDK::MaxTransferBytes+1) stringValue]]&&largeStat.count==5);
        save(project,@"storage/escaped",[NSMutableData dataWithLength:TLinkJSSDK::MaxTransferBytes]);
        assert([query(bundle,Operation::StorageReadText,@"escaped")[@"value"] length]==TLinkJSSDK::MaxTransferBytes);
        assert([[NSFileManager defaultManager] createDirectoryAtPath:[project stringByAppendingPathComponent:@"storage/subdir"] withIntermediateDirectories:YES attributes:nil error:nil]);
        text(root,@"outside/secret.txt",@"outside");
        NSString *secret=[root stringByAppendingPathComponent:@"outside/secret.txt"];
        assert(symlink(secret.fileSystemRepresentation,[project stringByAppendingPathComponent:@"storage/symlink"].fileSystemRepresentation)==0);
        assert(symlink([root stringByAppendingPathComponent:@"outside"].fileSystemRepresentation,[project stringByAppendingPathComponent:@"storage/escape"].fileSystemRepresentation)==0);
        assert(link(secret.fileSystemRepresentation,[project stringByAppendingPathComponent:@"storage/hardlink"].fileSystemRepresentation)==0);
        assert(mkfifo([project stringByAppendingPathComponent:@"storage/fifo"].fileSystemRepresentation,0600)==0);
        for(NSString *path in @[@"symlink",@"escape/secret.txt",@"fifo",@"subdir"]){
            assert(code(query(bundle,Operation::StorageReadText,path),@"invalid_argument"));
            assert(code(query(bundle,Operation::StorageExists,path),@"invalid_argument"));
            assert(code(query(bundle,Operation::StorageStat,path),@"invalid_argument"));
            assert(code(query(bundle,Operation::StorageSha256,path),@"invalid_argument"));
        }
        for(Operation operation:{Operation::StorageReadText,Operation::StorageExists,Operation::StorageStat,Operation::StorageSha256})assert(code(query(bundle,operation,@"hardlink"),@"permission_denied"));
        {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert(code(query(bundle,Operation::StorageReadText,@"hello.txt"),@"busy"));assert(code(query(bundle,Operation::StorageStat,@"hello.txt"),@"busy"));assert(code(query(bundle,Operation::StorageSha256,@"hello.txt"),@"busy"));}
        {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,2048);TLinkNativeBudgetScope scope(parent);
            assert(code(query(bundle,Operation::StorageReadText,@"hello.txt"),@"timeout"));assert(TLinkCurrentNativeBudget()==parent);}
        {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),16);TLinkNativeBudgetScope scope(parent);
            assert(code(query(bundle,Operation::StorageReadText,@"hello.txt"),@"output_limit"));assert(code(query(bundle,Operation::StorageStat,@"hello.txt"),@"output_limit"));assert(code(query(bundle,Operation::StorageSha256,@"hello.txt"),@"output_limit"));assert(TLinkCurrentNativeBudget()==parent);}
        assert(code(S::invoke(Operation::StorageReadText,@"hello.txt",bundle,S::Stop{}),@"cancelled"));
        text(project,@"storage/chunks",[@"a" stringByPaddingToLength:24576 withString:@"a" startingAtIndex:0]);
        __block unsigned checks=0;
        NSDictionary *cancelled=[bundle storageAtRelativePath:@"chunks" operation:@"readText" stop:^NSString *{return ++checks>=7?@"cancelled":nil;}];
        assert(code(cancelled,@"cancelled")&&!cancelled[@"value"]);
        text(project,@"storage/metadataRace",@"baseline");
        __block unsigned metadataChecks=0;
        NSDictionary *metadataChanged=[bundle storageAtRelativePath:@"metadataRace" operation:@"stat" stop:^NSString *{
            if(++metadataChecks==6)assert(truncate([project stringByAppendingPathComponent:@"storage/metadataRace"].fileSystemRepresentation,1)==0);
            return nil;
        }];
        assert(metadataChecks>=6&&code(metadataChanged,@"context_changed")&&!metadataChanged[@"value"]);
        text(project,@"storage/metadataRaceAfterBox",@"baseline");
        metadataChecks=0;
        metadataChanged=[bundle storageAtRelativePath:@"metadataRaceAfterBox" operation:@"stat" stop:^NSString *{
            if(++metadataChecks==7)assert(truncate([project stringByAppendingPathComponent:@"storage/metadataRaceAfterBox"].fileSystemRepresentation,1)==0);
            return nil;
        }];
        assert(metadataChecks>=7&&code(metadataChanged,@"context_changed")&&!metadataChanged[@"value"]);
        metadataChecks=0;
        NSDictionary *lateStopped=[bundle storageAtRelativePath:@"empty.txt" operation:@"stat" stop:^NSString *{
            return ++metadataChecks==8?@"cancelled":nil;
        }];
        assert(metadataChecks==8&&code(lateStopped,@"cancelled")&&!lateStopped[@"value"]);
        checks=0;NSDictionary *changed=[bundle storageAtRelativePath:@"chunks" operation:@"readText" stop:^NSString *{
            if(++checks==7)assert(truncate([project stringByAppendingPathComponent:@"storage/chunks"].fileSystemRepresentation,1)==0);return nil;}];
        assert(code(changed,@"context_changed")&&!changed[@"value"]);
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,identity[0],identity[1],@"storage",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert([context[@"text"][@"ok"] toBool]&&[[context[@"text"][@"value"] toString] isEqual:@"Tiếng Việt 👩🏽‍💻"]);
            assert([[context[@"json"][@"value"][@"name"] toString] isEqual:@"fixture"]&&[context[@"exists"][@"value"] toBool]);
            assert(![context[@"absent"][@"value"] toBool]&&[[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([[context[@"stat"][@"value"] toObject] isEqual:emptyStat]);
            assert([[context[@"digest"][@"value"] toObject] isEqual:emptyDigest]);
            JSValue *late=[context[@"device"][@"storage"] invokeMethod:@"readText" withArguments:@[@"hello.txt"]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]);
        }
        {S::Admission a,b,c,d;assert(a&&b&&c&&d);JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,bundle,@"rootfull",@"native",@"cross-tu-admission",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert([[context[@"text"][@"code"] toString] isEqual:@"busy"]&&[[context[@"exists"][@"code"] toString] isEqual:@"busy"]);}

        text(project,@"storage/adopt.txt",@"adopted");
        struct stat identity{};NSError *descriptorError=nil;
        int descriptor=[bundle openStorageReadOnlyDescriptor:@"adopt.txt" stop:^NSString *{return nil;} identity:&identity error:&descriptorError];
        assert(descriptor>=0&&identity.st_nlink==1&&S_ISREG(identity.st_mode));
        assert([bundle storageReadOnlyPath:@"adopt.txt" matchesIdentity:&identity stop:^NSString *{return nil;} error:&descriptorError]);
        char chunk[8]={};assert(read(descriptor,chunk,sizeof(chunk))==7);assert(close(descriptor)==0);
        assert(rename([project stringByAppendingPathComponent:@"storage/adopt.txt"].fileSystemRepresentation,
                      [project stringByAppendingPathComponent:@"storage/original.txt"].fileSystemRepresentation)==0);
        text(project,@"storage/adopt.txt",@"replacement");
        assert(![bundle storageReadOnlyPath:@"adopt.txt" matchesIdentity:&identity stop:^NSString *{return nil;} error:&descriptorError]);
        assert([descriptorError.userInfo[@"code"] isEqual:@"context_changed"]);
        text(project,@"storage/raced/file.txt",@"data");
        __block unsigned raceChecks=0;
        NSDictionary *raced=[bundle storageAtRelativePath:@"raced/file.txt" operation:@"readText" stop:^NSString *{
            if(++raceChecks==6)assert(rename([project stringByAppendingPathComponent:@"storage/raced"].fileSystemRepresentation,
                [root stringByAppendingPathComponent:@"moved-child"].fileSystemRepresentation)==0);
            return nil;
        }];
        assert(code(raced,@"context_changed")&&!raced[@"value"]);
        text(project,@"storage/linkrace",@"data");raceChecks=0;
        raced=[bundle storageAtRelativePath:@"linkrace" operation:@"exists" stop:^NSString *{
            if(++raceChecks==5)assert(link([project stringByAppendingPathComponent:@"storage/linkrace"].fileSystemRepresentation,
                [root stringByAppendingPathComponent:@"linked-file"].fileSystemRepresentation)==0);
            return nil;
        }];
        assert(code(raced,@"context_changed")&&!raced[@"value"]);
        NSString *moved=[root stringByAppendingPathComponent:@"Moved.tl"];
        assert([[NSFileManager defaultManager] moveItemAtPath:project toPath:moved error:nil]);
        text(project,@"storage/hello.txt",@"replacement");
        assert([query(bundle,Operation::StorageReadText,@"hello.txt")[@"value"] isEqual:@"Tiếng Việt 👩🏽‍💻"]);
        assert(!S::pending()&&!TLinkCurrentNativeBudget());
        NSString *empty=[root stringByAppendingPathComponent:@"Empty.tl"];
        save(empty,@"manifest.json",[NSJSONSerialization dataWithJSONObject:manifest() options:0 error:nil]);text(empty,@"main.js",@"module.exports=0;");
        TLinkJSManifest *emptyBundle=[TLinkJSManifest openBundle:empty error:&error];assert(emptyBundle);
        assert(![query(emptyBundle,Operation::StorageExists,@"file")[@"value"] boolValue]);
        assert(![[NSFileManager defaultManager] fileExistsAtPath:[empty stringByAppendingPathComponent:@"storage"]]);
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 storage pinned-descriptor/UTF-8/JSON/limits and shared JSCore checks PASS; full runners/device unqualified.");
}return 0;}
