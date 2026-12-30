#include "../shared/jsruntime/TLinkJSCoordinateBasisCore.h"
#include <cassert>
#include <limits>
#include <cstdio>
namespace B=TLinkJSSDK::CoordinateBasis;
static B::Sample sample(B::QuarterTurn turn,double w=414,double h=736){
    B::Sample s;s.ui={w,h};
    s.fixed=turn==B::QuarterTurn::Clockwise90||turn==B::QuarterTurn::Clockwise270?B::Extent{h,w}:s.ui;
    const auto ui=B::probes(s.ui),fixed=B::probes(s.fixed);
    for(size_t i=0;i<ui.size();++i){
        s.forward[i]=B::transform(ui[i],s.ui,turn);
        s.reverse[i]=B::transform(fixed[i],s.fixed,B::inverse(turn));
    }
    return s;
}
int main(){
    B::Tracker tracker;
    uint64_t previous=0;
    for(unsigned i=0;i<4;++i){
        const auto turn=static_cast<B::QuarterTurn>(i);
        const auto s=sample(turn);
        B::Basis basis;
        assert(B::coherent(s,s,basis)&&basis.turn==turn);
        assert(tracker.publish(basis)&&basis.generation>previous);
        previous=basis.generation;
        B::Basis same;assert(B::coherent(s,s,same)&&tracker.publish(same)&&same.generation==previous);
        for(size_t j=0;j<s.forward.size();++j){
            auto bad=s;bad.forward[j].x+=0.01;
            assert(!B::classify(bad,basis));
            bad=s;bad.reverse[j].y-=0.01;
            assert(!B::classify(bad,basis));
        }
        auto bad=s;bad.forward[0].x=std::numeric_limits<double>::infinity();
        assert(!B::classify(bad,basis));
        bad=s;bad.reverse[4].y=std::numeric_limits<double>::quiet_NaN();
        assert(!B::classify(bad,basis));
        bad=s;bad.fixed.width+=1;assert(!B::classify(bad,basis));
        const auto opposite=sample(static_cast<B::QuarterTurn>((i+2)%4));
        assert(!B::coherent(s,opposite,basis)); // Same extents, different axes.
    }
    auto s=sample(B::QuarterTurn::Identity);
    B::Basis basis;assert(B::coherent(s,s,basis)&&tracker.publish(basis));
    const auto beforeInvalidation=basis.generation;
    tracker.invalidate();
    assert(tracker.publish(basis)&&basis.generation>beforeInvalidation);
    for(double invalid:{0.0,-1.0,32769.0,std::numeric_limits<double>::infinity()}){
        auto bad=s;bad.ui.width=invalid;assert(!B::classify(bad,basis));
    }
    // A square with matching dimensions is still not orientation evidence.
    auto square=sample(B::QuarterTurn::Clockwise90,100,100);
    assert(B::classify(square,basis)&&basis.turn==B::QuarterTurn::Clockwise90);
    auto mirror=s;
    for(auto &p:mirror.forward)p.x=s.ui.width-p.x;
    for(auto &p:mirror.reverse)p.x=s.ui.width-p.x;
    assert(!B::classify(mirror,basis));
    puts("SDK v2 coordinate basis portable: explicit inverse corners/interior, four turns, mirror/drift/finite/generation checks.");
}
