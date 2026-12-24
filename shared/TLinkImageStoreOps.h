#ifndef TLINK_IMAGE_STORE_OPS_H
#define TLINK_IMAGE_STORE_OPS_H
#include <cstddef>
#include <memory>
#include <vector>

// The caller owns serialization, expiry/owner policy and any timer effects.
// Keep scoped release in two phases: all matching keys must be collected before
// erasing anything, including when the predicate or key allocator throws.
template<class Store,class Match,class Allocator=std::allocator<typename Store::key_type>>
inline size_t TLinkImageStoreRelease(Store &store,const typename Store::key_type &id,bool all,bool scoped,
        Match matches,const Allocator &allocator=Allocator()){
    if(!all){
        const auto it=store.find(id);
        return it!=store.end()&&(!scoped||matches(it->second))?store.erase(id):0;
    }
    if(!scoped){const size_t removed=store.size();store.clear();return removed;}
    std::vector<typename Store::key_type,Allocator> ids(allocator);
    for(const auto &entry:store)if(matches(entry.second))ids.push_back(entry.first);
    size_t removed=0;for(const auto &key:ids)removed+=store.erase(key);
    return removed;
}
template<class Store,class Expired>
inline void TLinkImageStoreEraseIf(Store &store,Expired expired){
    for(auto it=store.begin();it!=store.end();){
        if(expired(it->second))it=store.erase(it);
        else ++it;
    }
}
// Comparison order and ties stay with the caller; use iterator erase only after
// the complete scan, so a throwing comparison cannot retire a partial choice.
template<class Store,class Older>
inline bool TLinkImageStoreEvictOldest(Store &store,Older older){
    if(store.empty())return false;
    auto oldest=store.begin();
    for(auto it=store.begin();it!=store.end();++it)if(older(*it,*oldest))oldest=it;
    store.erase(oldest);return true;
}
#endif
