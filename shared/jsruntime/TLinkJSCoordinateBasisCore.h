#pragma once
#include "TLinkJSCoordinate.h"
#include <array>
#include <atomic>
#include <mutex>

namespace TLinkJSSDK { namespace CoordinateBasis {
using Coordinate::Extent;
struct Edge {double x=0,y=0;};
enum class QuarterTurn : uint8_t {Identity=0,Clockwise90=1,Half=2,Clockwise270=3};
// Numeric UIKit observations only. These are continuous UI/fixed point edges,
// never capture pixels nor a proof about physical input.
struct Sample {
    Extent ui,fixed;
    std::array<Edge,5> forward{},reverse{};
};
struct Basis {
    Extent ui,fixed;
    QuarterTurn turn=QuarterTurn::Identity;
    uint64_t generation=0;
};
inline bool equal(const Basis &a,const Basis &b){
    return Coordinate::same(a.ui,b.ui)&&Coordinate::same(a.fixed,b.fixed)&&a.turn==b.turn;
}
inline bool validTurn(QuarterTurn turn){return static_cast<unsigned>(turn)<=3;}
inline bool valid(const Basis &basis){
    if(!Coordinate::valid(basis.ui)||!Coordinate::valid(basis.fixed)||!validTurn(basis.turn))return false;
    const bool swapped=basis.turn==QuarterTurn::Clockwise90||basis.turn==QuarterTurn::Clockwise270;
    return swapped?basis.ui.width==basis.fixed.height&&basis.ui.height==basis.fixed.width:
        Coordinate::same(basis.ui,basis.fixed);
}
inline Edge transform(Edge p,Extent source,QuarterTurn turn){
    switch(turn){
        case QuarterTurn::Identity:return p;
        case QuarterTurn::Clockwise90:return {source.height-p.y,p.x};
        case QuarterTurn::Half:return {source.width-p.x,source.height-p.y};
        case QuarterTurn::Clockwise270:return {p.y,source.width-p.x};
    }return {};
}
inline QuarterTurn inverse(QuarterTurn turn){
    return static_cast<QuarterTurn>((4u-static_cast<unsigned>(turn))%4u);
}
inline std::array<Edge,5> probes(Extent e){
    return {{{0,0},{e.width,0},{0,e.height},{e.width,e.height},{e.width/3,e.height/5}}};
}
inline bool near(Edge actual,Edge want){
    // Tiny absolute allowance for CGFloat roundoff, not a fitting tolerance.
    constexpr double epsilon=0.0001;
    return std::isfinite(actual.x)&&std::isfinite(actual.y)&&
        std::fabs(actual.x-want.x)<=epsilon&&std::fabs(actual.y-want.y)<=epsilon;
}
inline bool classify(const Sample &sample,Basis &out){
    if(!Coordinate::valid(sample.ui)||!Coordinate::valid(sample.fixed))return false;
    const auto ui=probes(sample.ui),fixed=probes(sample.fixed);
    bool found=false;Basis accepted;
    for(unsigned i=0;i<4;++i){
        Basis candidate;candidate.ui=sample.ui;candidate.fixed=sample.fixed;candidate.turn=static_cast<QuarterTurn>(i);
        if(!valid(candidate))continue;
        bool matches=true;
        for(size_t j=0;j<ui.size();++j){
            if(!near(sample.forward[j],transform(ui[j],sample.ui,candidate.turn))||
                !near(sample.reverse[j],transform(fixed[j],sample.fixed,inverse(candidate.turn)))){
                matches=false;break;
            }
        }
        if(matches){if(found)return false;found=true;accepted=candidate;}
    }
    if(found)out=accepted;
    return found;
}
inline bool coherent(const Sample &before,const Sample &after,Basis &out){
    Basis a,b;if(!classify(before,a)||!classify(after,b)||!equal(a,b))return false;
    for(size_t i=0;i<before.forward.size();++i)
        if(!near(before.forward[i],after.forward[i])||!near(before.reverse[i],after.reverse[i]))return false;
    out=a;return true;
}
// Observation revision only: unobserved rotations/ABA are not tracked.
class Tracker {
    std::mutex mutex_;
    Basis last_;
    bool known_=false;
    uint64_t generation_=0;
    static constexpr uint64_t MaxGeneration=9007199254740991ULL;
    bool advance(){
        if(generation_>=MaxGeneration){known_=false;return false;}
        ++generation_;return true;
    }
public:
    bool publish(Basis &basis){
        if(!valid(basis))return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(!known_||!equal(last_,basis)){
            if(!advance())return false;
            known_=true;last_=basis;
        }
        basis.generation=generation_;return true;
    }
    void invalidate(){
        std::lock_guard<std::mutex> lock(mutex_);
        if(known_){known_=false;advance();}
    }
};
}}
