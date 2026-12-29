#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import "../shared/jsruntime/TLinkJSSDKBootstrap.h"
#include "../shared/jsruntime/TLinkJSStorageFileBindings.h"
#include <cassert>
#include <cstdio>
#include <unistd.h>
#include <thread>
namespace S=TLinkJSSDK::Storage;
static NSDictionary *manifest(){return @{@"name":@"File fixture",@"runtime":@"javascriptcore",@"apiVersion":@2,@"entry":@"main.js",
    @"coordinateSpace":@"native-pixels",@"execution":@"auto",@"profile":@"core",
    @"requiredCapabilities":@[@"storage.open",@"file.close"],@"optionalCapabilities":@[@"file.stat"]};}
static void save(NSString *root,NSString *name,NSString *text){
    NSString *path=[root stringByAppendingPathComponent:name];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([text writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil]);
}
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try {
        save(root,@"manifest.json",@"{\"name\":\"File fixture\",\"runtime\":\"javascriptcore\",\"apiVersion\":2,\"entry\":\"main.js\",\"coordinateSpace\":\"native-pixels\",\"execution\":\"auto\",\"profile\":\"core\",\"requiredCapabilities\":[\"storage.open\",\"file.close\"],\"optionalCapabilities\":[\"file.stat\"]}");
        save(root,@"main.js",@"this.opened=device.storage.open('data','rb'); this.file=opened.value; this.first=file.readLine(); this.stat=file.stat(); this.rewind=file.seek('set',0); this.base64=file.readBase64(3); this.invalid=file.readText(true); this.other=device.storage.open('data').value; this.closed=file.close();");
        save(root,@"storage/data",@"one\ntwo\n");save(root,@"storage/replaced",@"before");save(root,@"storage/linked",@"link");
        NSError *error=nil;TLinkJSManifest *bundle=[TLinkJSManifest openBundle:root error:&error];assert(bundle&&[bundle.manifest isEqual:manifest()]);
        NSDictionary *caps=TLinkJSSDKCapabilities(@"rootfull",@"helper")[@"features"][@"storage.open"];
        assert([caps[@"supportedModes"] isEqual:(@[@"r",@"rb"])]&&![caps[@"writable"] boolValue]&&[caps[@"qualification"] isEqual:@"not_run"]);
        S::Stop ready=[]{return (NSString *)nil;};S::FileRun run(bundle);
        NSString *deniedRoot=[root stringByAppendingPathComponent:@"Denied.tl"];
        NSMutableDictionary *deniedManifest=[manifest() mutableCopy];deniedManifest[@"optionalCapabilities"]=@[];
        NSData *deniedManifestData=[NSJSONSerialization dataWithJSONObject:deniedManifest options:0 error:nil];
        save(deniedRoot,@"manifest.json",[[NSString alloc] initWithData:deniedManifestData encoding:NSUTF8StringEncoding]);
        save(deniedRoot,@"main.js",@"module.exports=0;");save(deniedRoot,@"storage/data",@"denied");
        TLinkJSManifest *deniedBundle=[TLinkJSManifest openBundle:deniedRoot error:&error];assert(deniedBundle);
        S::FileRun deniedRun(deniedBundle);
        auto denied=deniedRun.open(@"data",@"r",ready);assert(code(denied,@"ok"));
        id deniedToken=denied[@"value"][@"token"];
        assert(code(deniedRun.call(deniedToken,@"stat",@[],ready),@"permission_denied"));
        assert(code(deniedRun.call(deniedToken,@"tell",@[],ready),@"ok"));
        assert(code(deniedRun.call(deniedToken,@"close",@[],ready),@"ok"));
        assert(code(run.open(@"data",@"w",ready),@"invalid_argument"));
        assert(code(run.open(@"../main.js",@"r",ready),@"invalid_argument"));
        assert(code(run.open(@"missing",@"r",ready),@"not_found"));
        NSMutableArray *tokens=[NSMutableArray array];
        for(size_t i=0;i<TLinkJSSDK::MaxOpenFiles;++i){
            NSDictionary *opened=run.open(@"data",@"r",ready);assert(code(opened,@"ok"));[tokens addObject:opened[@"value"][@"token"]];
        }
        assert(code(run.open(@"data",@"r",ready),@"busy"));
        NSNumber *first=tokens.firstObject;
        assert([run.call(first,@"readText",@[@3],ready)[@"value"][@"text"] isEqual:@"one"]);
        assert([run.call(first,@"tell",@[],ready)[@"value"][@"offset"] isEqual:@"3"]);
        const NSDictionary *expectedStat=@{@"schema":@"storage_stat_v2",@"kind":@"file",@"sizeBytes":@"8",@"atomic":@NO,@"deviceQualified":@NO};
        assert([run.call(first,@"stat",@[],ready)[@"value"] isEqual:expectedStat]);
        assert([run.call(first,@"tell",@[],ready)[@"value"][@"offset"] isEqual:@"3"]);
        assert(code(run.call(first,@"stat",@[@0],ready),@"invalid_argument"));
        assert(code(run.call(first,@"readText",@[@YES],ready),@"invalid_argument"));
        assert(code(run.call(first,@"readText",@[[NSDecimalNumber decimalNumberWithString:@"3.0000000000000000001"]],ready),@"invalid_argument"));
        assert(code(run.call(first,@"seek",@[@"set",@0],ready),@"ok"));
        assert([run.call(first,@"readBase64",@[@3],ready)[@"value"][@"base64"] isEqual:@"b25l"]);
        assert(code(run.call(first,@"close",@[],S::Stop{}),@"ok"));
        assert([run.call(first,@"close",@[],S::Stop{})[@"value"][@"alreadyClosed"] boolValue]);
        assert(code(run.call(first,@"tell",@[],ready),@"expired"));assert(code(run.call(first,@"stat",@[],ready),@"expired"));
        NSDictionary *fresh=run.open(@"data",@"rb",ready);assert(code(fresh,@"ok")&&![fresh[@"value"][@"token"] isEqual:first]);
        NSNumber *freshToken=fresh[@"value"][@"token"];
        std::thread foreign([&]{@autoreleasepool{assert(code(run.call(freshToken,@"tell",@[],ready),@"owner_mismatch"));assert(code(run.call(freshToken,@"stat",@[],ready),@"owner_mismatch"));}});foreign.join();
        for(NSUInteger i=1;i<tokens.count;++i)assert(code(run.call(tokens[i],@"close",@[],ready),@"ok"));
        {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),8);TLinkNativeBudgetScope scope(parent);
            assert(code(run.open(@"data",@"r",ready),@"output_limit"));assert(TLinkCurrentNativeBudget()==parent);}
        const uint8_t binaryBytes[]={0xc3,0x28};
        NSString *binaryPath=[root stringByAppendingPathComponent:@"storage/binary"];
        assert([[NSData dataWithBytes:binaryBytes length:sizeof(binaryBytes)] writeToFile:binaryPath atomically:YES]);
        NSDictionary *binary=run.open(@"binary",@"rb",ready);assert(code(binary,@"ok"));
        id binaryToken=binary[@"value"][@"token"];
        assert(code(run.call(binaryToken,@"readText",@[@2],ready),@"invalid_argument"));
        assert(code(run.call(binaryToken,@"seek",@[@"set",@0],ready),@"ok"));
        assert([run.call(binaryToken,@"readBase64",@[@2],ready)[@"value"][@"base64"] isEqual:@"wyg="]);
        assert(code(run.call(binaryToken,@"close",@[],ready),@"ok"));
        NSString *largePath=[root stringByAppendingPathComponent:@"storage/large"];
        assert([[NSMutableData dataWithLength:TLinkJSSDK::MaxTransferBytes+1] writeToFile:largePath atomically:YES]);
        NSDictionary *large=run.open(@"large",@"rb",ready);assert(code(large,@"ok"));
        id largeToken=large[@"value"][@"token"];
        NSDictionary *chunk=run.call(largeToken,@"readBase64",@[@(TLinkJSSDK::MaxTransferBytes)],ready);
        assert(code(chunk,@"ok")&&[chunk[@"value"][@"bytes"] unsignedLongLongValue]==TLinkJSSDK::MaxTransferBytes);
        chunk=run.call(largeToken,@"readBase64",@[@1],ready);assert(code(chunk,@"ok")&&[chunk[@"value"][@"bytes"] intValue]==1);
        assert(code(run.call(largeToken,@"close",@[],ready),@"ok"));
        auto stale=run.open(@"replaced",@"r",ready);assert(code(stale,@"ok"));
        save(root,@"storage/replaced",@"after");assert(code(run.call(stale[@"value"][@"token"],@"readText",@[@6],ready),@"context_changed"));
        assert(code(run.call(stale[@"value"][@"token"],@"tell",@[],ready),@"expired"));
        save(root,@"storage/statRace",@"metadata");
        auto statRace=run.open(@"statRace",@"r",ready);assert(code(statRace,@"ok"));
        unsigned statChecks=0;
        S::Stop drift=[&]{if(++statChecks==7)assert(truncate([root stringByAppendingPathComponent:@"storage/statRace"].fileSystemRepresentation,1)==0);return (NSString *)nil;};
        assert(code(run.call(statRace[@"value"][@"token"],@"stat",@[],drift),@"context_changed"));
        assert(code(run.call(statRace[@"value"][@"token"],@"stat",@[],ready),@"expired"));
        auto linked=run.open(@"linked",@"r",ready);assert(code(linked,@"ok"));
        NSString *from=[root stringByAppendingPathComponent:@"storage/linked"],*to=[root stringByAppendingPathComponent:@"storage/alias"];
        assert(link(from.fileSystemRepresentation,to.fileSystemRepresentation)==0);
        assert(code(run.call(linked[@"value"][@"token"],@"readText",@[@4],ready),@"context_changed"));
        assert(code(run.open(@"alias",@"r",ready),@"permission_denied"));
        assert(unlink(to.fileSystemRepresentation)==0);
        {S::Admission a,b,c,d;assert(a&&b&&c&&d);assert(code(run.call(freshToken,@"tell",@[],ready),@"busy"));}
        S::Stop cancel=[]{return @"cancelled";};
        assert(code(run.call(freshToken,@"tell",@[],cancel),@"cancelled"));run.closeAll();
        assert(code(run.open(@"data",@"r",ready),@"cancelled"));assert(code(run.call(freshToken,@"close",@[],ready),@"ok"));
        for(NSArray *identity in @[@[@"rootfull",@"native"],@[@"rootfull",@"helper"],@[@"trollstore",@"native"]]){
            JSContext *context=[JSContext new];assert(TLinkJSSDKRun(context,bundle,identity[0],identity[1],@"fixture",^NSString *{return nil;},
                ^(NSString *level,NSString *message){(void)level;(void)message;},^BOOL{return YES;}));
            assert([context[@"opened"][@"ok"] toBool]&&[[context[@"first"][@"value"][@"text"] toString] isEqual:@"one"]);
            assert([[context[@"stat"][@"value"] toObject] isEqual:expectedStat]);
            assert([[context[@"base64"][@"value"][@"base64"] toString] isEqual:@"b25l"]&&[[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([context[@"closed"][@"ok"] toBool]&&[context[@"file"][@"token"] isUndefined]&&[context[@"file"][@"path"] isUndefined]);
            assert([context[@"file"][@"write"] isUndefined]);
            JSValue *late=[context[@"other"] invokeMethod:@"readText" withArguments:@[@3]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]);
            JSValue *cleanup=[context[@"other"] invokeMethod:@"close" withArguments:@[]];assert([cleanup[@"value"][@"alreadyClosed"] toBool]);
            JSValue *newOpen=[context[@"device"][@"storage"] invokeMethod:@"open" withArguments:@[@"data"]];
            assert([[newOpen[@"code"] toString] isEqual:@"cancelled"]);
        }
        assert(!S::pending()&&!TLinkCurrentNativeBudget());
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 owned read-only FileHandle descriptor/limit/identity/terminal and shared JSCore fixture PASS; full Apple runners/device unqualified.");
}return 0;}
