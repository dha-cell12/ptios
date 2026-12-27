#pragma once
#include "TLinkJSFramePixels.h"
#include <cstring>

namespace TLinkJSSDK { namespace Frame {
// The owning native adapter reserves and allocates the independent destination
// first. Copy exact native bytes only, never sample/convert/reopen/recapture.
// On a stop, the private partially-written allocation is discarded by its owner.
inline Code copyCropPixels(const NativeValue &frame,const uint8_t *source,int sourceStride,size_t sourceLength,
    const Region &region,uint8_t *destination,size_t destinationLength,const Stop &stop){
    if(!stop)return Code::Cancelled;
    auto code=stop();if(code!=Code::OK)return code;
    if(!validCrop(frame,region))return Code::InvalidArgument;
    if(!source||!destination||!colorGeometry(frame,sourceStride,sourceLength))return Code::BackendUnavailable;
    const size_t row=size_t(region.width)*4,bytes=row*size_t(region.height);
    if(destinationLength!=bytes)return Code::BackendUnavailable;
    // Do not permit aliasing even with a miswired native adapter.
    const uintptr_t begin=reinterpret_cast<uintptr_t>(source),target=reinterpret_cast<uintptr_t>(destination);
    if((target>=begin&&target-begin<sourceLength)||(begin>=target&&begin-target<destinationLength))return Code::BackendUnavailable;
    for(int y=0;y<region.height;++y){
        const auto *input=source+size_t(region.y+y)*size_t(sourceStride)+size_t(region.x)*4;
        auto *output=destination+size_t(y)*row;
        for(size_t offset=0;offset<row;offset+=4096){
            code=stop();if(code!=Code::OK)return code;
            std::memcpy(output+offset,input+offset,std::min(size_t(4096),row-offset));
        }
    }
    return stop();
}
}}
