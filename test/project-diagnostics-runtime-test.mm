#import <Foundation/Foundation.h>
#include "../shared/TLinkProjectDiagnosticsNative.h"
#include "apple-fixture-main-run-loop.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
using namespace TLinkProjectDiagnostics;
static const char *info="<plist version=\"1.0\"><dict><key>Entry</key><string>main.js</string><key>FrontApp</key><string>private.marker</string><key>Orientation</key><integer>1</integer></dict></plist>";
static void writeFixture(int dir,const char *name,const char *bytes){
    FD fd(::openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600));assert(fd.get()>=0);
    const size_t length=std::strlen(bytes);size_t offset=0;
    while(offset<length){const ssize_t n=::write(fd.get(),bytes+offset,length-offset);assert(n>0);offset+=size_t(n);}
}
struct Fixture {
    std::string path;FD root,project;Selection selection{{"Project.tl"}};
    Fixture(){
        char pattern[]="/tmp/tlink-project-native-XXXXXX";char *created=::mkdtemp(pattern);assert(created);path=created;
        root.set(::open(path.c_str(),DirectoryFlags));assert(root.get()>=0&&::mkdirat(root.get(),"Project.tl",0700)==0);
        project.set(::openat(root.get(),"Project.tl",DirectoryFlags));assert(project.get()>=0);
        writeFixture(project.get(),"main.js","private.script.content");writeFixture(project.get(),"info.plist",info);
    }
    ~Fixture(){
        assert(::unlinkat(project.get(),"main.js",0)==0&&::unlinkat(project.get(),"info.plist",0)==0);
        project.set(-1);assert(::unlinkat(root.get(),"Project.tl",AT_REMOVEDIR)==0);root.set(-1);assert(::rmdir(path.c_str())==0);
    }
    auto inspector(std::shared_ptr<std::atomic<unsigned>> calls)const{
        const std::string captured=path;
        return [captured,calls](const Selection &selection,const auto &stop){
            ++*calls;const Owner owner{::geteuid(),::getegid()};Chain chain;
            assert(![NSThread isMainThread]&&TLinkCurrentNativeBudget());
            if(!chain.begin(::open(captured.c_str(),DirectoryFlags),true,owner))return failure(Error::RootUnavailable);
            return inspectSelected(chain,selection,owner,stop,NoHook{});
        };
    }
};
static void resultCases(){
    Selection selection;
    assert(SCProjectDiagnosticSelection(@"/var/mobile/Library/TLinkauto/scripts/Group/Test.tl",selection)&&selection.parts.size()==2);
    assert(!SCProjectDiagnosticSelection(@"/var/mobile/Library/TLinkauto/scripts/../Test.tl",selection));
    assert(!SCProjectDiagnosticSelection(@"/var/mobile/Library/TLinkauto/scripts2/Test.tl",selection));
    assert(!SCProjectDiagnosticSelection(@42,selection));
    const unichar bad[]={ 'a',0,'b' };
    NSString *nul=[[NSString alloc] initWithCharacters:bad length:3];
    NSString *withNul=[@"/var/mobile/Library/TLinkauto/scripts/" stringByAppendingString:[nul stringByAppendingString:@".tl"]];
    assert(!SCProjectDiagnosticSelection(withNul,selection));
    NSDictionary *badResult=SCProjectDiagnosticResult(failure(Error::Changed));
    assert([badResult[@"status"] isEqual:@"unavailable"]&&[badResult[@"error"] isEqual:@"changed_during_observation"]&&!badResult[@"metadata"]&&!badResult[@"plist"]);
    Result valid;valid.plist=parsePlist(info);valid.counts.admit();valid.counts.file(123);
    NSDictionary *reply=SCProjectDiagnosticResult(valid);
    assert([reply[@"schema"] isEqual:@"project_diagnostics_v1"]&&[reply[@"status"] isEqual:@"observed"]);
    assert([reply[@"metadata"][@"logicalBytes"] isEqual:@"123"]&&[reply[@"plist"][@"entryKind"] isEqual:@"main_js"]);
    for(NSString *key in @[@"remoteSupported",@"pathsReturned",@"fileContentsReturned",@"atomic"])assert(reply[key]&&![reply[key] boolValue]);
    auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(1),16);
    auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeDeadline(.75),parent);
    bool called=false;
    auto inspect=[&](const auto &,const auto &){called=true;assert(TLinkCurrentNativeBudget()==child);return valid;};
    assert(!SCProjectDiagnosticExecute(selection,child,inspect)&&called&&parent->reason()==TLinkNativeStop::OutputLimit&&!TLinkCurrentNativeBudget());
    auto expired=std::make_shared<TLinkNativeBudget>(nullptr,1,4096);called=false;
    assert(!SCProjectDiagnosticExecute(selection,expired,inspect)&&!called);
}
static void asynchronousCases(){
    Fixture fixture;auto calls=std::make_shared<std::atomic<unsigned>>(0);
    TLinkAppleFixtureMainLoop::Completion done;auto *signal=&done;
    auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),4096);
    assert(SCProjectDiagnosticSubmitSelection(fixture.selection,parent,fixture.inspector(calls),^(NSDictionary *reply){
        assert([NSThread isMainThread]&&!TLinkCurrentNativeBudget()&&reply&&calls->load()==1&&!active());
        assert([reply[@"status"] isEqual:@"observed"]&&[reply[@"metadata"][@"files"] intValue]==2);
        assert([reply[@"plist"][@"entryKind"] isEqual:@"main_js"]&&[reply[@"plist"][@"orientationCode"] intValue]==1);
        NSData *wire=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
        NSString *json=[[NSString alloc] initWithData:wire encoding:NSUTF8StringEncoding];
        assert(wire.length<=4096&&![json containsString:@"private.marker"]&&![json containsString:@"private.script.content"]&&![json containsString:@"Project.tl"]&&![json containsString:@"main.js"]);
        signal->signal();
    }));
    done.wait(5,"M1b project async snapshot");
    assert(!active());
    auto cancelled=std::make_shared<TLinkNativeCancellation>();
    auto stopped=std::make_shared<TLinkNativeBudget>(cancelled,TLinkNativeDeadline(5),4096);
    cancelled->cancel();
    assert(!SCProjectDiagnosticSubmitSelection(fixture.selection,stopped,fixture.inspector(calls),^(NSDictionary *r){(void)r;assert(false);}));
    {Admission first,second;assert(first&&second&&!SCProjectDiagnosticSubmitSelection(fixture.selection,nullptr,fixture.inspector(calls),^(NSDictionary *r){(void)r;assert(false);}));}
    assert(!active()&&calls->load()==1);
    assert(!SCProjectDiagnosticSubmit(@"/var/mobile/Library/TLinkauto/scripts/Project.tl",^(NSDictionary *r){(void)r;assert(false);}));
    // In-flight cancellation of an admitted worker. Completion is nil, no
    // partial payload and no admission retained by the main-queue callback.
    TLinkAppleFixtureMainLoop::Completion cancelledDone;auto *cancelSignal=&cancelledDone;
    auto token=std::make_shared<TLinkNativeCancellation>();
    auto cancelParent=std::make_shared<TLinkNativeBudget>(token,TLinkNativeDeadline(5),4096);
    dispatch_semaphore_t started=dispatch_semaphore_create(0);
    auto waitInspector=[started](const Selection &,const auto &stop){
        dispatch_semaphore_signal(started);
        while(!stop())std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return failure(Error::Cancelled);
    };
    assert(SCProjectDiagnosticSubmitSelection(fixture.selection,cancelParent,waitInspector,^(NSDictionary *r){
        assert([NSThread isMainThread]&&!r&&!active());cancelSignal->signal();
    }));
    assert(dispatch_semaphore_wait(started,dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC))==0);token->cancel();
    cancelledDone.wait(5,"M1b cancellation");assert(!active());
}
int main(){@autoreleasepool{
    resultCases();asynchronousCases();
    puts("M1b Foundation passed: typed fixed response, no raw fields, real fixture descriptor snapshot on worker, main completion, parent output/cancellation and pre-enqueue admission. No iOS project/device was accessed.");
}}
