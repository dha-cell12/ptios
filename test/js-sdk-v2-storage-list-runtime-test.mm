#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include "../shared/jsruntime/TLinkJSStorageListBindings.h"
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include <cassert>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
namespace S=TLinkJSSDK::Storage;
namespace L=TLinkJSSDK::Storage::Listing;
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
static void save(NSString *root,NSString *relative,NSString *value){
    NSString *path=[root stringByAppendingPathComponent:relative];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([value writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil]);
}
static void directory(NSString *path){assert([[NSFileManager defaultManager] createDirectoryAtPath:path withIntermediateDirectories:YES attributes:nil error:nil]);}
static NSDictionary *manifest(bool allowed){
    return @{@"name":@"List fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
        @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
        @"requiredCapabilities":allowed?@[@"storage.list"]:@[],@"optionalCapabilities":@[]};
}
static TLinkJSManifest *bundle(NSString *project,bool allowed){
    NSDictionary *descriptor=manifest(allowed);NSData *data=[NSJSONSerialization dataWithJSONObject:descriptor options:0 error:nil];
    save(project,@"manifest.json",[[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding]);
    save(project,@"main.js",@"this.list=device.storage.list({path:'',limit:2});");
    NSError *error=nil;TLinkJSManifest *value=[TLinkJSManifest openBundle:project error:&error];assert(value);return value;
}
static NSDictionary *query(TLinkJSManifest *b,NSString *path,id limit){
    return S::invokeList(@{@"path":path,@"limit":limit},b,[]{return (NSString *)nil;});
}
static void fails(NSDictionary *reply,NSString *expected){assert(code(reply,expected)&&![reply[@"ok"] boolValue]&&!reply[@"value"]);}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try{
        NSString *project=[root stringByAppendingPathComponent:@"Fixture.tl"];
        TLinkJSManifest *b=bundle(project,true);
        fails(query(b,@"",@128),@"not_found");
        save(project,@"storage/a",@"");save(project,@"storage/z.txt",@"abc");
        save(project,@"storage/bdir/private-canary.txt",@"secret");save(project,@"storage/中文",@"sample");
        NSDictionary *reply=query(b,@"",@2);
        NSDictionary *expected=@{@"ok":@YES,@"code":@"ok",@"value":@{
            @"schema":@"storage_list_v2",@"entries":@[
                @{@"name":@"a",@"kind":@"file",@"sizeBytes":@"0"},
                @{@"name":@"bdir",@"kind":@"directory",@"sizeBytes":NSNull.null}],
            @"totalCount":@4,@"truncated":@YES,@"atomic":@NO,@"deviceQualified":@NO}};
        assert([reply isEqual:expected]);
        NSDictionary *all=query(b,@"",@128)[@"value"];
        assert([all[@"entries"] count]==4&&![all[@"truncated"] boolValue]&&[all[@"entries"][2][@"sizeBytes"] isEqual:@"3"]&&
            [all[@"entries"][3][@"name"] isEqual:@"中文"]);
        NSDictionary *nested=query(b,@"bdir",@2)[@"value"];assert([nested[@"totalCount"] intValue]==1&&
            [nested[@"entries"][0][@"name"] isEqual:@"private-canary.txt"]);
        NSData *encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        NSString *json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];
        assert([json rangeOfString:@"private-canary"].location==NSNotFound&&[json rangeOfString:project].location==NSNotFound);
        for(NSString *path in @[@"/",@"../",@"a",@"bdir/../",@"bdir//x",@".PTIOS-SDK-STAGE-x",@"bdir/",@"bdir\\x"])
            fails(query(b,path,@1),@"invalid_argument");
        for(id limit in @[@0,@129,@YES,@1.5,@"2",NSNull.null,[NSDecimalNumber decimalNumberWithString:@"1.0000000000000001"]])
            fails(query(b,@"",limit),@"invalid_argument");
        fails(S::invokeList(@{@"path":@""},b,[]{return (NSString *)nil;}),@"invalid_argument");
        fails(S::invokeList(@{@"path":@"",@"limit":@1,@"extra":@1},b,[]{return (NSString *)nil;}),@"invalid_argument");
        TLinkJSManifest *denied=bundle([root stringByAppendingPathComponent:@"Denied.tl"],false);
        fails(query(denied,@"",@1),@"permission_denied");
        {S::Admission a,c,d,e;assert(a&&c&&d&&e);fails(query(b,@"",@1),@"busy");}
        {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),32);TLinkNativeBudgetScope scope(parent);
            fails(query(b,@"",@1),@"output_limit");assert(TLinkCurrentNativeBudget()==parent);}
        fails(S::invokeList(@{@"path":@"",@"limit":@1},b,[]{return @"cancelled";}),@"cancelled");
        // Determine the exact last caller check in a successful manifest run;
        // a mutation there is after boxing/encoding, before pure final rejoin.
        __block unsigned checks=0;
        assert(code([b listStorageAtRelativePath:@"" limit:1 stop:^NSString *{++checks;return nil;}],@"ok"));
        const unsigned lastCheck=checks;assert(lastCheck>0);checks=0;
        NSString *omitted=[project stringByAppendingPathComponent:@"storage/z.txt"];
        reply=[b listStorageAtRelativePath:@"" limit:1 stop:^NSString *{
            if(++checks==lastCheck)assert(truncate(omitted.fileSystemRepresentation,1)==0);
            return nil;
        }];fails(reply,@"context_changed");assert(checks==lastCheck);
        // A replaced ancestor is never rejoined by name even if new contents
        // happen to have the same names and sizes.
        checks=0;assert(code([b listStorageAtRelativePath:@"bdir" limit:1 stop:^NSString *{++checks;return nil;}],@"ok"));
        const unsigned nestedLast=checks;checks=0;
        NSString *from=[project stringByAppendingPathComponent:@"storage/bdir"],*moved=[root stringByAppendingPathComponent:@"moved"];
        reply=[b listStorageAtRelativePath:@"bdir" limit:1 stop:^NSString *{
            if(++checks==nestedLast){assert(rename(from.fileSystemRepresentation,moved.fileSystemRepresentation)==0);
                save(project,@"storage/bdir/private-canary.txt",@"secret");}
            return nil;
        }];fails(reply,@"context_changed");assert(checks==nestedLast);
        // One unsafe entry invalidates the entire result even when limit=1.
        NSString *storage=[project stringByAppendingPathComponent:@"storage"];
        NSString *unsafe=[storage stringByAppendingPathComponent:@"zz-unsafe"];
        assert(symlink(omitted.fileSystemRepresentation,unsafe.fileSystemRepresentation)==0);
        fails(query(b,@"",@1),@"invalid_argument");fails(query(b,@"zz-unsafe",@1),@"invalid_argument");
        assert(unlink(unsafe.fileSystemRepresentation)==0);
        assert(link(omitted.fileSystemRepresentation,unsafe.fileSystemRepresentation)==0);
        fails(query(b,@"",@1),@"permission_denied");assert(unlink(unsafe.fileSystemRepresentation)==0);
        assert(mkfifo(unsafe.fileSystemRepresentation,0600)==0);
        fails(query(b,@"",@1),@"invalid_argument");assert(unlink(unsafe.fileSystemRepresentation)==0);
        unsafe=[storage stringByAppendingPathComponent:@".PTIOS-SDK-STAGE-canary"];
        save(project,@"storage/.PTIOS-SDK-STAGE-canary",@"not-visible");
        reply=query(b,@"",@1);fails(reply,@"context_changed");
        encoded=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        json=[[NSString alloc] initWithData:encoded encoding:NSUTF8StringEncoding];
        assert([json rangeOfString:@"canary"].location==NSNotFound);assert(unlink(unsafe.fileSystemRepresentation)==0);
        // Bound enumeration independent of return limit.
        directory([storage stringByAppendingPathComponent:@"bulk"]);
        for(size_t i=0;i<L::MaxEntries;++i)
            save(project,[NSString stringWithFormat:@"storage/bulk/f%04lu",(unsigned long)i],@"");
        NSDictionary *bulk=query(b,@"bulk",@128)[@"value"];
        assert([bulk[@"entries"] count]==128&&[bulk[@"totalCount"] unsignedIntegerValue]==L::MaxEntries&&[bulk[@"truncated"] boolValue]);
        save(project,@"storage/bulk/f9999",@"");fails(query(b,@"bulk",@1),@"output_limit");
        // Actual JS entry across profiles using the same bounded provider.
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            JSContext *context=[JSContext new];
            assert(TLinkJSSDKRun(context,b,identity[0],identity[1],@"storage-list",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            NSDictionary *actual=[context[@"list"] toObject];assert(code(actual,@"ok")&&[actual[@"value"][@"entries"] count]==2&&
                [actual[@"value"][@"entries"][0][@"name"] isEqual:@"a"]);
        }
        assert(!S::pending()&&!TLinkCurrentNativeBudget());
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("Storage list actual Foundation/descriptor chain, exact metadata and bounded read-only JS observation PASS; device not qualified.");
}return 0;}
