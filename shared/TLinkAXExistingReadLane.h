#pragma once
#include <mutex>

namespace TLinkAXExistingReadLane {
// One process-local gate shared by the existing V1 preparation and the
// explicit V2 root qualifier. A V1 initialization attempt is irreversible
// evidence for this process, even when initialization did not complete.
enum class ReadAdmission {Ready,Busy,LegacyPrepared};
class PreparationGate {
    std::mutex mutex_;
    bool legacy_=false;
    friend class ReadLease;
public:
    std::unique_lock<std::mutex> enterLegacy(){
        std::unique_lock<std::mutex> lock(mutex_);
        legacy_=true;
        return lock;
    }
};
class ReadLease {
    PreparationGate &gate_;
    std::unique_lock<std::mutex> lock_;
public:
    explicit ReadLease(PreparationGate &gate):gate_(gate),lock_(gate.mutex_,std::try_to_lock){}
    ReadAdmission admission() const{
        if(!lock_.owns_lock())return ReadAdmission::Busy;
        return gate_.legacy_?ReadAdmission::LegacyPrepared:ReadAdmission::Ready;
    }
};
inline PreparationGate &preparationGate(){static PreparationGate gate;return gate;}

// Borrowed library handle. No library loading, activation, client override,
// application query or function invocation occurs here. The actual V1
// caller continues to own its existing preparation and lifetime.
struct Symbols {
    void *createApp = nullptr;
    void *copyAttribute = nullptr;
    void *setTimeout = nullptr;
    void *valueGet = nullptr;
    void *hitTest = nullptr;
    bool snapshotAvailable() const { return createApp && copyAttribute && valueGet; }
};
template<class Lookup>
Symbols resolve(void *alreadyLoaded, const Lookup &lookup) {
    Symbols result;
    if (!alreadyLoaded) return result;
    result.createApp = lookup(alreadyLoaded, "_AXUIElementCreateAppElementWithPid");
    result.copyAttribute = lookup(alreadyLoaded, "AXUIElementCopyAttributeValue");
    result.setTimeout = lookup(alreadyLoaded, "AXUIElementSetMessagingTimeout");
    result.valueGet = lookup(alreadyLoaded, "AXValueGetValue");
    result.hitTest = lookup(alreadyLoaded, "AXUIElementCopyElementAtPosition");
    return result;
}
}
