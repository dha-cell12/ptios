#pragma once
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace TLinkAppQueryProfile {
// Diagnostic only: these types cannot hold bundle IDs, PIDs, paths or plist
// values. Spans are inclusive and can nest; their times must not be summed.
enum class Stage : size_t {Control,Availability,Registry,RegistryLookup,RegistrationRead,PlistIO,PlistParse,Index,
    PIDEnumeration,ProcessBefore,PathJoin,RegistrationRecheck,ProcessAfter,Normalize,Serialize,
    SupportDiscovery,FullAuthority,CachedAuthority,LiveAuthority,Count};
enum class Counter : size_t {RegistryCandidates,RegistryAccepted,RegistryRows,CatalogRows,PlistBytes,PIDRows,PIDUnique,
    PathMatches,RegistrationRechecks,ProcessBefore,ProcessAfter,AcceptedRows,RejectedRows,Count};
constexpr size_t StageCount=static_cast<size_t>(Stage::Count),CounterCount=static_cast<size_t>(Counter::Count);
inline const char *name(Stage value){
    constexpr const char *names[]={"control","availability","registry","registry_lookup","registration_read","plist_io","plist_parse","index",
        "pid_enumeration","process_before","path_join","registration_recheck","process_after","normalize","serialize",
        "support_discovery","full_authority","cached_authority","live_authority"};
    static_assert(sizeof(names)/sizeof(names[0])==StageCount,"profile stage count");
    const size_t i=static_cast<size_t>(value);return i<StageCount?names[i]:"unknown";
}
inline const char *name(Counter value){
    constexpr const char *names[]={"registry_candidates","registry_accepted","registry_rows","catalog_rows","plist_bytes","pid_rows","pid_unique",
        "path_matches","registration_rechecks","process_before","process_after","accepted_rows","rejected_rows"};
    static_assert(sizeof(names)/sizeof(names[0])==CounterCount,"profile counter count");
    const size_t i=static_cast<size_t>(value);return i<CounterCount?names[i]:"unknown";
}
constexpr uint64_t MaxExact=9007199254740991ULL;
inline void accumulate(uint64_t &value,uint64_t amount)noexcept{
    if(value>=MaxExact||amount>MaxExact-value)value=MaxExact;else value+=amount;
}
struct Timing {uint64_t ns=0,calls=0;};
struct Snapshot {
    uint64_t totalNs=0;
    std::array<Timing,StageCount> stages{};
    std::array<uint64_t,CounterCount> counters{};
};
using Clock=std::chrono::steady_clock;
inline uint64_t elapsedNs(Clock::time_point from,Clock::time_point to)noexcept{
    if(to<from)return 0;
    const auto n=std::chrono::duration_cast<std::chrono::nanoseconds>(to-from).count();
    return static_cast<uint64_t>(n)>MaxExact?MaxExact:static_cast<uint64_t>(n);
}
// Only an explicitly scoped bulk SDK operation gets instrumentation. Native
// legacy and targeted calls have no profile scope. Concurrent queries do not
// share counters. No static last-result cache or exported diagnostic endpoint.
inline Snapshot *&active()noexcept{static thread_local Snapshot *value=nullptr;return value;}
class Scope {
    Snapshot value_{};
    Snapshot *previous_=nullptr;
    Clock::time_point began_{};
    bool enabled_=false,finished_=false;
public:
    explicit Scope(bool enabled=true)noexcept:previous_(active()),enabled_(enabled){
        if(enabled_)began_=Clock::now();
        active()=enabled_?&value_:nullptr;
    }
    Scope(const Scope &)=delete;Scope &operator=(const Scope &)=delete;
    ~Scope(){finish();}
    Snapshot finish()noexcept{
        if(!finished_){
            if(enabled_)value_.totalNs=elapsedNs(began_,Clock::now());
            active()=previous_;finished_=true;
        }
        return value_;
    }
};
class Span {
    Snapshot *value_=nullptr;
    size_t stage_=0;
    Clock::time_point began_{};
public:
    explicit Span(Stage stage)noexcept:value_(active()),stage_(static_cast<size_t>(stage)){
        if(value_&&stage_<StageCount)began_=Clock::now();else value_=nullptr;
    }
    Span(const Span &)=delete;Span &operator=(const Span &)=delete;
    ~Span(){finish();}
    void finish()noexcept{if(value_){auto &entry=value_->stages[stage_];accumulate(entry.calls,1);accumulate(entry.ns,elapsedNs(began_,Clock::now()));value_=nullptr;}}
};
inline void add(Counter counter,uint64_t amount=1)noexcept{
    const size_t i=static_cast<size_t>(counter);
    if(auto *value=active()){if(i<CounterCount)accumulate(value->counters[i],amount);}
}
class LogQuota {
    std::atomic<unsigned> remaining_{32};
public:
    static constexpr unsigned Limit=32;
    bool claim()noexcept{
        unsigned n=remaining_.load(std::memory_order_relaxed);
        while(n&&!remaining_.compare_exchange_weak(n,n-1,std::memory_order_relaxed)){}
        return n!=0;
    }
};
}
