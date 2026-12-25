#include "../shared/TLinkScreenDescribe.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <stdexcept>
#include <vector>
using namespace TLinkScreenDescribe;
static void budgets(){
    auto cancellation=std::make_shared<TLinkNativeCancellation>();
    auto parent=std::make_shared<TLinkNativeBudget>(cancellation,TLinkNativeDeadline(5),65536);
    auto observation=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},TLinkNativeDeadline(3),32768,false,parent);
    auto ocr=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},1,4096,true,observation);
    assert(ocr->reason()==TLinkNativeStop::Deadline&&!observation->stopped());
    auto ax=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},0,64,true,observation);
    assert(ax->deadline()==observation->deadline());assert(!ax->outputAllowed(65));
    assert(ax->reason()==TLinkNativeStop::OutputLimit&&!observation->stopped());
    auto child=std::make_shared<TLinkNativeBudget>(TLinkNativeBudget::IsolatedOutput{},0,128,true,observation);
    assert(child->appendCString(reinterpret_cast<const uint8_t *>("0;;bounded"))==10&&parent->response().empty());
    auto forwarded=std::make_shared<TLinkNativeBudget>(0,child);assert(forwarded->isolatedOutput());
    cancellation->cancel();assert(child->reason()==TLinkNativeStop::Cancelled&&observation->stopped());
    auto cleanup=std::make_shared<TLinkNativeBudget>(cancellation,1,64,true,true);assert(!cleanup->stopped());
    {TLinkNativeBudgetScope outer(parent);{TLinkNativeBudgetScope inner(child);assert(TLinkCurrentNativeBudget()==child);}assert(TLinkCurrentNativeBudget()==parent);}
    assert(!TLinkCurrentNativeBudget());
}
static void resources(){
    for(uint32_t n=1;n<=100000;++n){
        uint32_t released=0;{
            FrameLease lease([&](uint32_t value){assert(value==n);++released;return true;});
            {CaptureScope capture(&lease);uint32_t published=0;{AdoptPublished guard{takeCapture(),published};assert(!captureSlot());published=n;}assert(lease.value()==n);}
            assert(!captureSlot());
            if(n%2==0)lease.transfer();else{try{throw std::runtime_error("response failure");}catch(const std::runtime_error&){}}
        }assert(released==(n%2?1U:0U));
    }
    unsigned releases=0;{
        FrameLease outer([&](uint32_t){++releases;return true;}),inner([&](uint32_t){++releases;return true;});CaptureScope scope(&outer);
        try{CaptureScope nested(&inner);assert(takeCapture()==&inner);inner.set(2);throw 1;}catch(int){}
        assert(takeCapture()==&outer);outer.set(1);
        std::thread other([]{assert(!captureSlot());});other.join();
    }assert(releases==2&&!captureSlot());
    {auto image=std::make_shared<int>(23);std::weak_ptr<int> held=image;FrameLease lease([](uint32_t){return true;});
        lease.snapshot(image);lease.set(1);image.reset();assert(!held.expired());assert(lease.reset()&&held.expired());}
    unsigned attempts=0;{FrameLease retry([&](uint32_t){return ++attempts>1;});retry.set(1);assert(!retry.reset()&&retry.value()==1);assert(retry.reset()&&!retry.value());}assert(attempts==2);
    assert(pending()==0);{Admission a,b,c;assert(a&&b&&!c&&pending()==2);}assert(pending()==0);
    Work work;assert(work.admit(MaxWork)&&!work.admit(1)&&work.used()==MaxWork);
    std::atomic<unsigned> active{0},accepted{0};std::vector<std::thread> workers;
    for(unsigned i=0;i<8;++i)workers.emplace_back([&]{for(unsigned n=0;n<10000;++n){Admission ticket;
        if(ticket){assert(active.fetch_add(1)<2);++accepted;active.fetch_sub(1);}}});
    for(auto &thread:workers)thread.join();assert(!active&&!pending()&&accepted>0);
}
static void consistency(){
    Options options;assert(valid(options));options.outputBytes=SIZE_MAX;assert(!valid(options));options=Options{};options.timeoutMs=0;assert(!valid(options));
    Context a,b;a.valid=b.valid=true;a.bundle=b.bundle="testhost";a.pid=b.pid=12;a.generation=b.generation="1";
    assert(compare(a,b,true,false)==Consistency::EndpointsEqual);
    assert(compare(a,b,false,false)==Consistency::Unknown);
    b.pid=13;assert(compare(a,b,true,false)==Consistency::Changed);b=a;b.generation="2";assert(compare(a,b,true,false)==Consistency::Changed);
    b=a;b.bundle="different";assert(compare(a,b,true,false)==Consistency::Changed);
    b=a;assert(compare(a,b,true,true)==Consistency::Changed);b.valid=false;assert(compare(a,b,true,false)==Consistency::Unknown);
    // Equal bundle/PID is only equal endpoint identity; never proof of atomic UI.
    for(int i=0;i<80000;++i){b=a;assert(compare(a,b,true,false)==Consistency::EndpointsEqual);b.changed=true;assert(compare(a,b,true,false)==Consistency::Changed);}
}
int main(){budgets();resources();consistency();puts("D1 portable passed: shared parent cancellation/deadlines, isolated optional timeout/output, cleanup after stop, 100k adoption/rollback/transfer lifecycles, nested TLS restoration, admission and 80k context comparisons; no atomic UI claim.");}
