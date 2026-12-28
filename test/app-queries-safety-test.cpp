#include "../shared/TLinkAppQueries.h"
#include "fixtures/app-query-index-reference.h"
#include <random>
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
namespace A=TLinkAppQueries;
static A::Running app(std::string bundle="test.app",int64_t pid=12,uint64_t birth=100){
    A::Running r;r.kind=A::Kind::Application;r.before={bundle,pid,birth};r.after=r.before;r.executableName="App";
    r.registeredBefore=r.registeredAfter=r.observedBefore=r.observedAfter="/private/test.app/App";return r;
}
static A::Handler handler(std::string bundle="test.app",std::string scheme="demo"){
    A::Handler r;r.kind=A::Kind::Application;r.bundleBefore=r.bundleAfter=bundle;r.schemeBefore=r.schemeAfter=scheme;
    r.installedBefore=r.installedAfter=r.associatedBefore=r.associatedAfter=true;return r;
}
static void urls(){
    std::string out="stale";
    for(const auto &url:std::vector<std::string>{"demo:x","DEMO://host/path?q=secret#fragment","a+1.2-3:","http://host/%20"})assert(A::scheme(url,out)&&!out.empty());
    for(const auto &url:std::vector<std::string>{"","//host","1x:test",":test","x x:test","x%20:test","demo:bad%","demo:bad%xx","demo:a b",
        "demo:\n","demo:a\\b","demo:\"quoted\"","demo:{x}",std::string("demo:a\0b",8),"demo:\xc3\xa9",std::string(64,'a')+":x","demo:"+std::string(A::MaxURL,'x')}){
        out="stale";assert(!A::scheme(url,out)&&out.empty());}
    assert(A::scheme("DEMO:private?token=do-not-return",out)&&out=="demo");
    assert(A::scheme(std::string(63,'a')+":",out));
    assert(A::scheme("d:"+std::string(A::MaxURL-2,'x'),out));
}
static void identities(){
    for(unsigned fault=0;fault<15;++fault){auto r=app();
        switch(fault){case 0:r.after.pid=13;break;case 1:r.after.birth=101;break;case 2:r.after.bundleId="test.other";break;
            case 3:r.before.birth=r.after.birth=0;break;case 4:r.before.pid=r.after.pid=0;break;case 5:r.before.pid=r.after.pid=INT64_MAX;break;
            case 6:r.kind=A::Kind::Extension;break;case 7:r.kind=A::Kind::Helper;break;case 8:r.kind=A::Kind::Service;break;
            case 9:r.registeredAfter="/updated/test.app/App";break;case 10:r.observedAfter="/reused/test.app/App";break;
            case 11:r.observedBefore="/helper/test.app/App";break;case 12:r.executableName="Different";break;
            case 13:r.before.bundleId=r.after.bundleId="invalid/bundle";break;case 14:r.registeredBefore=std::string(A::MaxIdentity+1,'a');break;}
        A::RunningObservation raw;assert(raw.rows.add(r));const auto result=A::running(raw,64);assert(result.apps.empty()&&result.rejected==1);
    }
    A::RunningObservation raw;auto a=app("test.a",1),b=app("test.b",2);raw.foregroundBefore=raw.foregroundAfter=a.before;
    assert(raw.rows.add(b)&&raw.rows.add(a)&&raw.rows.add(a));auto result=A::running(raw,64);
    assert(result.apps.size()==2&&result.apps[0].bundleId=="test.a"&&result.apps[0].visibility==A::Visibility::Foreground&&result.apps[1].visibility==A::Visibility::Background);
    raw.foregroundAfter.birth++;result=A::running(raw,64);assert(!result.foregroundStable&&result.apps[0].visibility==A::Visibility::Unknown&&result.apps[1].visibility==A::Visibility::Unknown);
    raw.foregroundBefore=raw.foregroundAfter=app("test.a",3).before;result=A::running(raw,64);assert(result.apps[0].visibility==A::Visibility::Unknown);
    assert(!result.foregroundStable&&result.apps[1].visibility==A::Visibility::Unknown);
    raw.foregroundBefore=raw.foregroundAfter=app("test.other",1).before;result=A::running(raw,64);assert(!result.foregroundStable&&result.apps[0].visibility==A::Visibility::Unknown);
    raw.foregroundBefore=raw.foregroundAfter=b.before;result=A::running(raw,1);assert(result.foregroundStable&&result.apps[0].visibility==A::Visibility::Background);
    result=A::running(raw,1);assert(result.apps.size()==1&&result.truncated);
    assert(A::running(raw,0).apps.empty()&&A::running(raw,65).apps.empty());
    {A::RunningObservation conflict;assert(conflict.rows.add(a)&&conflict.rows.add(app("test.a",3)));auto value=A::running(conflict,64);assert(value.apps.empty()&&value.ambiguous==2);}
    {A::RunningObservation conflict;assert(conflict.rows.add(a)&&conflict.rows.add(app("test.b",1)));auto value=A::running(conflict,64);assert(value.apps.empty()&&value.ambiguous==2);}
    {A::RunningObservation cap;for(size_t n=0;n<A::MaxCandidates;++n)assert(cap.rows.add(a));assert(!cap.rows.add(b));auto value=A::running(cap,64);assert(value.apps.size()==1&&value.truncated);}
    {A::RunningObservation cap;a.before.bundleId=std::string(A::MaxBundle+1,'x');
        for(size_t n=0;n<A::MaxCandidates;++n)assert(cap.rows.add(a));assert(!cap.rows.add(b)&&cap.rows.values().empty()&&cap.rows.rejected()==A::MaxCandidates);}
}
struct CountingLess {
    static size_t comparisons;
    bool operator()(int a,int b)const{++comparisons;return a<b;}
};
size_t CountingLess::comparisons=0;
static void differentialRunning(){
    auto compare=[](const A::RunningObservation &raw,size_t limit){
        const auto old=A::runningReference(raw,limit),newValue=A::running(raw,limit);
        assert(old.apps.size()==newValue.apps.size()&&old.rejected==newValue.rejected&&old.ambiguous==newValue.ambiguous&&
            old.truncated==newValue.truncated&&old.foregroundStable==newValue.foregroundStable);
        for(size_t i=0;i<old.apps.size();++i){
            const auto &a=old.apps[i],&b=newValue.apps[i];
            assert(a.bundleId==b.bundleId&&a.executableName==b.executableName&&a.pid==b.pid&&a.visibility==b.visibility);
        }
    };
    std::mt19937 random(0x62a1u);
    for(unsigned seed=0;seed<900;++seed){
        A::RunningObservation raw;std::vector<A::Running> rows;
        const size_t count=seed%45==0?A::MaxCandidates+1:random()%110;
        for(size_t n=0;n<count;++n){
            auto row=app("test.app"+std::to_string(seed%3==0?n:random()%22),1+int64_t(seed%3==0?n:random()%31),1+random()%3);
            switch(random()%13){
                case 0:row.after.birth++;break;case 1:row.kind=A::Kind::Helper;break;
                case 2:row.observedAfter="/changed/App";break;case 3:row.executableName="Other";break;
                case 4:row.before.bundleId=row.after.bundleId=std::string(A::MaxBundle+1,'x');break;
                case 5:if(!rows.empty())row=rows[random()%rows.size()];break;
                default:break;
            }
            rows.push_back(std::move(row));
        }
        std::shuffle(rows.begin(),rows.end(),random);
        for(const auto &row:rows)raw.rows.add(row);
        if(!rows.empty()){
            raw.foregroundBefore=rows[random()%rows.size()].before;
            raw.foregroundAfter=seed%2?raw.foregroundBefore:rows.back().before;
        }
        if(seed%11==0)raw.support=A::Support::Unavailable;
        compare(raw,std::array<size_t,3>{{1,16,64}}[seed%3]);
    }
    A::RunningObservation large;
    for(size_t i=0;i<A::MaxCandidates;++i)assert(large.rows.add(app("test.unique"+std::to_string(i),1+int64_t(i))));
    large.foregroundBefore=large.foregroundAfter=app("test.unique999",1000).before;
    compare(large,1);compare(large,64);
    A::RunningObservation conflict;
    assert(conflict.rows.add(app("test.a",2))&&conflict.rows.add(app("test.z",1))&&conflict.rows.add(app("test.z",2)));
    compare(conflict,64);
    // Deterministic complexity bound for the actual generic index at cap,
    // independent of wall-clock speed or compiler optimization.
    A::CrossOwnerIndex<int,CountingLess> index;
    std::vector<std::string> owners;owners.reserve(A::MaxCandidates);
    CountingLess::comparisons=0;
    for(size_t i=0;i<A::MaxCandidates;++i){owners.push_back("test.owner"+std::to_string(i));index.add(int(i),owners.back());}
    for(size_t i=0;i<A::MaxCandidates;++i)assert(!index.conflict(int(i)));
    assert(CountingLess::comparisons<80*A::MaxCandidates);
}
static void handlers(){
    for(unsigned fault=0;fault<9;++fault){auto r=handler();switch(fault){case 0:r.kind=A::Kind::Extension;break;case 1:r.bundleAfter="test.other";break;
        case 2:r.installedAfter=false;break;case 3:r.associatedAfter=false;break;case 4:r.schemeAfter="other";break;
        case 5:r.schemeBefore="other";break;case 6:r.bundleBefore="bad/bundle";break;case 7:r.schemeBefore=std::string(64,'x');break;case 8:r.installedBefore=false;break;}
        A::HandlerObservation raw;assert(raw.rows.add(r));auto result=A::handlers(raw,"demo",64);assert(result.bundles.empty()&&result.rejected==1);}
    A::HandlerObservation raw;assert(raw.rows.add(handler("test.z"))&&raw.rows.add(handler("test.a"))&&raw.rows.add(handler("test.z")));
    auto result=A::handlers(raw,"demo",64);assert(result.bundles.size()==2&&result.bundles[0]=="test.a");
    raw.support=A::Support::Unavailable;assert(A::handlers(raw,"demo",64).bundles.empty());raw.support=A::Support::Reported;
    assert(A::handlers(raw,"demo",1).truncated&&A::handlers(raw,"DEMO",64).bundles.empty());
    assert(A::handlers(raw,"demo",0).bundles.empty());
    A::HandlerObservation cap;for(size_t n=0;n<A::MaxCandidates;++n)assert(cap.rows.add(handler("test.app"+std::to_string(n))));
    assert(!cap.rows.add(handler()));auto capped=A::handlers(cap,"demo",64);assert(capped.bundles.size()==64&&capped.truncated);
}
static void lifecycle(){A::Admission a,b,c;assert(a&&b&&!c&&A::pending()==2);
    A::BindingAdmission x,y,z;assert(x&&y&&!z&&A::bindingPending()==2&&A::pending()==2);}
