#ifndef TLINK_NATIVE_INGRESS_H
#define TLINK_NATIVE_INGRESS_H
#include "TLinkBoundedSize.h"
#include <cstddef>
#include <initializer_list>

// Request adapters supply their exact fixed overhead and encoded field sizes.
// Consume remaining capacity instead of summing untrusted size_t lengths.
inline bool TLinkNativeInputFits(size_t fixed,std::initializer_list<size_t> fields,size_t limit=8192) {
    if(fixed>limit)return false;
    for(size_t units:fields)if(!TLinkCheckedSizeAdd(fixed,units,limit))return false;
    return true;
}
#endif
