#ifndef TLINK_TEST_HOST_STATE_H
#define TLINK_TEST_HOST_STATE_H
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

// TestHost's own input ground truth. UIKit calls this on the main thread only.
// No automation/backend return value is used to manufacture these counters.
struct TLinkTestHostState {
    uint64_t generation=1,revision=1,delayToken=0;
    unsigned counter=0,scrollEvents=0,dragDrops=0,dragCancels=0;
    unsigned touchBegan=0,touchEnded=0,touchCancelled=0,peakTouches=0;
    uint32_t activeTouches=0;
    bool frameB=false,delayedVisible=false,delayPending=false;
    double scrollY=0;
    static uint64_t next(uint64_t value){return value==UINT64_MAX?value:value+1;}
    static unsigned count(unsigned value){return std::min(value,1000000U);}
    unsigned activeCount()const{
        unsigned n=0;for(uint32_t bits=activeTouches;bits;bits>>=1)n+=bits&1U;return n;
    }
    void changed(){revision=next(revision);}
    void reset(){
        generation=next(generation);delayToken=next(delayToken);
        counter=scrollEvents=dragDrops=dragCancels=0;touchBegan=touchEnded=touchCancelled=0;
        peakTouches=activeCount();scrollY=0;frameB=delayedVisible=delayPending=false;
        // A reset never claims that a finger still held on the pad was lifted.
        changed();
    }
    void increment(){counter=count(counter+1);changed();}
    void toggleFrame(){frameB=!frameB;changed();}
    uint64_t beginDelay(){if(delayToken==UINT64_MAX)return 0;delayToken=next(delayToken);delayPending=true;delayedVisible=false;changed();return delayToken;}
    void cancelDelay(){delayToken=next(delayToken);delayPending=false;delayedVisible=false;changed();}
    bool finishDelay(uint64_t token,uint64_t owner){
        if(!delayPending||token!=delayToken||owner!=generation)return false;
        delayPending=false;delayedVisible=true;changed();return true;
    }
    void scrolled(double value){
        if(!std::isfinite(value))return;
        value=std::max(0.0,std::min(100000.0,value));
        if(std::abs(scrollY-value)<0.25)return;
        scrollY=value;scrollEvents=count(scrollEvents+1);changed();
    }
    void drag(bool dropped){if(dropped)dragDrops=count(dragDrops+1);else dragCancels=count(dragCancels+1);changed();}
    bool touch(unsigned slot,unsigned phase){
        if(slot>=20||phase>3)return false;
        const uint32_t bit=1U<<slot;
        if(phase==1){
            if(activeTouches&bit)return false;
            activeTouches|=bit;touchBegan=count(touchBegan+1);peakTouches=std::max(peakTouches,activeCount());
        }else{
            if(!(activeTouches&bit))return false;
            if(phase==0){activeTouches&=~bit;touchEnded=count(touchEnded+1);}
            if(phase==3){activeTouches&=~bit;touchCancelled=count(touchCancelled+1);}
        }
        changed();return true;
    }
};
#endif
