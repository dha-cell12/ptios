#pragma once
#include <mutex>
#include <string>
#include <cstddef>

namespace TLinkAXExistingReadLane {
// One process-local gate shared by the existing V1 preparation and the
// explicit V2 root qualifier. A V1 initialization attempt is irreversible
// evidence for this process, even when initialization did not complete.
enum class ReadAdmission {Ready,Busy,LegacyPrepared};
// The compatibility slice only admits a fixed stock foreground app and an
// ASCII digit. It does not grant arbitrary selectors or return UI metadata.
enum class PreparedButtonResult : int {NotAttempted=0,NotPrepared,Busy,Failed,ContextChanged,
    Incomplete,Absent,Found,Ambiguous,OutputLimit};
inline bool calculatorDigit(const std::string &label){
    return label.size()==1&&label[0]>='0'&&label[0]<='9';
}
inline bool calculatorTarget(const std::string &bundle){
    return bundle=="com.apple.calculator";
}
inline PreparedButtonResult preparedButtonResult(int value){
    switch(value){
        case 1:return PreparedButtonResult::NotPrepared;case 2:return PreparedButtonResult::Busy;
        case 3:return PreparedButtonResult::Failed;case 4:return PreparedButtonResult::ContextChanged;
        case 5:return PreparedButtonResult::Incomplete;case 6:return PreparedButtonResult::Absent;
        case 7:return PreparedButtonResult::Found;case 8:return PreparedButtonResult::Ambiguous;
        case 9:return PreparedButtonResult::OutputLimit;
        default:return PreparedButtonResult::Failed;
    }
}
inline PreparedButtonResult buttonDecision(bool complete,bool found,std::size_t matches,bool exact){
    if(!complete)return PreparedButtonResult::Incomplete;
    if(matches>1)return PreparedButtonResult::Ambiguous;
    if(matches==0&&!found)return PreparedButtonResult::Absent;
    if(matches==1&&found&&exact)return PreparedButtonResult::Found;
    return PreparedButtonResult::Failed;
}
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
