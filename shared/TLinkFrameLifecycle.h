#ifndef TLINK_FRAME_LIFECYCLE_H
#define TLINK_FRAME_LIFECYCLE_H
#include "TLinkImageStorage.h"
#include "TLinkBoundedSize.h"
#include "TLinkNativeBudget.h"
#include <map>
#include <array>
#include <string>
#include <vector>

namespace TLinkFrameLifecycle {
// A request retains its caller's budget without replacing its TLS slot/sink.
// The adapter polls its exact session/run generation at cooperative boundaries.
class RequestStop {
    TLinkNativeBudgetPtr parent_;
    TLinkNativeCancellation cancellation_;
public:
    explicit RequestStop(TLinkNativeBudgetPtr parent):parent_(std::move(parent)){}
    template<class Predicate>bool stopped(Predicate invalid){
        if(invalid())cancellation_.cancel();
        return cancellation_.cancelled()||(parent_&&parent_->stopped());
    }
};
struct Owner {
    std::string session,run,runtime;
    bool valid()const{return !session.empty()&&!run.empty()&&!runtime.empty();}
    bool matches(const Owner &other,bool allRuns=false)const{
        return valid()&&other.valid()&&session==other.session&&runtime==other.runtime&&(allRuns||run==other.run);
    }
};
inline bool expired(uint64_t created,uint64_t expires,uint64_t now){
    return expires&&(now==UINT64_MAX||now<created||now>=expires);
}
inline bool fresh(uint64_t created,uint64_t expires,uint64_t now,uint64_t maxAge){
    return !expired(created,expires,now)&&now!=UINT64_MAX&&now>=created&&(!maxAge||now-created<=maxAge);
}
// Reserve both retained source storage and the actual/planned packed RGBA
// representation. Aliasing between UIImage and NSData is charged conservatively.
inline bool payloadBytes(size_t width,size_t height,size_t sourceRow,size_t rgbaBytes,size_t &bytes){
    size_t pixels=0;
    if(!TLinkImagePixels(width,height,16*1024*1024,&pixels)||!sourceRow||sourceRow>SIZE_MAX/height)return false;
    bytes=sourceRow*height;
    return TLinkCheckedSizeAdd(bytes,std::max(rgbaBytes,pixels*4),SIZE_MAX);
}
// Values are owning snapshots; guarded materialization belongs to their adapter.
// Metadata mutation is serialized here;
// retired values are destroyed after unlocking, including custom-deleter reentry.
template<class Value>class Store {
    struct Entry {
        Value value;Owner owner;uint64_t created,expires;
        Entry(Value v,const Owner &o,uint64_t c,uint64_t e):value(std::move(v)),owner(o),created(c),expires(e){}
    };
    using EntryPtr=std::shared_ptr<Entry>;
    mutable std::mutex mutex_;
    std::map<uint32_t,EntryPtr> entries_;
    size_t limit_;uint32_t next_=1;
    typename std::map<uint32_t,EntryPtr>::iterator oldestLocked(){
        auto oldest=entries_.end();
        for(auto it=entries_.begin();it!=entries_.end();++it){
            if(oldest==entries_.end()||it->second->created<oldest->second->created||
               (it->second->created==oldest->second->created&&it->first<oldest->first))oldest=it;
        }
        return oldest;
    }
public:
    explicit Store(size_t limit):limit_(std::min(size_t(64),limit)){}
    Store(const Store &)=delete;Store &operator=(const Store &)=delete;
    template<class Commit>uint32_t publishIf(Value value,const Owner &owner,uint64_t created,uint64_t expires,uint64_t now,Commit commit){
        if(!value||!limit_||created==UINT64_MAX||now==UINT64_MAX||now<created||expired(created,expires,now))return 0;
        auto pending=std::make_shared<Entry>(std::move(value),owner,created,expires);
        EntryPtr retired;uint32_t id=0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            id=TLinkImageNextId(next_);if(!id)return 0;
            const auto oldest=entries_.size()>=limit_?oldestLocked():entries_.end();
            // Retain pending outside the lock: rejected payload destructors may
            // reenter the store. The old entry is untouched until commit accepts.
            entries_.emplace(id,pending);
            try{if(!commit(id)){entries_.erase(id);return 0;}}
            catch(...){entries_.erase(id);throw;}
            if(oldest!=entries_.end()){retired=std::move(oldest->second);entries_.erase(oldest);}
        }
        return id;
    }
    uint32_t publish(Value value,const Owner &owner,uint64_t created,uint64_t expires,uint64_t now){
        return publishIf(std::move(value),owner,created,expires,now,[](uint32_t){return true;});
    }
    Value snapshot(uint32_t id,uint64_t now){
        EntryPtr retired;Value value;
        {
            std::lock_guard<std::mutex> lock(mutex_);const auto it=entries_.find(id);
            if(it!=entries_.end()){
                if(expired(it->second->created,it->second->expires,now)){retired=std::move(it->second);entries_.erase(it);}
                else value=it->second->value;
            }
        }
        return value;
    }
    size_t expire(uint64_t now){
        std::array<EntryPtr,64> retired;size_t removed=0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for(auto it=entries_.begin();it!=entries_.end();){
                if(expired(it->second->created,it->second->expires,now)){retired[removed++]=std::move(it->second);it=entries_.erase(it);}
                else ++it;
            }
        }
        return removed;
    }
    size_t release(uint32_t id,bool all,const Owner *owner=nullptr,bool allRuns=false){
        std::array<EntryPtr,64> retired;size_t removed=0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for(auto it=entries_.begin();it!=entries_.end();){
                if((all||it->first==id)&&(!owner||it->second->owner.matches(*owner,allRuns))){
                    retired[removed++]=std::move(it->second);it=entries_.erase(it);
                }else ++it;
            }
        }
        return removed;
    }
    size_t count()const{std::lock_guard<std::mutex> lock(mutex_);return entries_.size();}
    uint64_t nextExpiry()const{
        std::lock_guard<std::mutex> lock(mutex_);uint64_t next=UINT64_MAX;
        for(const auto &entry:entries_)if(entry.second->expires)next=std::min(next,entry.second->expires);
        return next;
    }
};
}
#endif
