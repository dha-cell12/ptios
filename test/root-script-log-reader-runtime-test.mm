#import <Foundation/Foundation.h>
#include "../TLinkauto/TLinkauto/TLinkScriptLogReader.h"
#include <cassert>
#include <cstdio>

static void put(NSString *base,NSString *path,NSData *bytes){
    NSString *full=[base stringByAppendingPathComponent:path];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:full.stringByDeletingLastPathComponent
        withIntermediateDirectories:YES attributes:nil error:nil]);
    assert([bytes writeToFile:full atomically:YES]);
}
static NSData *utf8(NSString *text){return [text dataUsingEncoding:NSUTF8StringEncoding];}
static NSDictionary *run(NSString *root,NSString *name,NSString *state,NSString *failure){
    return @{@"bundle_path":[root stringByAppendingPathComponent:[@"scripts/" stringByAppendingString:name]],@"state":state,@"error":failure};
}
static void history(NSString *root,NSArray *runs){
    put(root,@"run-history/index.json",[NSJSONSerialization dataWithJSONObject:@{@"schema":@"run_history_v1",@"runs":runs} options:0 error:nil]);
}
int main(){@autoreleasepool{
    NSString *base=[NSTemporaryDirectory() stringByAppendingPathComponent:[@"ptios-log-reader-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    assert([[NSFileManager defaultManager] createDirectoryAtPath:base withIntermediateDirectories:NO attributes:nil error:nil]);
    @try{
        NSString *root=[base stringByAppendingPathComponent:@"TLinkauto"];
        put(root,@"coreutils/ScriptRuntime/output",utf8(@"STALE LEGACY OUTPUT"));
        NSArray *records=@[run(root,@"SDK v2 Examples/Runtime.tl",@"finished",@""),run(root,@"Other.tl",@"failed",@"Required capability unavailable")];
        history(root,records);
        put(root,@"scripts/SDK v2 Examples/Runtime.tl/_logs/latest.log",utf8(@"[SDK_V2_TEST_PASS] Runtime Tiếng Việt 👩🏽‍💻"));
        put(root,@"scripts/Other.tl/_logs/latest.log",utf8(@"OTHER SCRIPT OUTPUT"));
        NSDictionary *snapshot=TLinkScriptLogSnapshot(root,nil);
        assert([snapshot[@"text"] containsString:@"SDK_V2_TEST_PASS"]&&[snapshot[@"text"] containsString:@"Status: finished"]);
        assert(![snapshot[@"text"] containsString:@"STALE LEGACY"]);
        snapshot=TLinkScriptLogSnapshot(root,[root stringByAppendingPathComponent:@"scripts/Other.tl"]);
        assert([snapshot[@"text"] containsString:@"OTHER SCRIPT"]&&[snapshot[@"text"] containsString:@"Required capability unavailable"]);
        assert(!TLinkScriptLogProject(root,[root stringByAppendingPathComponent:@"scripts/../Outside.tl"]));
        assert(!TLinkScriptLogProject(root,@"/outside/Runtime.tl"));
        assert(!TLinkScriptLogRead(root,@"../outside",100));
        assert(!TLinkScriptLogRead(root,@"/outside",100));
        NSString *log=[root stringByAppendingPathComponent:@"scripts/SDK v2 Examples/Runtime.tl/_logs/latest.log"];
        assert(unlink(log.fileSystemRepresentation)==0);
        NSString *outside=[base stringByAppendingPathComponent:@"outside"];
        put(base,@"outside",utf8(@"PRIVATE OUTSIDE"));
        assert(symlink(outside.fileSystemRepresentation,log.fileSystemRepresentation)==0);
        assert(![TLinkScriptLogSnapshot(root,nil)[@"text"] containsString:@"PRIVATE OUTSIDE"]);
        assert(unlink(log.fileSystemRepresentation)==0);
        assert(mkfifo(log.fileSystemRepresentation,0600)==0);
        assert(!TLinkScriptLogRead(root,@"scripts/SDK v2 Examples/Runtime.tl/_logs/latest.log",512*1024));
        assert(unlink(log.fileSystemRepresentation)==0);
        put(root,@"scripts/SDK v2 Examples/Runtime.tl/_logs/latest.log",[NSMutableData dataWithLength:512*1024+1]);
        assert(!TLinkScriptLogRead(root,@"scripts/SDK v2 Examples/Runtime.tl/_logs/latest.log",512*1024));
        assert([TLinkScriptLogSnapshot(root,nil)[@"text"] containsString:@"No console output"]);
        history(root,@[run(root,@"NoOutput.tl",@"finished",@"")]);
        assert([TLinkScriptLogSnapshot(root,nil)[@"text"] containsString:@"Status: finished"]);
        history(root,@[]);assert([TLinkScriptLogSnapshot(root,nil)[@"text"] isEqual:@"STALE LEGACY OUTPUT"]);
        put(root,@"run-history/index.json",utf8(@"invalid JSON"));
        assert([TLinkScriptLogSnapshot(root,nil)[@"project"] isEqual:@""]);
        assert([[[NSString alloc] initWithData:[NSData dataWithContentsOfFile:outside] encoding:NSUTF8StringEncoding] isEqual:@"PRIVATE OUTSIDE"]);
        std::puts("Root script log reader actual Foundation/POSIX PASS: v2 over stale output, selected run, error status, Unicode, missing logs, bounds, traversal, FIFO and link refusal; read-only.");
    }@finally{
        assert([base.lastPathComponent hasPrefix:@"ptios-log-reader-"]);
        assert([[NSFileManager defaultManager] removeItemAtPath:base error:nil]);
    }
}}
