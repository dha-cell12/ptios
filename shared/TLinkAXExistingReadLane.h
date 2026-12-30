#pragma once

namespace TLinkAXExistingReadLane {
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
