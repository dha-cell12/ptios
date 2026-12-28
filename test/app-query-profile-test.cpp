#include "../shared/TLinkAppQueriesProfile.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <vector>
using namespace TLinkAppQueryProfile;
int main(){
    assert(!active());add(Counter::RegistryCandidates,1024);{Span skipped(Stage::Registry);}assert(!active());
    Scope outer;
    add(Counter::RegistryCandidates,1024);
    {
        Span registry(Stage::Registry);
        add(Counter::RegistryAccepted,1000);
        {
            Scope child;
            add(Counter::RegistryCandidates,7);
            {Span nested(Stage::RegistryLookup);}
            const auto value=child.finish();
            assert(value.counters[static_cast<size_t>(Counter::RegistryCandidates)]==7);
            assert(value.stages[static_cast<size_t>(Stage::RegistryLookup)].calls==1);
            assert(child.finish().totalNs==value.totalNs);
        }
        {
            Scope disabled(false);assert(!active());
            add(Counter::RegistryCandidates,9000);{Span ignored(Stage::Registry);}
        }
        {Span read(Stage::RegistryLookup);read.finish();read.finish();}
    }
    add(Counter::PlistBytes,MaxExact-1);add(Counter::PlistBytes,1000);
    std::thread other([]{
        assert(!active());Scope thread;
        add(Counter::RegistryCandidates,33);
        assert(thread.finish().counters[static_cast<size_t>(Counter::RegistryCandidates)]==33&&!active());
    });other.join();
    auto value=outer.finish();assert(!active());
    assert(value.counters[static_cast<size_t>(Counter::RegistryCandidates)]==1024);
    assert(value.counters[static_cast<size_t>(Counter::RegistryAccepted)]==1000);
    assert(value.counters[static_cast<size_t>(Counter::PlistBytes)]==MaxExact);
    assert(value.stages[static_cast<size_t>(Stage::Registry)].calls==1);
    assert(value.stages[static_cast<size_t>(Stage::RegistryLookup)].calls==1);
    assert(value.stages[static_cast<size_t>(Stage::Registry)].ns<=value.totalNs);
    assert(value.stages[static_cast<size_t>(Stage::RegistryLookup)].ns<=value.totalNs);
    uint64_t bad=UINT64_MAX;accumulate(bad,1);assert(bad==MaxExact);
    LogQuota quota;std::atomic<unsigned> admitted{0};std::vector<std::thread> workers;
    for(unsigned i=0;i<8;++i)workers.emplace_back([&]{for(unsigned j=0;j<128;++j)if(quota.claim())++admitted;});
    for(auto &worker:workers)worker.join();
    assert(admitted==LogQuota::Limit&&!quota.claim());
    for(size_t i=0;i<StageCount;++i)assert(name(static_cast<Stage>(i)));
    for(size_t i=0;i<CounterCount;++i)assert(name(static_cast<Counter>(i)));
    puts("P2 bulk profiler core: inactive no-op, nested/TLS isolation, monotonic scoped counts, saturation and shared 32-log atomic quota PASS.");
}
