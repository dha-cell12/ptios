#include "../shared/TLinkVisionOCRWire.h"
#include <cassert>
#include <cstdio>
#include <limits>
namespace W=TLinkVisionOCRWire;
int main(){
    using V=W::Version;
    for(unsigned n=0;n<100000;++n){
        const unsigned version=n%6;const size_t fields=n%21;
        const bool header=(version==2||version==3||version==4)&&fields>=(version==4?15U:12U);
        assert(W::validHeader(static_cast<V>(version),fields)==header);
        assert(W::inlinePayload(static_cast<V>(version))==(version==3||version==4));
        const uint64_t length=uint64_t(n)*793;
        assert(W::validLength(length)==(length>0&&length<=33554432));
        const size_t width=n%13001,height=(n*7U)%13001,stride=width*4+(n%3?0:4);
        const size_t bytes=height*stride+(n%5==0?1:0);
        const bool size=width>0&&height>0&&stride>=width*4&&bytes==height*stride;
        assert(W::rgbaPayloadSize(width,height,stride,bytes)==size);
        assert(W::rgbaExtent(width,height,stride,bytes)==(size&&width<=12000&&height<=12000));
    }
    const size_t maximum=std::numeric_limits<size_t>::max();
    assert(!W::rgbaPayloadSize(maximum,1,maximum,maximum));
    assert(!W::rgbaPayloadSize(1,maximum,4,maximum));
    assert(!W::rgbaPayloadSize(1,1,0,0));
    assert(W::rgbaPayloadSize(maximum/4,1,maximum,maximum));
    assert(W::rgbaExtent(12000,1,48000,48000));
    assert(!W::rgbaExtent(12001,1,48004,48004));
    assert(W::validLength(W::MaxPayloadBytes)&&!W::validLength(W::MaxPayloadBytes+1));
    assert(!W::validLength(UINT64_MAX));
    assert(W::metadataOffset(V::PathPNG)==2&&W::metadataOffset(V::InlinePNG)==2&&W::metadataOffset(V::InlineRGBA)==5);
    puts("Vision OCR wire core passed: 100k version/header/length/RGBA plans, exact 32-MiB admission, 12000-axis bounds and SIZE_MAX/zero-stride overflow refusal.");
}
