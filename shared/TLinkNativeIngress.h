#ifndef TLINK_NATIVE_INGRESS_H
#define TLINK_NATIVE_INGRESS_H
#include <cstddef>
#include <initializer_list>

// Request adapters supply their exact fixed overhead and encoded field sizes.
// Consume remaining capacity instead of summing untrusted size_t lengths.
inline bool TLinkNativeInputFits(size_t fixed,std::initializer_list<size_t> fields,size_t limit=8192) {
    if(fixed>limit)return false;
    size_t remaining=limit-fixed;
    for(size_t units:fields){if(units>remaining)return false;remaining-=units;}
    return true;
}
#endif
