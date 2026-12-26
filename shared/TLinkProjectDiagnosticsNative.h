#ifndef TLINK_PROJECT_DIAGNOSTICS_NATIVE_H
#define TLINK_PROJECT_DIAGNOSTICS_NATIVE_H
#import <Foundation/Foundation.h>
#import <dispatch/dispatch.h>
#include "TLinkProjectDiagnosticsFiles.h"
#include "TLinkNativeBudget.h"

static inline NSString *SCProjectDiagnosticText(const char *value){return [NSString stringWithUTF8String:value];}
static inline bool SCProjectDiagnosticSelection(id value,TLinkProjectDiagnostics::Selection &out){
    if(![value isKindOfClass:NSString.class]||[value length]>TLinkProjectDiagnostics::MaxPathBytes)return false;
    NSData *bytes=[value dataUsingEncoding:NSUTF8StringEncoding allowLossyConversion:NO];
    if(!bytes||!bytes.length||bytes.length>TLinkProjectDiagnostics::MaxPathBytes)return false;
    const std::string path(static_cast<const char *>(bytes.bytes),bytes.length);
    return TLinkProjectDiagnostics::selected(path,out);
}
static inline NSDictionary *SCProjectDiagnosticResult(const TLinkProjectDiagnostics::Result &result){
    using namespace TLinkProjectDiagnostics;
    if(result.error!=Error::None)return @{@"schema":@"project_diagnostics_v1",@"version":@1,@"status":@"unavailable",
        @"scope":@"ptios_selected_script_bundle",@"error":SCProjectDiagnosticText(name(result.error)),@"atomic":@NO,@"readOnly":@YES,
        @"remoteSupported":@NO,@"pathsReturned":@NO,@"fileContentsReturned":@NO};
    const auto &c=result.counts;const auto &p=result.plist;
    const bool partial=c.partial()||p.state!=PlistState::Parsed||p.entry!=Field::Valid||p.orientation!=Field::Valid;
    return @{@"schema":@"project_diagnostics_v1",@"version":@1,@"status":partial?@"partial":@"observed",
        @"scope":@"ptios_selected_script_bundle",@"atomic":@NO,@"readOnly":@YES,@"remoteSupported":@NO,@"pathsReturned":@NO,@"fileContentsReturned":@NO,
        @"metadata":@{@"visited":@(c.visited),@"files":@(c.files),@"directories":@(c.directories),@"logicalBytes":[NSString stringWithFormat:@"%llu",(unsigned long long)c.logicalBytes],
            @"unsafeSkipped":@(c.unsafe),@"hiddenSkipped":@(c.hidden),@"nestedProjectsSkipped":@(c.nested),@"depthSkipped":@(c.depthSkipped),@"maxObservedDepth":@(c.maxDepth),
            @"entryLimitReached":@(c.entryLimit),@"byteLimitReached":@(c.byteLimit)},
        @"plist":@{@"source":@"selected_bundle_info_plist",@"status":SCProjectDiagnosticText(name(p.state)),@"entryStatus":SCProjectDiagnosticText(name(p.entry)),
            @"entryKind":SCProjectDiagnosticText(name(p.entryKind)),@"orientationStatus":SCProjectDiagnosticText(name(p.orientation)),
            @"orientationCode":p.orientation==Field::Valid?(id)@(p.orientationCode):[NSNull null]},
        @"limits":@{@"entries":@(MaxEntries),@"depth":@(MaxDepth),@"logicalBytes":[NSString stringWithFormat:@"%llu",(unsigned long long)MaxLogicalBytes],
            @"plistBytes":@(MaxPlistBytes)}};
}
template<class Inspect>static inline NSDictionary *SCProjectDiagnosticExecute(const TLinkProjectDiagnostics::Selection &selection,
    TLinkNativeBudgetPtr budget,Inspect inspect){
    @try{try{
        if(!budget||budget->stopped()||!TLinkProjectDiagnostics::validSelection(selection))return nil;
        TLinkNativeBudgetScope scope(budget);
        const auto stop=[&]{return budget->stopped();};
        const auto result=inspect(selection,stop);if(stop())return nil;
        NSDictionary *reply=SCProjectDiagnosticResult(result);
        NSData *wire=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        if(stop()||!wire||wire.length>4096||!budget->outputAllowed(wire.length)||stop())return nil;
        return reply;
    }catch(...){return nil;}}@catch(NSException *exception){(void)exception;return nil;}
}
// Admission is held before enqueue; the child's absolute deadline begins at
// submission and inherits any caller budget. Only immutable selection and
// fixed typed result cross queues. No always-on worker or path API is added.
template<class Inspect>static inline bool SCProjectDiagnosticSubmitSelection(const TLinkProjectDiagnostics::Selection &selection,
    TLinkNativeBudgetPtr parent,Inspect inspect,void (^completion)(NSDictionary *)){
    @try{try{
        if(![NSThread isMainThread]||!completion||!TLinkProjectDiagnostics::validSelection(selection))return false;
        auto admission=std::make_shared<TLinkProjectDiagnostics::Admission>();if(!*admission)return false;
        auto budget=parent?std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(.75),parent):
            std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(.75),4096);
        if(budget->stopped())return false;
        const TLinkProjectDiagnostics::Selection captured=selection;
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT,0),^{@autoreleasepool{
            NSDictionary *reply=*admission?SCProjectDiagnosticExecute(captured,budget,inspect):nil;
            admission->release();
            dispatch_async(dispatch_get_main_queue(),^{completion(reply);});
        }});
        return true;
    }catch(...){return false;}}@catch(NSException *exception){(void)exception;return false;}
}
static inline bool SCProjectDiagnosticSubmit(NSString *selectedPath,void (^completion)(NSDictionary *)){
    @try{try{
        if(![NSThread isMainThread]||::geteuid()!=501||![[NSBundle mainBundle].bundleIdentifier isEqual:@"com.tlinkauto.streamcontrol"])return false;
        TLinkProjectDiagnostics::Selection selection;
        if(!SCProjectDiagnosticSelection(selectedPath,selection))return false;
        return SCProjectDiagnosticSubmitSelection(selection,TLinkCurrentNativeBudget(),[](const auto &project,const auto &stop){
            return TLinkProjectDiagnostics::inspectManaged(project,stop);
        },completion);
    }catch(...){return false;}}@catch(NSException *exception){(void)exception;return false;}
}
#endif
