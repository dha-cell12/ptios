#include "../shared/TLinkNativeFrameSearch.h"
#include "../shared/TLinkNativeFrameMulti.h"
#include "../shared/TLinkNativeColorPoints.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
#include <string>
using BOOL=bool;
namespace CurrentTrollColor {
#include "TrollColorPredicateUnderTest.inc"
}
#include "ColorScanAdaptersUnderTest.inc"
#include "fixtures/color-pixels-before-consolidation.inc"

struct ScanProbe {
    unsigned stops=0,consumes=0,stopAt=0,cancelAt=0,throwStop=0,throwConsume=0;
    unsigned remaining=0;
    bool cancelled=false,exhausted=false;
    std::string trace;
    bool stopped(){
        trace+='S';++stops;
        if(stops==throwStop)throw std::runtime_error("stop");
        return cancelled||exhausted||(stopAt&&stops>=stopAt);
    }
    bool consume(){
        trace+='C';++consumes;
        if(consumes==throwConsume)throw std::runtime_error("consume");
        if(consumes==cancelAt)cancelled=true;
        if(!remaining){exhausted=true;return false;}
        --remaining;
        return (remaining&1023)!=0||!stopped();
    }
};
static bool same(const TLinkColorResult &a,const TLinkColorResult &b){return a.x==b.x&&a.y==b.y&&a.r==b.r&&a.g==b.g&&a.b==b.b;}
static bool same(const TLinkNativeFrameSearchValue &a,const TLinkNativeFrameSearchValue &b){return a.x==b.x&&a.y==b.y&&a.red==b.red&&a.green==b.green&&a.blue==b.blue&&a.ageMs==b.ageMs&&a.totalMs==b.totalMs;}
static bool same(const TLinkNativeFrameMultiValue &a,const TLinkNativeFrameMultiValue &b){return a.x==b.x&&a.y==b.y&&a.ageMs==b.ageMs&&a.totalMs==b.totalMs;}
static bool same(bool a,bool b){return a==b;}
static size_t comparisons=0;
template<class Output,class Before,class Current>
static void compare(const ScanProbe &profile,const Output &initial,Before before,Current current){
    ScanProbe old=profile,now=profile;Output expected=initial,actual=initial;
    int a=-777,b=-777;bool oldThrew=false,newThrew=false;
    try{a=int(before(old,expected));}catch(const std::runtime_error &){oldThrew=true;}
    try{b=int(current(now,actual));}catch(const std::runtime_error &){newThrew=true;}
    assert(a==b&&oldThrew==newThrew&&same(expected,actual));
    assert(old.trace==now.trace&&old.stops==now.stops&&old.consumes==now.consumes&&old.remaining==now.remaining&&old.cancelled==now.cancelled&&old.exhausted==now.exhausted);
    ++comparisons;
}
static ScanProbe profile(unsigned trial){
    ScanProbe p;p.remaining=trial%7?trial%79:4096;
    if(trial%11==0)p.stopAt=trial%5+1;
    if(trial%13==0)p.cancelAt=trial%8+1;
    if(trial%17==0)p.throwStop=trial%4+1;
    if(trial%19==0)p.throwConsume=trial%9+1;
    return p;
}
static void frozenCases(){
    for(unsigned trial=0;trial<20000;++trial){
        const int width=int(trial%13)+1,height=int(trial%11)+1;
        const size_t stride=size_t(width)*4+trial%4*8;
        std::vector<uint8_t> rgba(size_t(width)*height*4),bgra(stride*height,0xfd);
        for(int y=0;y<height;++y)for(int x=0;x<width;++x){
            const uint8_t r=uint8_t((x*31+y*13+trial)%251),g=uint8_t((x*7+y*29+trial/3)%251),b=uint8_t((x*17+y*3+trial/7)%251);
            uint8_t *live=rgba.data()+(size_t(y)*width+x)*4,*frame=bgra.data()+size_t(y)*stride+size_t(x)*4;
            live[0]=frame[2]=r;live[1]=frame[1]=g;live[2]=frame[0]=b;live[3]=frame[3]=255;
        }
        const ScanProbe p=profile(trial);
        const uint8_t *target=rgba.data()+(size_t(trial%unsigned(height))*width+trial%unsigned(width))*4;
        TLinkColorPoint low={0,0,target[0],target[1],target[2]},high=low;
        if(trial%3==0){low.r=low.g=low.b=0;high.r=high.g=high.b=255;}
        if(trial%3==1){low.r=low.g=low.b=high.r=high.g=high.b=255;}
        TLinkColorResult initial;initial.x=71;initial.y=72;initial.r=73;initial.g=74;initial.b=75;
        const int skip=trial%23==0?INT_MAX:int(trial%5);
        compare(p,initial,[&](ScanProbe &q,TLinkColorResult &out){return PriorColorScan::TLinkColorRangeScan(rgba.data(),width,height,skip,low,high,q,out);},
            [&](ScanProbe &q,TLinkColorResult &out){return CurrentColorScan::TLinkColorRangeScan(rgba.data(),width,height,skip,low,high,q,out);});
        TLinkNativeFrameSearchRequest search;search.frame.frameId=1;search.frame.pointCoord=trial%2!=0;
        search.x=double(int(trial%19)-3)*.5;search.y=double(int(trial%17)-3)*.5;
        search.width=double(int(trial%23)-2);search.height=double(int(trial%13)-2);search.skip=int(trial%5);
        search.redMin=low.r;search.redMax=high.r;search.greenMin=low.g;search.greenMax=high.g;search.blueMin=low.b;search.blueMax=high.b;
        const double scales[]={.5,1,1.25,2,16,NAN};const double scale=scales[trial%6];
        TLinkNativeFrameSearchValue frameInitial;frameInitial.x=71;frameInitial.y=72;frameInitial.red=73;frameInitial.ageMs=74;frameInitial.totalMs=75;
        compare(p,frameInitial,[&](ScanProbe &q,TLinkNativeFrameSearchValue &out){return PriorColorScan::TLinkFrameSearchScan(bgra.data(),width,height,stride,scale,search,q,out);},
            [&](ScanProbe &q,TLinkNativeFrameSearchValue &out){return CurrentColorScan::TLinkFrameSearchScan(bgra.data(),width,height,stride,scale,search,q,out);});
        std::vector<TLinkColorPoint> points;
        for(unsigned n=0;n<trial%5;++n){
            TLinkColorPoint point={int((trial+n)%5)-2,int((trial+n*3)%5)-2,target[0],target[1],target[2]};
            if(trial%97==0)point.dx=INT_MIN;
            if(trial%101==0)point.dy=INT_MAX;
            points.push_back(point);
        }
        const int mode=int(trial%2);const double tolerance=mode?double(trial%256):double(trial%101)/100;
        TLinkColorRect region;region.width=width;region.height=height;
        TLinkColorRect anchors,crop;
        TLinkNativeFrameMultiValue multiInitial;multiInitial.x=71;multiInitial.y=72;multiInitial.ageMs=73;multiInitial.totalMs=74;
        compare(p,multiInitial,[&](ScanProbe &q,TLinkNativeFrameMultiValue &out){return PriorColorScan::TLinkFrameMultiScan(bgra.data(),width,height,stride,region,points,mode,tolerance,int(trial%5),q,out);},
            [&](ScanProbe &q,TLinkNativeFrameMultiValue &out){return CurrentColorScan::TLinkFrameMultiScan(bgra.data(),width,height,stride,region,points,mode,tolerance,int(trial%5),q,out);});
        if(TLinkColorAnchors(width,height,region,points,anchors,crop)){
            std::vector<uint8_t> cropped(size_t(crop.width)*crop.height*4);
            for(int y=0;y<crop.height;++y)std::memcpy(cropped.data()+size_t(y)*crop.width*4,rgba.data()+(size_t(crop.y+y)*width+crop.x)*4,size_t(crop.width)*4);
            compare(p,initial,[&](ScanProbe &q,TLinkColorResult &out){return PriorColorScan::TLinkColorMultiScan(cropped.data(),crop.width,crop,anchors,points,mode,tolerance,skip,q,out);},
                [&](ScanProbe &q,TLinkColorResult &out){return CurrentColorScan::TLinkColorMultiScan(cropped.data(),crop.width,crop,anchors,points,mode,tolerance,skip,q,out);});
        }
        // A tight subimage gives the live adapter a nonzero buffer origin.
        TLinkColorRect liveCrop;liveCrop.x=width/2;liveCrop.y=height/2;liveCrop.width=width-liveCrop.x;liveCrop.height=height-liveCrop.y;
        std::vector<uint8_t> cropped(size_t(liveCrop.width)*liveCrop.height*4);
        for(int y=0;y<liveCrop.height;++y)std::memcpy(cropped.data()+size_t(y)*liveCrop.width*4,rgba.data()+(size_t(liveCrop.y+y)*width+liveCrop.x)*4,size_t(liveCrop.width)*4);
        std::vector<TLinkColorPoint> absolute;
        for(unsigned n=0;n<trial%7;++n){
            TLinkColorPoint point={liveCrop.x+int(n%unsigned(liveCrop.width)),liveCrop.y+int((n*3)%unsigned(liveCrop.height)),target[0],target[1],target[2]};absolute.push_back(point);
        }
        compare(p,false,[&](ScanProbe &q,bool &out){return PriorColorScan::TLinkNativeColorPointsCompare(cropped.data(),liveCrop.width,liveCrop,absolute,mode,tolerance,q,out);},
            [&](ScanProbe &q,bool &out){return CurrentColorScan::TLinkNativeColorPointsCompare(cropped.data(),liveCrop.width,liveCrop,absolute,mode,tolerance,q,out);});
        if(trial%3==0){TLinkColorPoint invalid={INT_MIN,INT_MAX,0,0,0};absolute.push_back(invalid);}
        compare(p,false,[&](ScanProbe &q,bool &out){return PriorColorScan::TLinkFrameColorsEvaluate(bgra.data(),width,height,stride,scale,absolute,search.frame.pointCoord,mode,tolerance,q,out);},
            [&](ScanProbe &q,bool &out){return CurrentColorScan::TLinkFrameColorsEvaluate(bgra.data(),width,height,stride,scale,absolute,search.frame.pointCoord,mode,tolerance,q,out);});
    }
}
static void boundaryCases(){
    // Distinct RGB/alpha and padding prove byte-order and stride selection.
    const uint8_t rgba[]={11,23,47,199},bgra[]={47,23,11,199,255,255,255,255};
    TLinkColorPoint low={0,0,11,23,47},high=low;ScanProbe live,frame;live.remaining=frame.remaining=9;live.cancelAt=frame.cancelAt=1;
    TLinkColorResult result;
    const auto stopped=CurrentColorScan::TLinkColorRangeScan(rgba,1,1,INT_MAX,low,high,live,result);
    assert(stopped==TLinkColorScan::Stopped&&result.r==11&&result.g==23&&result.b==47&&live.trace=="SCS");
    TLinkNativeFrameSearchRequest search;search.redMin=search.redMax=11;search.greenMin=search.greenMax=23;search.blueMin=search.blueMax=47;
    TLinkNativeFrameSearchValue out;
    const auto done=CurrentColorScan::TLinkFrameSearchScan(bgra,1,1,8,1,search,frame,out);
    assert(done==TLinkFrameSearchStatus::Done&&out.red==11&&out.green==23&&out.blue==47&&frame.trace=="SC");
    std::vector<TLinkColorPoint> invalid(1,TLinkColorPoint{INT_MIN,0,0,0,0});bool matched=true;ScanProbe beforeWork;beforeWork.remaining=0;
    assert(CurrentColorScan::TLinkFrameColorsEvaluate(nullptr,1,1,0,1,invalid,false,1,0,beforeWork,matched)&&!matched&&beforeWork.trace.empty());
    // A near-INT_MAX global origin maps to one safe local pixel; skip cannot wrap.
    TLinkColorRect anchors;anchors.x=INT_MAX-1;anchors.y=INT_MAX-1;anchors.width=anchors.height=1;
    const TLinkColorPixelView image(rgba,4,anchors.x,anchors.y);std::vector<TLinkColorPoint> points(1,low);
    ScanProbe work;work.remaining=4;
    const auto large=TLinkColorMultiPixels<0,2,true>(image,anchors,points,1,0,INT_MAX,work,result);
    assert(large==TLinkColorScan::Match&&result.x==INT_MAX-1&&result.y==INT_MAX-1);
    // Frozen wrappers compare the real production budget as well as scripted probes.
    for(uint64_t limit:{UINT64_C(0),UINT64_C(1),UINT64_C(2)}){
        TLinkColorResult expected,actual;TLinkColorScan a,b;
        {TLinkColorRequest request({},TLinkNativeNowNs(),limit);a=PriorColorScan::TLinkColorRangeScan(rgba,1,1,0,low,high,request,expected);}
        {TLinkColorRequest request({},TLinkNativeNowNs(),limit);b=TLinkColorRangeScan(rgba,1,1,0,low,high,request,actual);}
        assert(a==b&&same(expected,actual));
    }
}
static void trollPredicateCases(){
    uint32_t random=6173;
    for(unsigned n=0;n<100000;++n){
        int rgb[6];for(auto &v:rgb){random=random*1664525U+1013904223U;v=int(random>>24);}
        const int mode=n%7==0?-1:int(n%2);double tolerance=mode==1?double(n%256)+.5:double(n%10001)/10000;
        if(mode!=1&&n%37==0)tolerance=NAN;
        const bool expected=PriorColorScan::TLinkColorMatches(rgb[0],rgb[1],rgb[2],rgb[3],rgb[4],rgb[5],mode,tolerance);
        const bool actual=CurrentTrollColor::TLinkColorMatches(rgb[0],rgb[1],rgb[2],rgb[3],rgb[4],rgb[5],mode,tolerance);
        assert(expected==actual);
    }
}
void testColorPixelScans(){
    frozenCases();boundaryCases();trollPredicateCases();
    printf("Color pixels passed: %zu frozen complete adapter/trace cases, RGBA/BGRA/stride/crop, exact stop/work/throw/publication order, invalid coordinates, INT_MAX skip/origins and real production budget parity.\n",comparisons);
    puts("TrollStore color predicate passed: actual production adapter and 100k frozen channel/mode/tolerance comparisons share the root predicate.");
}