int main(){urls();identities();differentialRunning();handlers();
    try{A::BindingAdmission admission;assert(admission);throw 1;}catch(int){}assert(!A::bindingPending());
    for(unsigned n=0;n<100000;++n){A::RunningObservation raw;auto r=app();assert(raw.rows.add(r));const auto result=A::running(raw,64);assert(result.apps.size()==1&&!result.foregroundStable);
        A::HandlerObservation hr;assert(hr.rows.add(handler()));assert(A::handlers(hr,"demo",64).bundles.size()==1);lifecycle();assert(!A::pending()&&!A::bindingPending());}
    std::vector<std::thread> workers;for(unsigned n=0;n<8;++n)workers.emplace_back([]{for(unsigned i=0;i<10000;++i){A::Admission a;A::BindingAdmission b;A::RunningObservation raw;assert(raw.rows.add(app()));assert(A::running(raw,64).apps.size()==1);}});
    for(auto &thread:workers)thread.join();assert(!A::pending()&&!A::bindingPending());
    puts("A2a core passed: 100k identity/handler/admission lifecycles, 80k concurrent queries, PID birth/reuse/update/helper/extension/source mismatch rejection, foreground uncertainty, deterministic ordering, strict bounded URI scheme and candidate/output caps. Portable test only; no device actions.");
}
