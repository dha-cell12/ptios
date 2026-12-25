#include "../test-host/TLinkTestHostState.h"
#include <cassert>
#include <cstdio>
#include <random>
int main(){
    TLinkTestHostState state;
    state.increment();assert(state.counter==1);
    const auto old=state.beginDelay(),generation=state.generation;
    state.reset();const auto revision=state.revision;
    assert(!state.finishDelay(old,generation)&&state.revision==revision&&!state.delayedVisible);
    const auto live=state.beginDelay();assert(state.finishDelay(live,state.generation)&&state.delayedVisible);
    state.cancelDelay();assert(!state.delayedVisible&&!state.finishDelay(live,state.generation));
    assert(state.touch(0,1)&&state.touch(19,1)&&state.activeCount()==2&&state.peakTouches==2);
    assert(!state.touch(20,1)&&!state.touch(19,1)&&!state.touch(1,0));
    state.reset();assert(state.activeCount()==2&&state.peakTouches==2);
    assert(state.touch(0,0)&&state.touch(19,3)&&!state.activeCount()&&state.touchEnded==1&&state.touchCancelled==1);
    state.scrolled(40);state.scrolled(INFINITY);assert(state.scrollY==40&&state.scrollEvents==1);
    state.drag(true);state.drag(false);assert(state.dragDrops==1&&state.dragCancels==1);
    std::mt19937 random(0x5151);uint32_t oracle=0;
    for(unsigned i=0;i<100000;++i){
        const unsigned slot=random()%23,phase=random()%4;
        const bool valid=slot<20&&(phase==1?!(oracle&(1U<<slot)):bool(oracle&(1U<<slot)));
        assert(state.touch(slot,phase)==valid);
        if(valid&&phase==1)oracle|=1U<<slot;
        if(valid&&(phase==0||phase==3))oracle&=~(1U<<slot);
        assert(state.activeTouches==oracle);
        if(i%97==0){const auto token=state.beginDelay(),owner=state.generation;state.reset();assert(!state.finishDelay(token,owner)&&state.activeTouches==oracle);}
    }
    state.delayToken=UINT64_MAX;state.delayPending=false;
    assert(state.beginDelay()==0&&!state.delayPending);
    puts("TestHost state passed: 100k input transitions, exact counter/drop/cancel truth, held-touch reset and generation-fenced delayed callbacks.");
}
