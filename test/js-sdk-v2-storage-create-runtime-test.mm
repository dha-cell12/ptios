#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSManifest.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cassert>
#include <cstdio>

static NSDictionary *manifest(){
    return @{@"name":@"Create-only storage fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
        @"requiredCapabilities":@[@"storage.writeText",@"storage.writeJSON",@"storage.readText",@"storage.readJSON"],@"optionalCapabilities":@[]};
}
static NSString *child(NSString *parent,NSString *name){return [parent stringByAppendingPathComponent:name];}
static NSData *utf8(NSString *value){return [value dataUsingEncoding:NSUTF8StringEncoding];}
static void directory(NSString *path){
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);
    assert(chmod(path.fileSystemRepresentation,0700)==0);
}
static void save(NSString *path,NSData *data){assert([data writeToFile:path atomically:YES]);}
static bool exists(NSString *path){struct stat st{};return lstat(path.fileSystemRepresentation,&st)==0;}
static NSData *contents(NSString *path){return [NSData dataWithContentsOfFile:path];}
static NSString *stageName(NSString *storage){
    for(NSString *name in [[NSFileManager defaultManager] contentsOfDirectoryAtPath:storage error:nil])
        if([name hasPrefix:@".ptios-sdk-stage-"])return name;
    return nil;
}
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
static NSDictionary *create(TLinkJSManifest *bundle,NSString *path,NSData *data,BOOL json=NO){
    return [bundle createStorageAtRelativePath:path data:data requireJSON:json stop:^NSString *{return nil;}];
}
static void success(NSDictionary *reply,NSString *target,NSData *data){
    assert(code(reply,@"ok")&&[reply[@"ok"] boolValue]);
    NSDictionary *value=reply[@"value"];assert([value[@"bytesWritten"] unsignedLongLongValue]==data.length&&[value[@"created"] boolValue]);
    assert([value[@"mode"] isEqual:@"createExclusive"]&&[value[@"atomic"] boolValue]&&![value[@"crashDurable"] boolValue]);
    struct stat st{};assert(lstat(target.fileSystemRepresentation,&st)==0&&S_ISREG(st.st_mode)&&st.st_nlink==1);
    assert((st.st_mode&0777)==0600&&st.st_uid==geteuid());
    assert([contents(target) isEqual:data]);
}
static NSString *prepare(NSString *trusted,NSString *name,NSString *entry){
    NSString *project=child(trusted,name);directory(project);directory(child(project,@"storage"));
    save(child(project,@"manifest.json"),[NSJSONSerialization dataWithJSONObject:manifest() options:0 error:nil]);
    save(child(project,@"main.js"),utf8(entry));return project;
}
static TLinkJSManifest *admit(NSString *trusted,NSString *project){
    NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:trusted error:&error];
    assert(bundle&&[bundle.manifest isEqual:manifest()]);return bundle;
}
static void nativeCases(NSString *root){
    NSString *project=prepare(root,@"Native.tl",@"");
    NSString *storage=child(project,@"storage");
    TLinkJSManifest *bundle=admit(root,project);
    success(create(bundle,@"hello.txt",utf8(@"Ti\u1ebfng Vi\u1ec7t")),child(storage,@"hello.txt"),utf8(@"Ti\u1ebfng Vi\u1ec7t"));
    success(create(bundle,@"empty.txt",utf8(@"")),child(storage,@"empty.txt"),utf8(@""));
    const uint8_t exact[]={0xef,0xbb,0xbf,'x',0};
    NSData *raw=[NSData dataWithBytes:exact length:sizeof(exact)];
    success(create(bundle,@"raw.txt",raw),child(storage,@"raw.txt"),raw);
    success(create(bundle,@"scalar.json",utf8(@"null"),YES),child(storage,@"scalar.json"),utf8(@"null"));
    assert([bundle storageAtRelativePath:@"scalar.json" operation:@"readJSON" stop:^NSString *{return nil;}][@"value"]==NSNull.null);
    NSDictionary *duplicate=create(bundle,@"hello.txt",utf8(@"changed"));
    assert(code(duplicate,@"context_changed")&&[duplicate[@"reason"] isEqual:@"destination_exists"]);
    assert([contents(child(storage,@"hello.txt")) isEqual:utf8(@"Ti\u1ebfng Vi\u1ec7t")]);
    for(NSString *path in @[@"",@"../main.js",@"/tmp/forbidden",@"x/../y",@"x//y",@"x:y",@"x\\y",@".PTIOS-SDK-STAGE-reserved"]){
        assert(![create(bundle,path,utf8(@"denied"))[@"ok"] boolValue]);
    }
    assert(![create(bundle,@"uncreated/leaf",utf8(@"denied"))[@"ok"] boolValue]&&!exists(child(storage,@"uncreated")));
    const uint8_t malformed[]={0xc3,0x28};
    assert(![create(bundle,@"binary",[NSData dataWithBytes:malformed length:sizeof(malformed)])[@"ok"] boolValue]&&!exists(child(storage,@"binary")));
    for(NSString *json in @[@"{broken}",@"{\"key\":1,\"k\\u0065y\":2}",@"\ufeff{}"]){
        assert(![create(bundle,@"invalid.json",utf8(json),YES)[@"ok"] boolValue]&&!exists(child(storage,@"invalid.json")));
    }
    NSMutableString *deep=[NSMutableString string];for(unsigned i=0;i<65;++i)[deep appendString:@"["];
    [deep appendString:@"0"];for(unsigned i=0;i<65;++i)[deep appendString:@"]"];
    assert(![create(bundle,@"tooDeep.json",utf8(deep),YES)[@"ok"] boolValue]&&!exists(child(storage,@"tooDeep.json")));
    NSData *limit=[NSMutableData dataWithLength:512*1024];
    success(create(bundle,@"max.txt",limit),child(storage,@"max.txt"),limit);
    assert(code(create(bundle,@"too-big.txt",[NSMutableData dataWithLength:512*1024+1]),@"output_limit")&&!exists(child(storage,@"too-big.txt")));
    NSDictionary *cancelled=[bundle createStorageAtRelativePath:@"cancelled.txt" data:utf8(@"x") requireJSON:NO stop:^NSString *{return @"cancelled";}];
    assert(code(cancelled,@"cancelled")&&!exists(child(storage,@"cancelled.txt")));

    // Stop during staging: destination absent and owned stage cleaned.
    NSString *cancelStage=child(storage,@"cancel-stage.txt");
    NSDictionary *duringStage=[bundle createStorageAtRelativePath:@"cancel-stage.txt" data:utf8(@"not published") requireJSON:NO stop:^NSString *{
        return stageName(storage)?@"cancelled":nil;
    }];
    assert(code(duringStage,@"cancelled")&&[duringStage[@"cleanupComplete"] boolValue]&&!exists(cancelStage)&&!stageName(storage));
    // An unrelated writer wins the path after our initial absence check.
    NSString *raceTarget=child(storage,@"winner.txt");__block BOOL winnerCreated=NO;
    NSDictionary *winner=[bundle createStorageAtRelativePath:@"winner.txt" data:utf8(@"ours") requireJSON:NO stop:^NSString *{
        if(!winnerCreated&&stageName(storage)){winnerCreated=YES;save(raceTarget,utf8(@"other"));}
        return nil;
    }];
    assert(winnerCreated&&code(winner,@"context_changed")&&[winner[@"reason"] isEqual:@"destination_exists"]);
    assert([contents(raceTarget) isEqual:utf8(@"other")]&&!stageName(storage));
    // A same-inode/same-size stage content edit is not mistaken for valid bytes.
    NSString *tampered=child(storage,@"tampered.txt");__block BOOL edited=NO;
    NSDictionary *tamper=[bundle createStorageAtRelativePath:@"tampered.txt" data:utf8(@"good") requireJSON:NO stop:^NSString *{
        NSString *name=stageName(storage);struct stat local{};
        if(!edited&&name&&lstat(child(storage,name).fileSystemRepresentation,&local)==0&&local.st_size==4){
            edited=YES;int fd=open(child(storage,name).fileSystemRepresentation,O_WRONLY|O_NOFOLLOW);
            assert(fd>=0&&pwrite(fd,"evil",4,0)==4&&close(fd)==0);
        }
        return nil;
    }];
    assert(edited&&code(tamper,@"context_changed")&&!exists(tampered)&&!stageName(storage));
    // A stop detected after the atomic rename cannot be reported as no effect or retried.
    NSString *published=child(storage,@"published.txt");
    NSDictionary *lateStop=[bundle createStorageAtRelativePath:@"published.txt" data:utf8(@"published") requireJSON:NO stop:^NSString *{
        return exists(published)?@"cancelled":nil;
    }];
    assert(code(lateStop,@"outcome_uncertain")&&[lateStop[@"effect"] isEqual:@"maybe_created"]&&![lateStop[@"retryable"] boolValue]);
    assert([contents(published) isEqual:utf8(@"published")]&&!stageName(storage));
    // Modifying an already-checked prefix during postcommit readback cannot create a false success.
    NSString *postTamper=child(storage,@"post-tamper.txt");__block unsigned postChecks=0;
    NSData *longData=utf8([@"x" stringByPaddingToLength:16384 withString:@"x" startingAtIndex:0]);
    NSDictionary *postChanged=[bundle createStorageAtRelativePath:@"post-tamper.txt" data:longData requireJSON:NO stop:^NSString *{
        if(exists(postTamper)&&++postChecks==3){
            int fd=open(postTamper.fileSystemRepresentation,O_WRONLY|O_NOFOLLOW);assert(fd>=0&&pwrite(fd,"z",1,0)==1&&close(fd)==0);
        }
        return nil;
    }];
    assert(postChecks>=3&&code(postChanged,@"outcome_uncertain")&&[postChanged[@"effect"] isEqual:@"maybe_created"]);
    assert(exists(postTamper)&&!stageName(storage));
    NSString *outside=child(root,@"outside.txt");save(outside,utf8(@"outside"));
    NSString *symlinkPath=child(storage,@"symlink"),*hardlinkPath=child(storage,@"hardlink"),*escape=child(storage,@"escape");
    assert(symlink(outside.fileSystemRepresentation,symlinkPath.fileSystemRepresentation)==0);
    assert(link(outside.fileSystemRepresentation,hardlinkPath.fileSystemRepresentation)==0);
    assert(symlink(root.fileSystemRepresentation,escape.fileSystemRepresentation)==0);
    for(NSString *path in @[@"symlink",@"hardlink"]){
        NSDictionary *failure=create(bundle,path,utf8(@"never"));
        assert(code(failure,@"context_changed")&&[failure[@"reason"] isEqual:@"destination_exists"]);
    }
    assert(![create(bundle,@"escape/escaped",utf8(@"never"))[@"ok"] boolValue]);
    struct stat st{};assert(lstat(symlinkPath.fileSystemRepresentation,&st)==0&&S_ISLNK(st.st_mode));
    assert(lstat(hardlinkPath.fileSystemRepresentation,&st)==0&&S_ISREG(st.st_mode)&&st.st_nlink==2);
    assert([contents(outside) isEqual:utf8(@"outside")]&&!exists(child(root,@"escaped")));
    NSError *error=nil;
    TLinkJSManifest *generic=[TLinkJSManifest openBundle:project error:&error];assert(generic);
    assert(code(create(generic,@"generic.txt",utf8(@"never")),@"permission_denied")&&!exists(child(storage,@"generic.txt")));
    NSString *undeclared=prepare(root,@"Undeclared.tl",@"");
    NSMutableDictionary *restricted=[manifest() mutableCopy];restricted[@"requiredCapabilities"]=@[@"storage.readText"];
    save(child(undeclared,@"manifest.json"),[NSJSONSerialization dataWithJSONObject:restricted options:0 error:nil]);
    TLinkJSManifest *readOnly=[TLinkJSManifest openBundle:undeclared underRoot:root error:nil];assert(readOnly);
    assert(code(create(readOnly,@"undeclared.txt",utf8(@"never")),@"permission_denied")&&!exists(child(child(undeclared,@"storage"),@"undeclared.txt")));
    NSString *unsafe=child(storage,@"unsafe");directory(unsafe);
    assert(chmod(unsafe.fileSystemRepresentation,0777)==0);
    assert(![create(bundle,@"unsafe/leaf",utf8(@"never"))[@"ok"] boolValue]&&!exists(child(unsafe,@"leaf")));
    assert(chmod(unsafe.fileSystemRepresentation,0700)==0);
    NSString *moved=child(root,@"Moved.tl");
    assert(rename(project.fileSystemRepresentation,moved.fileSystemRepresentation)==0);
    directory(project);directory(child(project,@"storage"));
    assert(![create(bundle,@"moved.txt",utf8(@"never"))[@"ok"] boolValue]);
    assert(!exists(child(child(moved,@"storage"),@"moved.txt"))&&!exists(child(child(project,@"storage"),@"moved.txt")));
}
static void screenshotCases(NSString *root){
    NSString *project=prepare(root,@"Screenshots.tl",@""),*storage=child(project,@"storage");
    NSMutableDictionary *screenManifest=[manifest() mutableCopy];
    screenManifest[@"requiredCapabilities"]=@[@"screen.capture",@"screen.screenshot"];
    save(child(project,@"manifest.json"),[NSJSONSerialization dataWithJSONObject:screenManifest options:0 error:nil]);
    TLinkJSManifest *bundle=[TLinkJSManifest openBundle:project underRoot:root error:nil];assert(bundle);
    NSData *png=[[NSData alloc] initWithBase64EncodedString:@"iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAIAAAD91JpzAAAAFElEQVR4nGP4z8DAAMIM/////w8AH+4F+7C4l8kAAAAASUVORK5CYII=" options:0];assert(png);
    __block unsigned calls=0;
    NSData *(^producer)(NSError **)=^NSData *(NSError **error){(void)error;++calls;return png;};
    NSString *(^okay)(void)=^NSString *{return nil;};
    const auto capture=[&](NSString *path,NSString *format){return [bundle createScreenshotAtRelativePath:path format:format produce:producer authorize:okay stop:okay];};
    success(capture(@"one.png",@"png"),child(storage,@"one.png"),png);assert(calls==1);
    NSDictionary *duplicate=capture(@"one.png",@"png");assert(code(duplicate,@"context_changed")&&[duplicate[@"reason"] isEqual:@"destination_exists"]&&calls==1);
    for(NSString *path in @[@"../escape.png",@"/tmp/escape.png",@"folder/../x.png",@"x.PNG",@".ptios-sdk-stage-reserved.png",@"x.jpg"])
        assert(code(capture(path,@"png"),@"invalid_argument"));
    assert(code(capture(@"x.png",@"gif"),@"invalid_argument")&&calls==1);
    assert(code(capture(@"missing/leaf.png",@"png"),@"not_found")&&calls==1);
    assert(!stageName(storage));
    TLinkJSManifest *generic=[TLinkJSManifest openBundle:project error:nil];assert(generic);
    assert(code([generic createScreenshotAtRelativePath:@"generic.png" format:@"png" produce:producer authorize:okay stop:okay],@"permission_denied")&&calls==1);
    NSString *restricted=prepare(root,@"ScreenRestricted.tl",@"");
    screenManifest[@"requiredCapabilities"]=@[@"screen.screenshot"];
    save(child(restricted,@"manifest.json"),[NSJSONSerialization dataWithJSONObject:screenManifest options:0 error:nil]);
    TLinkJSManifest *noCapture=[TLinkJSManifest openBundle:restricted underRoot:root error:nil];assert(noCapture);
    assert(code([noCapture createScreenshotAtRelativePath:@"forbidden.png" format:@"png" produce:producer authorize:okay stop:okay],@"permission_denied")&&calls==1);
    assert(code([bundle createScreenshotAtRelativePath:@"denied.png" format:@"png" produce:producer authorize:^NSString *{return @"license_required";} stop:okay],@"license_required")&&calls==1);
    assert(code([bundle createScreenshotAtRelativePath:@"stopped.png" format:@"png" produce:producer authorize:okay stop:^NSString *{return @"cancelled";}],@"cancelled")&&calls==1);
    NSDictionary *cap=[bundle createScreenshotAtRelativePath:@"large.png" format:@"png" produce:^NSData *(NSError **error){(void)error;return [NSMutableData dataWithLength:4*1024*1024+1];} authorize:okay stop:okay];
    assert(code(cap,@"output_limit")&&!exists(child(storage,@"large.png"))&&!stageName(storage));
    NSDictionary *wrongSignature=capture(@"wrong.jpg",@"jpeg");assert(code(wrongSignature,@"invalid_argument")&&!exists(child(storage,@"wrong.jpg"))&&calls==2);
    NSDictionary *producerTimeout=[bundle createScreenshotAtRelativePath:@"timeout.png" format:@"png" produce:^NSData *(NSError **error){
        if(error)*error=[NSError errorWithDomain:@"fixture" code:1 userInfo:@{@"code":@"timeout",NSLocalizedDescriptionKey:@"private detail"}];return nil;
    } authorize:okay stop:okay];
    assert(code(producerTimeout,@"timeout")&&!exists(child(storage,@"timeout.png"))&&[producerTimeout[@"error"] isEqual:@"Storage create unavailable"]);
    NSDictionary *producerConflict=[bundle createScreenshotAtRelativePath:@"conflict.png" format:@"png" produce:^NSData *(NSError **error){
        if(error)*error=[NSError errorWithDomain:@"fixture" code:1 userInfo:@{@"code":@"private path"}];return png;
    } authorize:okay stop:okay];
    assert(code(producerConflict,@"backend_unavailable")&&!exists(child(storage,@"conflict.png"))&&!stageName(storage));
    // A producer must use the descriptor already pinned before capture. Swapping
    // a writable directory while it runs is a context change, not a second walk.
    NSString *sub=child(storage,@"sub"),*moved=child(storage,@"old");directory(sub);
    NSDictionary *swap=[bundle createScreenshotAtRelativePath:@"sub/target.png" format:@"png" produce:^NSData *(NSError **error){
        (void)error;assert(rename(sub.fileSystemRepresentation,moved.fileSystemRepresentation)==0);directory(sub);return png;
    } authorize:okay stop:okay];
    assert(code(swap,@"context_changed")&&!exists(child(sub,@"target.png"))&&!exists(child(moved,@"target.png"))&&!stageName(sub)&&!stageName(moved));
    // An existing leaf after production is never overwritten or removed.
    NSString *winnerPath=child(storage,@"win.png");NSData *winnerBytes=utf8(@"other writer");
    NSDictionary *winner=[bundle createScreenshotAtRelativePath:@"win.png" format:@"png" produce:^NSData *(NSError **error){
        (void)error;save(winnerPath,winnerBytes);return png;
    } authorize:okay stop:okay];
    assert(code(winner,@"context_changed")&&[winner[@"reason"] isEqual:@"destination_exists"]&&[contents(winnerPath) isEqual:winnerBytes]);
    // Fences run once before capture, then immediately before and after publish.
    NSString *revokedPath=child(storage,@"revoked.png");
    NSDictionary *revoked=[bundle createScreenshotAtRelativePath:@"revoked.png" format:@"png" produce:producer authorize:^NSString *{
        return stageName(storage)?@"license_required":nil;
    } stop:okay];
    assert(code(revoked,@"license_required")&&[revoked[@"cleanupComplete"] boolValue]&&!exists(revokedPath)&&!stageName(storage));
    NSString *uncertainPath=child(storage,@"uncertain.png");
    NSDictionary *uncertain=[bundle createScreenshotAtRelativePath:@"uncertain.png" format:@"png" produce:producer authorize:^NSString *{
        return exists(uncertainPath)?@"license_required":nil;
    } stop:okay];
    assert(code(uncertain,@"outcome_uncertain")&&[uncertain[@"effect"] isEqual:@"maybe_created"]&&![uncertain[@"retryable"] boolValue]);
    assert([contents(uncertainPath) isEqual:png]&&!stageName(storage));
}
static void bootstrapCases(NSString *root){
    NSUInteger index=0;
    for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
        NSString *name=[NSString stringWithFormat:@"Runner%lu.tl",(unsigned long)index++];
        NSString *project=prepare(root,name,
            @"this.text=device.storage.writeText('hello.txt','hello');"
            @"this.json=device.storage.writeJSON('data.json',{items:[1,null,true]});"
            @"this.duplicate=device.storage.writeText('hello.txt','changed');"
            @"this.invalid=device.storage.writeText('../manifest.json','never');"
            @"this.badText=device.storage.writeText('bad.txt',String.fromCharCode(0xd800));"
            @"this.read=device.storage.readText('hello.txt');this.parsed=device.storage.readJSON('data.json');");
        TLinkJSManifest *bundle=admit(root,project);JSContext *context=[JSContext new];
        assert(TLinkJSSDKRun(context,bundle,identity[0],identity[1],@"fixture",^NSString *{return nil;},
            ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
        assert([context[@"text"][@"ok"] toBool]&&[context[@"json"][@"ok"] toBool]);
        assert([[context[@"duplicate"][@"code"] toString] isEqual:@"context_changed"]);
        assert(![context[@"invalid"][@"ok"] toBool]&&![context[@"badText"][@"ok"] toBool]);
        assert([[context[@"read"][@"value"] toString] isEqual:@"hello"]);
        assert([[context[@"parsed"][@"value"][@"items"] toObject] isEqual:(@[@1,NSNull.null,@YES])]);
        NSString *storage=child(project,@"storage");
        assert([contents(child(storage,@"hello.txt")) isEqual:utf8(@"hello")]&&!exists(child(storage,@"bad.txt")));
        NSData *json=contents(child(storage,@"data.json"));assert(json);
        NSDictionary *parsed=[NSJSONSerialization JSONObjectWithData:json options:0 error:nil];
        assert([parsed[@"items"] isEqual:(@[@1,NSNull.null,@YES])]);
        struct stat st{};assert(lstat(child(storage,@"data.json").fileSystemRepresentation,&st)==0&&(st.st_mode&0777)==0600);
        JSValue *late=[context[@"device"][@"storage"] invokeMethod:@"writeText" withArguments:@[@"late.txt",@"never"]];
        assert([[late[@"code"] toString] isEqual:@"cancelled"]&&!exists(child(storage,@"late.txt")));
    }
}
int main(){@autoreleasepool{
    NSString *root=child(NSTemporaryDirectory(),NSUUID.UUID.UUIDString);directory(root);
    @try{nativeCases(root);screenshotCases(root);bootstrapCases(root);}
    @finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 create-only storage Foundation/POSIX/shared JSCore fixture PASS.");
}return 0;}
