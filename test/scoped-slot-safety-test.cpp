#include "scoped-slot-fixture.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <thread>
#include "fixtures/scoped-slot-before-consolidation.inc"

struct NativeSlotDomain {
    using Ptr=TLinkNativeBudgetPtr;using Raw=TLinkNativeBudget;using Old=PriorScopedSlot::TLinkNativeBudgetScope;using Scope=TLinkNativeBudgetScope;
    static Ptr &slot(){return TLinkNativeBudgetSlot();}
    static Raw *allocate(){return new Raw(uint64_t(0),Ptr{});}
};
struct TemplateSlotDomain {
    using Ptr=TLinkTemplateRequestPtr;using Raw=TLinkTemplateRequest;using Old=PriorScopedSlot::TLinkTemplateRequestScope;using Scope=TLinkTemplateRequestScope;
    static Ptr &slot(){return TLinkTemplateRequestSlot();}
    static Raw *allocate(){return new Raw(TLinkNativeBudgetPtr{});}
};
struct ModernSlotDomain {
    using Ptr=TLinkModernImageRequestPtr;using Raw=TLinkModernImageRequest;using Old=PriorScopedSlot::TLinkModernImageScope;using Scope=TLinkModernImageScope;
    static Ptr &slot(){return TLinkModernImageSlot();}
    static Raw *allocate(){auto value=new Raw(TLinkNativeBudgetPtr{});assert(value->reserve(128));return value;}
};
struct VisionSlotDomain {
    using Ptr=TLinkVisionContextPtr;using Raw=TLinkVisionContext;using Old=PriorScopedSlot::TLinkVisionScope;using Scope=TLinkVisionScope;
    static Ptr &slot(){return TLinkVisionSlot();}
    static Raw *allocate(){return new Raw(TLinkNativeBudgetPtr{});}
};
struct SlotAudit {
    struct Drop {unsigned id,visible;long count;bool operator==(const Drop &other)const{return id==other.id&&visible==other.visible&&count==other.count;}};
    std::map<const void *,unsigned> ids;std::vector<Drop> drops;
    unsigned reentry=0;
    unsigned identity(const void *p)const{if(!p)return 0;const auto it=ids.find(p);assert(it!=ids.end());return it->second;}
};
template<class Domain,class Scope>static typename Domain::Ptr tagged(SlotAudit &audit,unsigned id){
    auto raw=Domain::allocate();audit.ids[raw]=id;
    return typename Domain::Ptr(raw,[&audit,id](typename Domain::Raw *value){
        {
            auto visible=Domain::slot();audit.drops.push_back(SlotAudit::Drop{id,audit.identity(visible.get()),visible.use_count()});
        }
        if(id==2&&audit.reentry){
            auto nested=tagged<Domain,Scope>(audit,3);
            if(audit.reentry==1){
                {Scope scope(std::move(nested));assert(audit.identity(Domain::slot().get())==3);}
                assert(audit.identity(Domain::slot().get())==1);
            }else Domain::slot()=std::move(nested);
        }
        delete value;
    });
}
template<class Domain,class Scope>static std::vector<SlotAudit::Drop> runSlot(unsigned mode){
    using Ptr=typename Domain::Ptr;assert(!Domain::slot());
    SlotAudit audit;audit.reentry=mode>=2?mode-1:0;
    auto parent=tagged<Domain,Scope>(audit,1),child=tagged<Domain,Scope>(audit,2);
    std::weak_ptr<typename Domain::Raw> childWeak=child;Domain::slot()=parent;
    try{
        Scope outer(std::move(child));assert(!child&&audit.identity(Domain::slot().get())==2&&parent.use_count()==2);
        {Scope same(Domain::slot());assert(childWeak.use_count()==2);}
        assert(childWeak.use_count()==1);
        {
            Scope cleared(Ptr{});assert(!Domain::slot()&&childWeak.use_count()==1);
            {Scope restored(parent);assert(Domain::slot()==parent&&parent.use_count()==3);}
            assert(!Domain::slot());
            if(mode==1)throw std::runtime_error("scope unwind");
        }
        assert(audit.identity(Domain::slot().get())==2);
    }catch(const std::runtime_error &){}
    assert(childWeak.expired());
    assert(audit.identity(Domain::slot().get())==(mode==3?3U:1U));
    Domain::slot().reset();parent.reset();assert(!Domain::slot());
    return audit.drops;
}
template<class Domain>static void domainCases(){
    static_assert(sizeof(typename Domain::Old)==sizeof(typename Domain::Scope),"scope state size");
    static_assert(alignof(typename Domain::Old)==alignof(typename Domain::Scope),"scope alignment");
    static_assert(!std::is_copy_constructible<typename Domain::Scope>::value&&!std::is_move_constructible<typename Domain::Scope>::value,"scope is not transferable");
    for(unsigned n=0;n<1000;++n){
        const auto old=runSlot<Domain,typename Domain::Old>(n%4),now=runSlot<Domain,typename Domain::Scope>(n%4);
        assert(old==now);
        // Parent is published before the replaced child's deleter reenters.
        assert(!now.empty()&&now.front().id==2&&now.front().visible==1);
    }
}
template<class Scope>static void rawSlotCase(){
    TLinkCaptureReceiverLease parent{1},child{2};assert(!TLinkCaptureReceiverSlot());TLinkCaptureReceiverSlot()=&parent;
    try{
        Scope outer(&child);assert(TLinkCaptureReceiverSlot()==&child&&scopedSlotsFromPeer().capture==&child);
        {Scope empty(nullptr);assert(!TLinkCaptureReceiverSlot());}
        throw std::runtime_error("borrowed scope unwind");
    }catch(const std::runtime_error &){}
    assert(TLinkCaptureReceiverSlot()==&parent&&parent.id==1&&child.id==2);TLinkCaptureReceiverSlot()=nullptr;
}
static void sameSnapshot(const ScopedSlotsSnapshot &a,const ScopedSlotsSnapshot &b){
    assert(a.native==b.native&&a.templ==b.templ&&a.modern==b.modern&&a.vision==b.vision&&a.capture==b.capture);
}
static ScopedSlotsSnapshot values(TLinkCaptureReceiverLease *capture){
    return {TLinkNativeBudgetPtr(NativeSlotDomain::allocate()),TLinkTemplateRequestPtr(TemplateSlotDomain::allocate()),
        TLinkModernImageRequestPtr(ModernSlotDomain::allocate()),TLinkVisionContextPtr(VisionSlotDomain::allocate()),capture};
}
static void peerCases(){
    const ScopedSlotsSnapshot empty={};sameSnapshot(scopedSlotsFromPeer(),empty);
    TLinkCaptureReceiverLease parentRaw{1},childRaw{2};
    const auto parent=values(&parentRaw),child=values(&childRaw);
    scopedSlotsVisitPeer(parent,[&]{
        sameSnapshot(scopedSlotsFromPeer(),parent);
        // Clearing one domain never borrows the other domains' TLS storage.
        {TLinkNativeBudgetScope cleared(TLinkNativeBudgetPtr{});auto expected=parent;expected.native.reset();sameSnapshot(scopedSlotsFromPeer(),expected);}
        sameSnapshot(scopedSlotsFromPeer(),parent);
        try{scopedSlotsVisitPeer(child,[&]{sameSnapshot(scopedSlotsFromPeer(),child);throw std::runtime_error("peer unwind");});}catch(const std::runtime_error &){}
        sameSnapshot(scopedSlotsFromPeer(),parent);
        std::thread worker([&]{sameSnapshot(scopedSlotsFromPeer(),empty);scopedSlotsVisitPeer(child,[&]{sameSnapshot(scopedSlotsFromPeer(),child);});sameSnapshot(scopedSlotsFromPeer(),empty);});
        worker.join();sameSnapshot(scopedSlotsFromPeer(),parent);
    });
    sameSnapshot(scopedSlotsFromPeer(),empty);
}
void testScopedSlots(){
    const auto bytes=TLinkModernImageMemory().stats().total;
    domainCases<NativeSlotDomain>();domainCases<TemplateSlotDomain>();domainCases<ModernSlotDomain>();domainCases<VisionSlotDomain>();
    static_assert(sizeof(TLinkCaptureReceiverScope)==sizeof(PriorScopedSlot::TLinkCaptureReceiverScope),"borrowed scope size");
    for(unsigned n=0;n<1000;++n){rawSlotCase<PriorScopedSlot::TLinkCaptureReceiverScope>();rawSlotCase<TLinkCaptureReceiverScope>();}
    peerCases();assert(TLinkModernImageMemory().stats().total==bytes);
    assert(TLinkVisionGate().enter()&&TLinkVisionGate().enter()&&!TLinkVisionGate().enter());TLinkVisionGate().leave();TLinkVisionGate().leave();
    puts("Scoped slots passed: 4k frozen shared-owner traces, null/same/nested/unwind, use counts, restored-parent deleter reentry/direct replacement, 1k borrowed-pointer pairs, five cross-TU domains and thread isolation with balanced scratch/admission.");
}
