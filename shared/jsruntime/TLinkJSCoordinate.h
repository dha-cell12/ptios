#pragma once
#include <cmath>
#include <cstdint>

namespace TLinkJSSDK { namespace Coordinate {
enum class Space : uint8_t {UIPoints,NativePixels,RenderPixels,FramePixels,TouchPixels,Normalized};
struct Point {double x=0,y=0;Space space=Space::TouchPixels;};
struct Rect {double x=0,y=0,width=0,height=0;Space space=Space::TouchPixels;};
struct Extent {double width=0,height=0;};
enum class Code {OK,InvalidArgument,Unsupported};
// Explicit same-axis, same-origin evidence supplied only by a trusted provider.
// Sizes, scale, orientation strings or matching aspect ratios never set a bit.
using ProofMask=uint32_t;
inline constexpr ProofMask proof(Space space){
    return space==Space::UIPoints?1u:space==Space::NativePixels?2u:
        space==Space::RenderPixels?4u:space==Space::FramePixels?8u:0u;
}
struct Geometry {
    Extent uiPoints,nativePixels,renderPixels,framePixels,touchPixels;
    ProofMask proofMask=0;
};
inline bool valid(Extent size){
    return std::isfinite(size.width)&&std::isfinite(size.height)&&size.width>0&&size.height>0&&
        size.width<=32768&&size.height<=32768;
}
inline bool validPixels(Extent size){
    return valid(size)&&std::floor(size.width)==size.width&&std::floor(size.height)==size.height&&
        size.width*size.height<=16777216;
}
inline bool validTouchPixels(Extent size){return validPixels(size);}
inline const char *name(Space space){
    switch(space){
        case Space::UIPoints:return "ui-points";case Space::NativePixels:return "native-pixels";
        case Space::RenderPixels:return "render-pixels";case Space::FramePixels:return "frame-pixels";
        case Space::TouchPixels:return "touch-pixels";case Space::Normalized:return "normalized";
    }return nullptr;
}
inline bool same(Extent a,Extent b){return a.width==b.width&&a.height==b.height;}
inline bool pointBounds(Point point,Extent extent,bool pixels){
    return std::isfinite(point.x)&&std::isfinite(point.y)&&point.x>=0&&point.y>=0&&
        point.x<extent.width&&point.y<extent.height&&
        (!pixels||(std::floor(point.x)==point.x&&std::floor(point.y)==point.y));
}
inline Extent extent(const Geometry &g,Space space){
    switch(space){
        case Space::UIPoints:return g.uiPoints;case Space::NativePixels:return g.nativePixels;
        case Space::RenderPixels:return g.renderPixels;case Space::FramePixels:return g.framePixels;
        case Space::TouchPixels:return g.touchPixels;case Space::Normalized:return {1,1};
    }return {};
}
// Internal touch output always consists of integer native injector indices.
// Direct touch-pixels need no mapping proof. A normalized point is a continuous
// coordinate relative to the actual touch raster: 0 is the near edge, 1 is the
// excluded far edge. Cross-raster pixel inputs denote pixel centers; continuous
// UI points denote edges. All cross-space transforms require direct proof to
// touch; no clamping, implicit rotation, transitive or aspect-ratio inference.
inline Code toTouch(Point input,const Geometry &g,Point &output){
    if(!name(input.space)||!std::isfinite(input.x)||!std::isfinite(input.y)||
        input.x<0||input.y<0)return Code::InvalidArgument;
    const bool pixels=input.space!=Space::UIPoints&&input.space!=Space::Normalized;
    if(pixels&&(std::floor(input.x)!=input.x||std::floor(input.y)!=input.y))return Code::InvalidArgument;
    if(input.space==Space::Normalized&&(input.x>=1||input.y>=1))return Code::InvalidArgument;
    if(!validTouchPixels(g.touchPixels))return Code::Unsupported;
    if(input.space==Space::TouchPixels){
        if(!pointBounds(input,g.touchPixels,true)||input.x>9999||input.y>9999)return Code::InvalidArgument;
        output=input;return Code::OK;
    }
    const bool normalized=input.space==Space::Normalized;
    if(!normalized&&!(g.proofMask&proof(input.space)))return Code::Unsupported;
    const auto source=extent(g,input.space);
    if(!(pixels?validPixels(source):valid(source)))return Code::Unsupported;
    if(!pointBounds(input,source,pixels))return Code::InvalidArgument;
    const double center=pixels?0.5:0.0;
    Point converted{std::floor((input.x+center)*g.touchPixels.width/source.width),
                    std::floor((input.y+center)*g.touchPixels.height/source.height),Space::TouchPixels};
    if(!pointBounds(converted,g.touchPixels,true)||converted.x>9999||converted.y>9999)return Code::InvalidArgument;
    output=converted;return Code::OK;
}
// Rectangles represent continuous edges, not pixel-center indices or touch
// commands. Outward-round once into integer touch-raster edges; far edges may
// equal the raster dimensions. G1 frame ROI remains separate and unchanged.
inline Code toTouchRect(Rect input,const Geometry &g,Rect &output){
    if(!name(input.space)||!std::isfinite(input.x)||!std::isfinite(input.y)||
        !std::isfinite(input.width)||!std::isfinite(input.height)||input.x<0||input.y<0||
        input.width<=0||input.height<=0)return Code::InvalidArgument;
    const double right=input.x+input.width,bottom=input.y+input.height;
    if(!std::isfinite(right)||!std::isfinite(bottom)||right<=input.x||bottom<=input.y)return Code::InvalidArgument;
    if(!validTouchPixels(g.touchPixels))return Code::Unsupported;
    const bool direct=input.space==Space::TouchPixels,normalized=input.space==Space::Normalized;
    if(!direct&&!normalized&&!(g.proofMask&proof(input.space)))return Code::Unsupported;
    const auto source=extent(g,input.space);
    const bool pixels=input.space!=Space::UIPoints&&!normalized;
    if(!(pixels?validPixels(source):valid(source)))return Code::Unsupported;
    if(right>source.width||bottom>source.height)return Code::InvalidArgument;
    const double left=std::floor(input.x*g.touchPixels.width/source.width);
    const double top=std::floor(input.y*g.touchPixels.height/source.height);
    const double endX=std::ceil(right*g.touchPixels.width/source.width);
    const double endY=std::ceil(bottom*g.touchPixels.height/source.height);
    if(left<0||top<0||endX>g.touchPixels.width||endY>g.touchPixels.height||endX<=left||endY<=top)
        return Code::InvalidArgument;
    output={left,top,endX-left,endY-top,Space::TouchPixels};return Code::OK;
}
}}
