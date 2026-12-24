// Complete five scope owners from 93adbb8f; existing TLS getters are unchanged.
namespace PriorScopedSlot {
class TLinkNativeBudgetScope {
    TLinkNativeBudgetPtr previous_;
public:
    explicit TLinkNativeBudgetScope(TLinkNativeBudgetPtr budget) : previous_(TLinkNativeBudgetSlot()) { TLinkNativeBudgetSlot() = std::move(budget); }
    ~TLinkNativeBudgetScope() { TLinkNativeBudgetSlot() = std::move(previous_); }
    TLinkNativeBudgetScope(const TLinkNativeBudgetScope &) = delete;
    TLinkNativeBudgetScope &operator=(const TLinkNativeBudgetScope &) = delete;
};
class TLinkTemplateRequestScope {
    TLinkTemplateRequestPtr previous_;
public:
    explicit TLinkTemplateRequestScope(TLinkTemplateRequestPtr value):previous_(TLinkTemplateRequestSlot()){TLinkTemplateRequestSlot()=std::move(value);}
    ~TLinkTemplateRequestScope(){TLinkTemplateRequestSlot()=std::move(previous_);}
    TLinkTemplateRequestScope(const TLinkTemplateRequestScope &)=delete;
    TLinkTemplateRequestScope &operator=(const TLinkTemplateRequestScope &)=delete;
};
class TLinkModernImageScope {
    TLinkModernImageRequestPtr previous_;
public:
    explicit TLinkModernImageScope(TLinkModernImageRequestPtr value) : previous_(TLinkModernImageSlot()) { TLinkModernImageSlot()=std::move(value); }
    ~TLinkModernImageScope() { TLinkModernImageSlot()=std::move(previous_); }
    TLinkModernImageScope(const TLinkModernImageScope &)=delete;
    TLinkModernImageScope &operator=(const TLinkModernImageScope &)=delete;
};
class TLinkVisionScope {
    TLinkVisionContextPtr previous_;
public:
    explicit TLinkVisionScope(TLinkVisionContextPtr value):previous_(TLinkVisionSlot()){TLinkVisionSlot()=std::move(value);}
    ~TLinkVisionScope(){TLinkVisionSlot()=std::move(previous_);}
    TLinkVisionScope(const TLinkVisionScope &)=delete;
    TLinkVisionScope &operator=(const TLinkVisionScope &)=delete;
};
class TLinkCaptureReceiverScope {
    TLinkCaptureReceiverLease *previous_;
public:
    explicit TLinkCaptureReceiverScope(TLinkCaptureReceiverLease *value):previous_(TLinkCaptureReceiverSlot()){TLinkCaptureReceiverSlot()=value;}
    ~TLinkCaptureReceiverScope(){TLinkCaptureReceiverSlot()=previous_;}
    TLinkCaptureReceiverScope(const TLinkCaptureReceiverScope &)=delete;TLinkCaptureReceiverScope &operator=(const TLinkCaptureReceiverScope &)=delete;
};
}
