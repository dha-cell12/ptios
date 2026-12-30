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
    @"requiredCapabilities":@[@"storage.open",@"file.close"],@"optionalCapabilities":@[@"file.stat",@"file.readAtBase64"]};}
static void save(NSString *root,NSString *name,NSString *text){
    NSString *path=[root stringByAppendingPathComponent:name];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([text writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil]);
}
static bool code(NSDictionary *reply,NSString *expected){return [reply[@"code"] isEqual:expected];}
int main(){@autoreleasepool{
    NSString *root=[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
    @try {
        save(root,@"manifest.json",@"{\"name\":\"File fixture\",\"runtime\":\"javascriptcore\",\"apiVersion\":2,\"entry\":\"main.js\",\"coordinateSpace\":\"native-pixels\",\"execution\":\"auto\",\"profile\":\"core\",\"requiredCapabilities\":[\"storage.open\",\"file.close\"],\"optionalCapabilities\":[\"file.stat\",\"file.readAtBase64\"]}");
        save(root,@"main.js",@"this.opened=device.storage.open('data','rb'); this.file=opened.value; this.first=file.readLine(); this.stat=file.stat(); this.positional=file.readAtBase64(4,3); this.positionAfter=file.tell(); this.positionalInvalid=file.readAtBase64(true,3); this.rewind=file.seek('set',0); this.base64=file.readBase64(3); this.invalid=file.readText(true); this.other=device.storage.open('data').value; this.closed=file.close();");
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
        assert(code(deniedRun.call(deniedToken,@"readAtBase64",@[@0,@1],ready),@"permission_denied"));
        assert(code(deniedRun.call(deniedToken,@"tell",@[],ready),@"ok"));
        assert(code(deniedRun.call(deniedToken,@"close",@[],ready),@"ok"));
        NSString *openDeniedRoot=[root stringByAppendingPathComponent:@"OpenDenied.tl"];
        deniedManifest[@"requiredCapabilities"]=@[@"file.close"];
        deniedManifest[@"optionalCapabilities"]=@[@"file.readAtBase64"];
        deniedManifestData=[NSJSONSerialization dataWithJSONObject:deniedManifest options:0 error:nil];
        save(openDeniedRoot,@"manifest.json",[[NSString alloc] initWithData:deniedManifestData encoding:NSUTF8StringEncoding]);
        save(openDeniedRoot,@"main.js",@"module.exports=0;");save(openDeniedRoot,@"storage/data",@"denied");
        TLinkJSManifest *openDeniedBundle=[TLinkJSManifest openBundle:openDeniedRoot error:&error];assert(openDeniedBundle);
        S::FileRun openDeniedRun(openDeniedBundle);
        auto openDenied=openDeniedRun.open(@"data",@"r",ready);assert(code(openDenied,@"ok"));
        assert(code(openDeniedRun.call(openDenied[@"value"][@"token"],@"readAtBase64",@[@0,@1],ready),@"permission_denied"));
        openDeniedRun.closeAll();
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
        const NSDictionary *expectedReadAt=@{@"schema":@"file_read_at_base64_v2",@"base64":@"dHdv",@"bytes":@3,
            @"offset":@"4",@"nextOffset":@"7",@"eof":@NO};
        assert([run.call(first,@"readAtBase64",@[@4,@3],ready)[@"value"] isEqual:expectedReadAt]);
        NSDictionary *tail=run.call(first,@"readAtBase64",@[@6,@99],ready)[@"value"];
        assert([tail[@"base64"] isEqual:@"bwo="]&&[tail[@"bytes"] isEqual:@2]&&[tail[@"nextOffset"] isEqual:@"8"]&&[tail[@"eof"] isEqual:@YES]);
        NSDictionary *empty=run.call(first,@"readAtBase64",@[@99,@1],ready)[@"value"];
        assert([empty[@"base64"] isEqual:@""]&&[empty[@"bytes"] isEqual:@0]&&[empty[@"nextOffset"] isEqual:@"99"]&&[empty[@"eof"] isEqual:@YES]);
        assert([run.call(first,@"readAtBase64",@[@1,@0],ready)[@"value"][@"eof"] isEqual:@NO]);
        assert([run.call(first,@"tell",@[],ready)[@"value"][@"offset"] isEqual:@"3"]);
        {
            auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),8);
            TLinkNativeBudgetScope scope(parent);
            NSDictionary *limited=run.call(first,@"readAtBase64",@[@0,@3],ready);
            assert(code(limited,@"output_limit")&&!limited[@"value"]&&TLinkCurrentNativeBudget()==parent);
        }
        assert([run.call(first,@"tell",@[],ready)[@"value"][@"offset"] isEqual:@"3"]);
        for(NSArray *bad in @[@[],@[@0],@[@0,@1,@2],@[@YES,@1],@[@1,@YES],@[@0,@524289],@[@-1,@1],@[@0,@-1],
            @[@1.5,@1],@[@0,@1.5],@[@"0",@1],@[@9007199254740991ULL,@1],
            @[[NSDecimalNumber decimalNumberWithString:@"1.0000000000000000001"],@1]]){
            assert(code(run.call(first,@"readAtBase64",bad,ready),@"invalid_argument"));
        }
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
        assert(code(run.call(first,@"readAtBase64",@[@0,@1],ready),@"expired"));
        NSDictionary *fresh=run.open(@"data",@"rb",ready);assert(code(fresh,@"ok")&&![fresh[@"value"][@"token"] isEqual:first]);
        NSNumber *freshToken=fresh[@"value"][@"token"];
        std::thread foreign([&]{@autoreleasepool{assert(code(run.call(freshToken,@"tell",@[],ready),@"owner_mismatch"));assert(code(run.call(freshToken,@"stat",@[],ready),@"owner_mismatch"));assert(code(run.call(freshToken,@"readAtBase64",@[@0,@1],ready),@"owner_mismatch"));}});foreign.join();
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
        NSDictionary *lastByte=run.call(largeToken,@"readAtBase64",@[@(TLinkJSSDK::MaxTransferBytes),@1],ready)[@"value"];
        assert([lastByte[@"base64"] isEqual:@"AA=="]&&[lastByte[@"eof"] isEqual:@YES]);
        assert([run.call(largeToken,@"tell",@[],ready)[@"value"][@"offset"] isEqual:@"0"]);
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
        for(unsigned boundary:{14u,17u}){
            save(root,@"storage/readAtRace",@"metadata");
            auto readRace=run.open(@"readAtRace",@"r",ready);assert(code(readRace,@"ok"));
            unsigned checks=0;
            S::Stop raced=[&]{
                if(++checks==boundary)assert(truncate([root stringByAppendingPathComponent:@"storage/readAtRace"].fileSystemRepresentation,1)==0);
                return (NSString *)nil;
            };
            NSDictionary *changed=run.call(readRace[@"value"][@"token"],@"readAtBase64",@[@0,@8],raced);
            assert(checks>=boundary&&code(changed,@"context_changed")&&!changed[@"value"]);
            assert(code(run.call(readRace[@"value"][@"token"],@"readAtBase64",@[@0,@1],ready),@"expired"));
        }
        auto cancelledAt=run.open(@"data",@"r",ready);assert(code(cancelledAt,@"ok"));
        unsigned readChecks=0;
        S::Stop lateCancel=[&]{return ++readChecks>=14?@"cancelled":nil;};
        NSDictionary *cancelledRead=run.call(cancelledAt[@"value"][@"token"],@"readAtBase64",@[@0,@8],lateCancel);
        assert(code(cancelledRead,@"cancelled")&&!cancelledRead[@"value"]);
        assert(code(run.call(cancelledAt[@"value"][@"token"],@"readAtBase64",@[@0,@1],ready),@"expired"));
        save(root,@"storage/readAtReplaced",@"original");
        auto replacedAt=run.open(@"readAtReplaced",@"r",ready);assert(code(replacedAt,@"ok"));
        save(root,@"storage/readAtReplaced",@"new");
        NSDictionary *replacedRead=run.call(replacedAt[@"value"][@"token"],@"readAtBase64",@[@0,@1],ready);
        assert(code(replacedRead,@"context_changed")&&!replacedRead[@"value"]);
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
            assert([[context[@"positional"][@"value"] toObject] isEqual:expectedReadAt]&&
                [[context[@"positionAfter"][@"value"][@"offset"] toString] isEqual:@"4"]&&
                [[context[@"positionalInvalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([[context[@"base64"][@"value"][@"base64"] toString] isEqual:@"b25l"]&&[[context[@"invalid"][@"code"] toString] isEqual:@"invalid_argument"]);
            assert([context[@"closed"][@"ok"] toBool]&&[context[@"file"][@"token"] isUndefined]&&[context[@"file"][@"path"] isUndefined]);
            assert([context[@"file"][@"write"] isUndefined]);
            JSValue *late=[context[@"other"] invokeMethod:@"readText" withArguments:@[@3]];
            assert([[late[@"code"] toString] isEqual:@"cancelled"]);
            JSValue *latePositional=[context[@"other"] invokeMethod:@"readAtBase64" withArguments:@[@0,@3]];
            assert([[latePositional[@"code"] toString] isEqual:@"cancelled"]);
            JSValue *cleanup=[context[@"other"] invokeMethod:@"close" withArguments:@[]];assert([cleanup[@"value"][@"alreadyClosed"] toBool]);
            JSValue *newOpen=[context[@"device"][@"storage"] invokeMethod:@"open" withArguments:@[@"data"]];
            assert([[newOpen[@"code"] toString] isEqual:@"cancelled"]);
        }
        assert(!S::pending()&&!TLinkCurrentNativeBudget());
    }@finally{[[NSFileManager defaultManager] removeItemAtPath:root error:nil];}
    puts("SDK v2 owned read-only FileHandle descriptor/limit/identity/terminal and shared JSCore fixture PASS; full Apple runners/device unqualified.");
}return 0;}
