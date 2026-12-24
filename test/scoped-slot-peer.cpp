#include "scoped-slot-fixture.h"
ScopedSlotsSnapshot scopedSlotsFromPeer(){
    return {TLinkCurrentNativeBudget(),TLinkTemplateCurrentRequest(),TLinkModernImageSlot(),TLinkVisionSlot(),TLinkCaptureReceiverSlot()};
}
void scopedSlotsVisitPeer(const ScopedSlotsSnapshot &value,const std::function<void()> &operation){
    TLinkNativeBudgetScope native(value.native);
    TLinkTemplateRequestScope templ(value.templ);
    TLinkModernImageScope modern(value.modern);
    TLinkVisionScope vision(value.vision);
    TLinkCaptureReceiverScope capture(value.capture);
    operation();
}
