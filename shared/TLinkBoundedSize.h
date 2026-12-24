#ifndef TLINK_BOUNDED_SIZE_H
#define TLINK_BOUNDED_SIZE_H
#include <cstddef>

// Reject before addition, including SIZE_MAX limits. A refused append leaves
// the accepted count unchanged; callers retain their own units and policy.
inline bool TLinkCheckedSizeAdd(size_t &used,size_t amount,size_t limit){
    if(used>limit||amount>limit-used)return false;
    used+=amount;return true;
}
inline bool TLinkQuotaSizeAppend(size_t &used,bool &failed,size_t amount,size_t limit){
    if(failed)return false;
    if(!TLinkCheckedSizeAdd(used,amount,limit)){failed=true;return false;}
    return true;
}
// Request plans use one sentinel beyond their cap, unlike stream quotas which
// retain the accepted prefix. The compile-time cap must leave room for it.
template<size_t Limit>
inline size_t TLinkSaturatedSizeAdd(size_t used,size_t amount){
    static_assert(Limit<size_t(-1),"bounded size needs a saturation sentinel");
    return TLinkCheckedSizeAdd(used,amount,Limit)?used:Limit+1;
}
#endif
