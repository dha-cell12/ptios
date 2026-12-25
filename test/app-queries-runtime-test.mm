#include "../shared/TLinkAppQueriesNative.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
namespace A=TLinkAppQueries;
struct Fixture {
    unsigned calls=0,mode=0;std::string queried;
    std::shared_ptr<TLinkNativeCancellation> cancellation;
    TLinkNativeBudgetPtr parent;
};
static A::Running app(std::string bundle="test.app",int64_t pid=12,uint64_t birth=100){
    A::Running r;r.kind=A::Kind::Application;r.before={bundle,pid,birth};r.after=r.before;r.executableName="App";
    r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/test.app/App";return r;
}
static A::Handler handler(std::string bundle="test.app"){
    A::Handler r;r.kind=A::Kind::Application;r.bundleBefore=r.bundleAfter=bundle;r.schemeBefore=r.schemeAfter="demo";
    r.installedBefore=r.installedAfter=r.associatedBefore=r.associatedAfter=true;return r;
}
static std::string largeExecutable(unsigned mode){return std::string(A::MaxExecutable,mode==15?'"':'x');}
static void running(void *context,A::RunningObservation &raw,const std::function<bool()> &stop){
    auto &f=*static_cast<Fixture *>(context);++f.calls;
    assert(TLinkCurrentNativeBudget()&&TLinkCurrentNativeBudget()!=f.parent&&TLinkCurrentNativeBudget()->deadline()<=f.parent->deadline());
    if(f.mode==1)throw std::runtime_error("provider detail must not escape");
    if(f.mode==2)[NSException raise:@"fixture" format:@"private provider detail"];
    if(f.mode==3){f.cancellation->cancel();assert(stop());}
    if(f.mode==4)assert(stop());
    if(f.mode==5)return; // Installed registry without observed processes is unknown, not empty-complete.
    auto r=app();
    if(f.mode==6)r.after.birth++;
    if(f.mode==7)r.kind=A::Kind::Extension;
    if(f.mode==8)r.registeredAfter="/updated/test.app/App";
    if(f.mode==9)assert(raw.rows.add(app("test.app",99)));
    if(f.mode==10||f.mode==15){for(unsigned n=0;n<64;++n){auto large=app(std::string(250,'a')+std::to_string(n),n+1);
            large.executableName=largeExecutable(f.mode);large.registeredBefore=large.registeredAfter=large.observedBefore=large.observedAfter="/a.app/"+large.executableName;
            assert(raw.rows.add(large));}return;}
    assert(raw.rows.add(r));raw.foregroundBefore=raw.foregroundAfter=r.before;
    if(f.mode==11)raw.foregroundAfter.pid++;
    if(f.mode==13)raw.support=A::Support::Unsupported;
    if(f.mode==14)raw.support=A::Support::Unavailable;
    if(f.mode==12){assert(!TLinkCurrentNativeBudget()->outputAllowed(1000000));assert(stop());}
}
static void handlers(void *context,const std::string &scheme,A::HandlerObservation &raw,const std::function<bool()> &stop){
    auto &f=*static_cast<Fixture *>(context);++f.calls;f.queried=scheme;assert(scheme=="demo"&&!stop());
    if(f.mode==5)return;
    auto r=handler();if(f.mode==6)r.schemeAfter="other";if(f.mode==7)r.installedAfter=false;
    assert(raw.rows.add(handler("test.z"))&&raw.rows.add(r)&&raw.rows.add(r));
}
static TLinkAppQueryProvider provider(Fixture &f){TLinkAppQueryProvider p;p.context=&f;p.runningSupport=p.handlerSupport=A::Support::Reported;p.running=running;p.handlers=handlers;return p;}
static NSDictionary *run(Fixture &f,NSDictionary *request,const std::function<bool()> &actor=[]{return false;},size_t output=65536){
    f.parent=std::make_shared<TLinkNativeBudget>(f.cancellation,TLinkNativeDeadline(5),output);
    NSDictionary *reply;
    {TLinkNativeBudgetScope scope(f.parent);reply=TLinkRunAppQuery(request,provider(f),actor);assert(TLinkCurrentNativeBudget()==f.parent);}
    assert(!TLinkCurrentNativeBudget()&&!A::pending());return reply;
}
static NSDictionary *query(NSDictionary *reply,NSString *label=@"success"){
    if(![reply[@"ok"] boolValue])fprintf(stderr,"A2a %s: expected ok=true, actual error=%s\n",
        label.UTF8String,[[reply[@"error"] description] UTF8String]?:"<missing>");
    assert([reply[@"ok"] boolValue]);NSDictionary *value=reply[@"query"];
    assert([value[@"schema"] isEqual:@"app_query_v1"]&&![value[@"complete"] boolValue]&&![value[@"verified"] boolValue]&&![value[@"deviceQualified"] boolValue]&&[value[@"readOnly"] boolValue]);
    NSData *json=[NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];assert(json&&json.length<=32768);
    NSString *text=[[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];assert(![text containsString:@"/private/"]&&![text containsString:@"secret"]);return value;
}
static bool matchesFailure(NSDictionary *reply,NSString *code,NSString *label){
    const bool matched=![reply[@"ok"] boolValue]&&[reply[@"error"] isEqual:code];
    if(!matched){
        fprintf(stderr,"A2a %s: expected ok=false error=%s, actual ok=%s error=%s status=%s\n",
            label.UTF8String,code.UTF8String,[[reply[@"ok"] description] UTF8String]?:"<missing>",
            [[reply[@"error"] description] UTF8String]?:"<missing>",[[reply[@"query"][@"status"] description] UTF8String]?:"<missing>");
        fflush(stderr);
    }
    return matched;
}
static void failure(NSDictionary *reply,NSString *code,NSString *label){assert(matchesFailure(reply,code,label));}
static void requestCases(){
    unsigned failures=0;
    for(NSArray *test in @[
        @[@"not-dictionary",@[]],@[@"missing-operation",@{}],@[@"unknown-operation",@{@"operation":@"unknown"}],
        @[@"inventory-with-url",@{@"operation":@"running",@"url":@"demo:x"}],
        @[@"boolean-limit",@{@"operation":@"running",@"limit":@YES}],@[@"zero-limit",@{@"operation":@"running",@"limit":@0}],
        @[@"over-limit",@{@"operation":@"running",@"limit":@65}],@[@"fractional-limit",@{@"operation":@"running",@"limit":@1.1}],
        @[@"unknown-key",@{@"operation":@"running",@"extra":@1}],@[@"missing-url",@{@"operation":@"urlHandler"}],
        @[@"nan-limit",@{@"operation":@"running",@"limit":@(NAN)}],@[@"infinite-limit",@{@"operation":@"running",@"limit":@(INFINITY)}],
        @[@"decimal-nan",@{@"operation":@"running",@"limit":[NSDecimalNumber notANumber]}],
        @[@"decimal-fraction-rounds-to-one",@{@"operation":@"running",@"limit":[NSDecimalNumber decimalNumberWithString:@"1.00000000000000000001"]}],
        @[@"decimal-below-one",@{@"operation":@"running",@"limit":[NSDecimalNumber decimalNumberWithString:@"0.99999999999999999999"]}],
        @[@"decimal-fraction-rounds-to-two",@{@"operation":@"running",@"limit":[NSDecimalNumber decimalNumberWithString:@"2.00000000000000000001"]}],
        @[@"decimal-above-64",@{@"operation":@"running",@"limit":[NSDecimalNumber decimalNumberWithString:@"64.00000000000000000001"]}],
        @[@"decimal-below-64",@{@"operation":@"running",@"limit":[NSDecimalNumber decimalNumberWithString:@"63.99999999999999999999"]}],
        @[@"url-without-scheme",@{@"operation":@"urlHandler",@"url":@"not-a-uri"}],
        @[@"malformed-percent-escape",@{@"operation":@"urlHandler",@"url":@"demo:bad%xx"}],
        @[@"empty-url",@{@"operation":@"urlHandler",@"url":@""}],
        @[@"non-ascii-url",@{@"operation":@"urlHandler",@"url":@"demo:é"}],
        @[@"oversized-url",@{@"operation":@"urlHandler",@"url":[@"demo:" stringByPaddingToLength:2049 withString:@"x" startingAtIndex:0]}]]){
        Fixture f;
        const bool matched=matchesFailure(run(f,test[1]),@"app_query_invalid_request",test[0]);
        if(f.calls)fprintf(stderr,"A2a %s: invalid request invoked provider %u time(s)\n",[test[0] UTF8String],f.calls);
        if(!matched||f.calls)++failures;
    }
    for(NSArray *test in @[
        @[@"integer-min",@1,@1],@[@"binary-integer",@2.0,@2],@[@"integer-max",@64,@64],
        @[@"decimal-min",[NSDecimalNumber decimalNumberWithString:@"1.000"],@1],
        @[@"decimal-interior",[NSDecimalNumber decimalNumberWithString:@"2.000"],@2],
        @[@"decimal-max",[NSDecimalNumber decimalNumberWithString:@"64.000"],@64]]){
        size_t parsed=777;
        const size_t expected=[test[2] unsignedIntegerValue];
        const bool accepted=TLinkAppQueryLimit(test[1],parsed);
        Fixture f;NSDictionary *reply=run(f,@{@"operation":@"urlHandler",@"url":@"DEMO:private",@"limit":test[1]});
        NSDictionary *value=reply[@"query"];const size_t expectedRows=std::min(expected,size_t(2));
        if(!accepted||parsed!=expected||![reply[@"ok"] boolValue]||[value[@"items"] count]!=expectedRows||
            [value[@"truncated"] boolValue]!=(expected<2)||f.calls!=1){
            fprintf(stderr,"A2a %s: expected limit=%zu rows=%zu, parsed=%zu accepted=%d ok=%s error=%s status=%s calls=%u\n",
                [test[0] UTF8String],expected,expectedRows,parsed,int(accepted),[[reply[@"ok"] description] UTF8String]?:"<missing>",
                [[reply[@"error"] description] UTF8String]?:"<missing>",[[value[@"status"] description] UTF8String]?:"<missing>",f.calls);
            ++failures;
        }
    }
    assert(!failures);
}
static void responseLimitCases(Fixture &f,NSDictionary *inventory){
    // The old large fixture is a legitimate response just BELOW the 32 KiB
    // wire cap. Keep it as a positive boundary, then use valid quoted names
    // whose mandatory JSON escaping gets the otherwise identical rows ABOVE.
    f.mode=10;NSDictionary *below=run(f,inventory);
    NSDictionary *value=query(below,@"output-below-32k");
    assert([value[@"items"] count]==A::MaxItems);
    NSData *belowJSON=[NSJSONSerialization dataWithJSONObject:below options:0 error:nil];
    const std::string name=largeExecutable(15);
    assert(A::executable(name));
    NSString *escaped=[NSString stringWithUTF8String:name.c_str()];
    NSMutableDictionary *expanded=[below mutableCopy],*expandedValue=[value mutableCopy];
    NSMutableArray *items=[NSMutableArray array];
    for(NSDictionary *row in value[@"items"]){NSMutableDictionary *copy=[row mutableCopy];copy[@"executable"]=escaped;[items addObject:copy];}
    expandedValue[@"items"]=items;expanded[@"query"]=expandedValue;
    NSData *aboveJSON=[NSJSONSerialization dataWithJSONObject:expanded options:0 error:nil];
    printf("A2a output cap: actual successful Foundation JSON=%zu bytes; same envelope with valid escaped names=%zu bytes (limit 32768)\n",
        size_t(belowJSON.length),size_t(aboveJSON.length));fflush(stdout);
    assert(belowJSON&&belowJSON.length<=32768&&aboveJSON&&aboveJSON.length>32768&&aboveJSON.length<=65536);
    f.mode=15;failure(run(f,inventory),@"app_query_response_too_large",@"output-escaped-names-above-32k");
}
int main(){@autoreleasepool{
    Fixture f;NSDictionary *inventory=@{@"operation":@"running"};
    failure(TLinkRunAppQuery(inventory,provider(f),[]{return false;}),@"app_query_context_missing",@"no-parent-context");assert(!f.calls);
    requestCases();
    NSDictionary *value=query(run(f,inventory));assert([value[@"items"] count]==1&&[value[@"items"][0][@"state"] isEqual:@"foreground_reported"]);
    NSDictionary *lookup=@{@"operation":@"urlHandler",@"url":@"DEMO://host/path?secret=value",@"limit":@1};
    value=query(run(f,lookup));assert(f.queried=="demo"&&[value[@"items"] count]==1&&[value[@"canHandle"] boolValue]&&[value[@"truncated"] boolValue]);
    f.mode=5;value=query(run(f,inventory));assert([value[@"items"] count]==0&&[value[@"status"] isEqual:@"partial"]);
    value=query(run(f,lookup));assert(value[@"canHandle"]==NSNull.null&&[value[@"status"] isEqual:@"partial"]);
    for(unsigned mode=6;mode<=9;++mode){f.mode=mode;value=query(run(f,inventory));assert([value[@"items"] count]==0);}
    f.mode=6;value=query(run(f,lookup));assert([value[@"items"] count]==1); // Only the unrelated stable association survives.
    f.mode=11;value=query(run(f,inventory));assert([value[@"items"][0][@"state"] isEqual:@"unknown"]);
    f.mode=13;value=query(run(f,inventory));assert([value[@"status"] isEqual:@"unsupported"]&&[value[@"items"] count]==0&&[value[@"source"] isEqual:@"no_observation"]);
    f.mode=14;value=query(run(f,inventory));assert([value[@"status"] isEqual:@"unavailable"]&&[value[@"items"] count]==0);
    for(unsigned mode:{1u,2u}){f.mode=mode;failure(run(f,inventory),@"app_query_failed",mode==1?@"provider-cpp-exception":@"provider-objc-exception");}
    f.mode=3;f.cancellation=std::make_shared<TLinkNativeCancellation>();failure(run(f,inventory),@"app_query_cancelled",@"parent-cancelled-in-provider");f.cancellation.reset();
    f.mode=4;unsigned checks=0;failure(run(f,inventory,[&]{return ++checks==2;}),@"app_query_cancelled",@"provider-transient-actor-stop"); // Provider's transient stop remains latched.
    f.mode=0;const auto before=f.calls;failure(run(f,inventory,[]{return true;}),@"app_query_cancelled",@"actor-stopped-before-provider");assert(f.calls==before);
    failure(run(f,inventory,[]{throw std::runtime_error("actor detail");return false;}),@"app_query_failed",@"actor-cpp-exception");assert(f.calls==before);
    failure(run(f,inventory,[]{[NSException raise:@"fixture" format:@"actor detail"];return false;}),@"app_query_failed",@"actor-objc-exception");assert(f.calls==before);
    failure(run(f,inventory,{},65536),@"app_query_context_missing",@"missing-actor-callback");assert(f.calls==before);
    failure(run(f,inventory,[]{return false;},32),@"app_query_response_too_large",@"parent-output-cap-32");
    responseLimitCases(f,inventory);
    f.mode=12;failure(run(f,inventory),@"app_query_response_too_large",@"provider-output-budget-overflow");
    f.mode=0;
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,1,65536);TLinkNativeBudgetScope scope(parent);
        failure(TLinkRunAppQuery(inventory,provider(f),[]{return false;}),@"app_query_timeout",@"expired-parent");}
    {auto parent=std::make_shared<TLinkNativeBudget>(nullptr,TLinkNativeDeadline(5),65536);TLinkNativeBudgetScope scope(parent);
        TLinkAppQueryProvider absent;value=query(TLinkRunAppQuery(inventory,absent,[]{return false;}));assert([value[@"status"] isEqual:@"unsupported"]);
        absent.runningSupport=A::Support::Unavailable;value=query(TLinkRunAppQuery(inventory,absent,[]{return false;}));assert([value[@"status"] isEqual:@"unavailable"]);
        absent.runningSupport=A::Support::Reported;failure(TLinkRunAppQuery(inventory,absent,[]{return false;}),@"app_query_provider_invalid",@"reported-provider-missing-callback");
        A::Admission a,b;failure(TLinkRunAppQuery(inventory,provider(f),[]{return false;}),@"app_query_busy",@"provider-admission-saturated");}
    assert(!A::pending()&&!TLinkCurrentNativeBudget());
    puts("A2a Foundation boundary passed: exact native request/normalization/output, injected read-only provider, parent/TLS restoration, transient cancellation latch, output/deadline/admission/fault refusal, bounded scheme-only lookup and no private URL/path in response. Runtime backend binding and real Apple/device inventory qualification remain outstanding.");
}}
