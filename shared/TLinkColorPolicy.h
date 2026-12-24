#ifndef TLINK_COLOR_POLICY_H
#define TLINK_COLOR_POLICY_H
#include "TLinkNativeBudget.h"
#include "TLinkColorPixels.h"
#include "TLinkImageStorage.h"
#include "TLinkImageRegion.h"
#include <cmath>
#include <climits>
#include <cstdlib>
#include <cerrno>
#include <cctype>
#include <vector>
inline bool TLinkColorInt(const char *text,int &value){
    if(!text)return false;errno=0;char *end=nullptr;long long parsed=std::strtoll(text,&end,10);
    if(end==text||errno==ERANGE||parsed<INT_MIN||parsed>INT_MAX)return false;
    while(*end&&std::isspace(static_cast<unsigned char>(*end)))++end;
    if(*end)return false;value=static_cast<int>(parsed);return true;
}
inline bool TLinkColorDouble(const char *text,double &value){
    if(!text)return false;errno=0;char *end=nullptr;double parsed=std::strtod(text,&end);
    if(end==text||errno==ERANGE||!std::isfinite(parsed))return false;
    while(*end&&std::isspace(static_cast<unsigned char>(*end)))++end;
    if(*end)return false;value=parsed;return true;
}
inline bool TLinkColorRegion(int sw,int sh,int x,int y,int width,int height,bool clamp,TLinkColorRect &out){
    size_t pixels=0;if(!TLinkImagePixels(sw>0?size_t(sw):0,sh>0?size_t(sh):0,8388608,&pixels))return false;
    return TLinkImageClipRegion(sw,sh,x,y,width,height,clamp,out);
}
inline bool TLinkColorAnchors(int sw,int sh,const TLinkColorRect &region,const std::vector<TLinkColorPoint> &points,TLinkColorRect &anchors,TLinkColorRect &crop){
    if(points.empty())return false;
    int64_t minX=INT_MAX,minY=INT_MAX,maxX=INT_MIN,maxY=INT_MIN;
    for(const auto &p:points){minX=std::min(minX,int64_t(p.dx));minY=std::min(minY,int64_t(p.dy));maxX=std::max(maxX,int64_t(p.dx));maxY=std::max(maxY,int64_t(p.dy));}
    int64_t x=std::max(int64_t(region.x),-minX),y=std::max(int64_t(region.y),-minY);
    int64_t endX=std::min(int64_t(region.x)+region.width-1,int64_t(sw)-1-maxX),endY=std::min(int64_t(region.y)+region.height-1,int64_t(sh)-1-maxY);
    if(x>endX||y>endY)return false;
    anchors.x=int(x);anchors.y=int(y);anchors.width=int(endX-x+1);anchors.height=int(endY-y+1);
    crop.x=int(x+minX);crop.y=int(y+minY);crop.width=int(endX-x+1+maxX-minX);crop.height=int(endY-y+1+maxY-minY);return true;
}
inline TLinkImageComputeGate &TLinkColorGate(){static TLinkImageComputeGate gate;return gate;}
inline TLinkImageMemory &TLinkColorMemory(){static TLinkImageMemory memory(32*1024*1024,0,32*1024*1024);return memory;}
class TLinkColorRequest {
    TLinkNativeBudgetPtr parent_;uint64_t started_;TLinkImageWork work_;uint64_t remaining_;bool exhausted_=false;
public:
    explicit TLinkColorRequest(TLinkNativeBudgetPtr parent,uint64_t start=TLinkNativeNowNs(),uint64_t comparisons=16777216):parent_(std::move(parent)),started_(start),work_(TLinkColorGate()),remaining_(comparisons){}
    bool admitted()const{return bool(work_);}
    bool stopped(uint64_t now=TLinkNativeNowNs())const{return exhausted_||now-started_>=3000000000ULL||(parent_&&parent_->stopped());}
    bool consume(){if(!remaining_){exhausted_=true;return false;}--remaining_;return (remaining_&1023)!=0||!stopped();}
    const char *error()const{return exhausted_?"color_work_limit":"color_cancelled_or_timed_out";}
};
// Image, crop and point bounds are preflighted by the adapter/planner; no ObjC work here.
inline TLinkColorScan TLinkColorRangeScan(const uint8_t *rgba,int width,int height,int skip,const TLinkColorPoint &low,const TLinkColorPoint &high,TLinkColorRequest &request,TLinkColorResult &out){
    TLinkColorRect region;region.width=width;region.height=height;
    return TLinkColorRangePixels<0,2,true>(TLinkColorPixelView(rgba,size_t(width)*4),region,skip,low,high,request,out);
}
inline TLinkColorScan TLinkColorMultiScan(const uint8_t *rgba,int width,const TLinkColorRect &crop,const TLinkColorRect &anchors,const std::vector<TLinkColorPoint> &points,int mode,double value,int skip,TLinkColorRequest &request,TLinkColorResult &out){
    return TLinkColorMultiPixels<0,2,true>(TLinkColorPixelView(rgba,size_t(width)*4,crop.x,crop.y),anchors,points,mode,value,skip,request,out);
}
#endif
