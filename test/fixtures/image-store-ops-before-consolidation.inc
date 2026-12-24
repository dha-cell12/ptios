// Complete store adapters and LRU from f11bf90a; dispatch alone is made synchronous by the host.
namespace PriorStoreOps {
size_t releaseStoredFrames(const TLinkNativeFrameReleaseRequest &request){
    __block size_t removed=0;
    TLinkNativeDispatchSync(zx_imageQueue(), ^{
        if(request.all){
            if(request.scoped){
                std::vector<uint32_t> ids;
                for(auto const &kv:gFrameStore)if(zx_ownerMatchesFrame(*kv.second,request.sessionId,request.runId,request.runtime))ids.push_back(kv.first);
                for(uint32_t id:ids)removed+=gFrameStore.erase(id);
            }else{removed=gFrameStore.size();gFrameStore.clear();}
        }else{
            auto it=gFrameStore.find(request.frameId);
            if(it!=gFrameStore.end()&&(!request.scoped||zx_ownerMatchesFrame(*it->second,request.sessionId,request.runId,request.runtime)))removed=gFrameStore.erase(request.frameId);
        }
        zx_rearmFrameExpiryLocked();
    });
    return removed;
}
size_t releaseStoredImages(const TLinkNativeImageReleaseRequest &request){
    __block size_t removed=0;
    TLinkNativeDispatchSync(zx_imageQueue(), ^{
        if(request.all){
            if(request.scoped){
                std::vector<uint32_t> ids;
                for(auto const &kv:gImageStore)if(zx_ownerMatchesImage(*kv.second,request.sessionId,request.runId,request.runtime))ids.push_back(kv.first);
                for(uint32_t id:ids)removed+=gImageStore.erase(id);
            }else{removed=gImageStore.size();gImageStore.clear();}
        }else{
            auto it=gImageStore.find(request.imageId);
            if(it!=gImageStore.end()&&(!request.scoped||zx_ownerMatchesImage(*it->second,request.sessionId,request.runId,request.runtime)))removed=gImageStore.erase(request.imageId);
        }
    });
    return removed;
}
static void zx_cleanupFramesLocked(uint64_t nowMs)
{
    for (auto it = gFrameStore.begin(); it != gFrameStore.end();) {
        if (nowMs >= it->second->expiresAtMs) it = gFrameStore.erase(it);
        else ++it;
    }
}
static void zx_trimFramesLocked(void)
{
    while (gFrameStore.size() >= kMaxFrameObjects) {
        auto oldest = gFrameStore.begin();
        for (auto it = gFrameStore.begin(); it != gFrameStore.end(); ++it) {
            if (it->second->createdAtMs < oldest->second->createdAtMs ||
                (it->second->createdAtMs == oldest->second->createdAtMs && it->first < oldest->first)) oldest = it;
        }
        gFrameStore.erase(oldest);
    }
}
template<class Value> class TLinkTemplateLRU {
    struct Entry { Value value; uint64_t age; };
    std::map<std::string,Entry> entries_;
    uint64_t age_=0;
public:
    Value get(const std::string &key){auto it=entries_.find(key);if(it==entries_.end())return Value();it->second.age=++age_;return it->second.value;}
    bool evict(){if(entries_.empty())return false;auto oldest=entries_.begin();for(auto it=entries_.begin();it!=entries_.end();++it)if(it->second.age<oldest->second.age)oldest=it;entries_.erase(oldest);return true;}
    void put(const std::string &key,Value value,size_t limit){entries_.erase(key);while(entries_.size()>=limit)evict();entries_.emplace(key,Entry{std::move(value),++age_});}
    void clear(){entries_.clear();} size_t size()const{return entries_.size();}
};
}
