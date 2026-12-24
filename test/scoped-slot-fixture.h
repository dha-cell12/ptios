#ifndef TLINK_SCOPED_SLOT_FIXTURE_H
#define TLINK_SCOPED_SLOT_FIXTURE_H
#include "../shared/TLinkNativeBudget.h"
#include "../shared/TLinkTemplatePolicy.h"
#include "../shared/TLinkModernImagePolicy.h"
#include "../shared/TLinkVisionPolicy.h"
#include <functional>

// The portable target tests borrowed-pointer TLS only. The existing macOS
// owned-capture target still compiles the complete POSIX lease and real scope.
struct TLinkCaptureReceiverLease {unsigned id;};
#include "CaptureScopeUnderTest.inc"
struct ScopedSlotsSnapshot {
    TLinkNativeBudgetPtr native;
    TLinkTemplateRequestPtr templ;
    TLinkModernImageRequestPtr modern;
    TLinkVisionContextPtr vision;
    TLinkCaptureReceiverLease *capture;
};
ScopedSlotsSnapshot scopedSlotsFromPeer();
void scopedSlotsVisitPeer(const ScopedSlotsSnapshot &,const std::function<void()> &);
#endif
