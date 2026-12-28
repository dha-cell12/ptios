#include "../shared/jsruntime/TLinkJSCoordinate.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <limits>
using namespace TLinkJSSDK::Coordinate;
static void good(const Geometry &g,Point input,double x,double y){
    Point result{-1,-1,Space::FramePixels};assert(toTouch(input,g,result)==Code::OK&&result.space==Space::TouchPixels&&result.x==x&&result.y==y);
}
static void bad(const Geometry &g,Point input,Code code){
    Point result{11,22,Space::FramePixels};assert(toTouch(input,g,result)==code&&result.space==Space::FramePixels&&result.x==11&&result.y==22);
}
int main(){
    Geometry g;g.uiPoints={414,736};g.nativePixels={1080,1920};g.renderPixels={1242,2208};g.framePixels={750,1334};g.touchPixels={1242,2208};
    assert(Point{}.space==Space::TouchPixels);
    good(g,{1241,2207},1241,2207);good(g,{0,0},0,0);
    good(g,{0.5,0.5,Space::Normalized},621,1104);good(g,{0,0,Space::Normalized},0,0);
    good(g,{std::nextafter(1.0,0.0),std::nextafter(1.0,0.0),Space::Normalized},1241,2207);
    for(double x:{-1.0,1.5,1242.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
        bad(g,{x,0},Code::InvalidArgument);
    bad(g,{1,0,Space::Normalized},Code::InvalidArgument);
    bad(g,{0,1,Space::Normalized},Code::InvalidArgument);
    for(Space space:{Space::UIPoints,Space::NativePixels,Space::RenderPixels,Space::FramePixels})
        bad(g,{1,1,space},Code::Unsupported);
    // Equal dimensions do not prove axes, and proof of one space is not transitive.
    g.proofMask=proof(Space::NativePixels);
    good(g,{1079,1919,Space::NativePixels},1241,2207);
    bad(g,{1,1,Space::RenderPixels},Code::Unsupported);
    bad(g,{1,1,Space::FramePixels},Code::Unsupported);
    bad(g,{1080,1,Space::NativePixels},Code::InvalidArgument);
    g.proofMask|=proof(Space::UIPoints);good(g,{207,368,Space::UIPoints},621,1104);
    bad(g,{414,736,Space::UIPoints},Code::InvalidArgument);
    g.proofMask|=proof(Space::FramePixels);
    good(g,{0,0,Space::FramePixels},0,0);
    bad(g,{0.5,1,Space::FramePixels},Code::InvalidArgument);
    auto unavailable=g;unavailable.touchPixels={};
    bad(unavailable,{0,0},Code::Unsupported);bad(unavailable,{0.5,0.5,Space::Normalized},Code::Unsupported);
    unavailable=g;unavailable.framePixels={750.5,1334};bad(unavailable,{1,1,Space::FramePixels},Code::Unsupported);
    bad(g,{1,1,static_cast<Space>(99)},Code::InvalidArgument);
    Rect rect{-1,-1,-1,-1,Space::FramePixels};
    assert(toTouchRect({0,0,1,1,Space::Normalized},g,rect)==Code::OK&&rect.x==0&&rect.y==0&&rect.width==1242&&rect.height==2208&&rect.space==Space::TouchPixels);
    assert(toTouchRect({0.5,0.5,0.5,0.5,Space::Normalized},g,rect)==Code::OK&&rect.x==621&&rect.y==1104&&rect.width==621&&rect.height==1104);
    assert(toTouchRect({0,0,1,1,Space::RenderPixels},g,rect)==Code::Unsupported);
    assert(toTouchRect({0.25,0.25,1.5,1.5,Space::TouchPixels},g,rect)==Code::OK&&rect.width==2&&rect.height==2);
    assert(toTouchRect({749,1333,1,1,Space::FramePixels},g,rect)==Code::OK&&rect.x+rect.width==1242&&rect.y+rect.height==2208);
    const auto held=rect;
    for(Rect invalid:std::initializer_list<Rect>{{0,0,0,1,Space::TouchPixels},{1241,2207,2,1,Space::TouchPixels},
        {0,0,1.0001,1,Space::Normalized},{0,0,std::numeric_limits<double>::infinity(),1,Space::Normalized}}){
        assert(toTouchRect(invalid,g,rect)==Code::InvalidArgument&&rect.x==held.x&&rect.y==held.y&&rect.width==held.width&&rect.height==held.height);
    }
    uint32_t seed=123456789;
    auto rand=[&]{seed=1664525u*seed+1013904223u;return seed;};
    for(unsigned i=0;i<100000;++i){
        const uint64_t sw=rand()%2000+1,sh=rand()%2000+1,tw=rand()%2000+1,th=rand()%2000+1;
        const uint64_t x=rand()%sw,y=rand()%sh;
        Geometry q;q.framePixels={double(sw),double(sh)};q.touchPixels={double(tw),double(th)};q.proofMask=proof(Space::FramePixels);
        const auto expectedX=(2*x+1)*tw/(2*sw),expectedY=(2*y+1)*th/(2*sh);
        good(q,{double(x),double(y),Space::FramePixels},double(expectedX),double(expectedY));
        q.proofMask=0;bad(q,{double(x),double(y),Space::FramePixels},Code::Unsupported);
    }
    puts("SDK v2 typed coordinate conversion PASS: 100k integer pixel-center oracle cases, direct touch and normalized bounds, independent raster dimensions, explicit proof and fail-closed unavailable mapping.");
}
