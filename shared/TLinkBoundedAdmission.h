#ifndef TLINK_BOUNDED_ADMISSION_H
#define TLINK_BOUNDED_ADMISSION_H
#include <atomic>
#include <type_traits>

// Keep each caller's load/CAS ordering and counter type. A failed weak CAS
// updates count for the next comparison; do not reload or reserve on refusal.
// Ownership and release/cancellation policy remain in the caller's lease.
template<std::memory_order LoadOrder=std::memory_order_seq_cst,
         std::memory_order ExchangeOrder=std::memory_order_seq_cst,class Atomic,class Count>
inline bool TLinkTryBoundedAdmission(Atomic &active,Count limit){
    auto count=active.load(LoadOrder);
    static_assert(std::is_same<decltype(count),Count>::value,"admission counter and limit types must match");
    static_assert(std::is_integral<Count>::value&&!std::is_same<Count,bool>::value,"admission needs an integer counter");
    while(count<limit)if(active.compare_exchange_weak(count,count+1,ExchangeOrder))return true;
    return false;
}
#endif
