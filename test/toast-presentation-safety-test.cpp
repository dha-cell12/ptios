#include "../shared/TLinkToastPresentation.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
namespace T=TLinkToastPresentation;
int main(){
    for(unsigned n=0;n<100000;++n){
        const double width=200+n%1200,height=200+(n*13)%1600;
        const double top=n%80,bottom=n%60,left=n%10,right=n%11;
        const double textWidth=n%5000,textHeight=n%800;
        for(int position:{-1,0,1,2,3}){
            T::Rect rect;assert(T::layout(width,height,top,bottom,left,right,textWidth,textHeight,position,rect));
            assert(rect.width>0&&rect.height>0&&rect.x>=left+12&&rect.y>=top+12);
            assert(rect.x+rect.width<=width-right-12+0.000001&&rect.y+rect.height<=height-bottom-12+0.000001);
            assert(std::fabs((rect.x+rect.width/2)-(left+12+(width-left-right-24)/2))<0.000001);
            if(position==1)assert(rect.y+rect.height==height-bottom-12);else assert(rect.y==top+12);
        }
        T::Generation owner;const auto first=owner.advance();assert(owner.current(first));
        const auto second=owner.advance();assert(!owner.current(first)&&owner.current(second));
        owner.advance();assert(!owner.current(second)&&!owner.current(0));
    }
    T::Rect rect;const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    for(double bad:{0.0,-1.0,nan,inf,16385.0})assert(!T::layout(bad,844,0,0,0,0,20,20,0,rect));
    assert(!T::layout(390,844,800,100,0,0,20,20,0,rect));
    assert(!T::layout(390,844,0,0,200,200,20,20,0,rect));
    assert(!T::layout(390,844,0,0,0,0,nan,20,0,rect));
    assert(T::layout(390,844,nan,inf,-1,0,100,20,0,rect)&&rect.y==12);
    assert(T::delayNanos(2.5)==2500000000LL&&T::delayNanos(0)==0&&T::delayNanos(nan)==0&&T::delayNanos(inf)==0);
    assert(T::delayNanos(1e100)==INT64_MAX&&T::delayNanos(2147483647.0)>0);
    T::Generation wrap(UINT64_MAX);assert(wrap.advance()==1&&wrap.current(1)&&!wrap.current(UINT64_MAX));
    puts("Toast presentation passed: 100k point/safe-area/wrapping/orientation plans and replacement/hide/stale-timer lifecycles, invalid geometry, nonfinite/overflow delays and generation wrap.");
}
