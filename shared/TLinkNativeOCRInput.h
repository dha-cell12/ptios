#ifndef TLINK_NATIVE_OCR_INPUT_H
#define TLINK_NATIVE_OCR_INPUT_H
#include "TLinkNativeNumber.h"
#include "TLinkNativeIngress.h"
#include <cstddef>
inline bool TLinkNativeOCRInputFits(int frameId,int oem,int psm,int scale,int threshold,int age,size_t regionUnits,size_t langUnits,size_t whitelistUnits,size_t coordUnits){
    size_t used=26+TLinkNativeIntegerBytes(frameId)+TLinkNativeIntegerBytes(oem)+TLinkNativeIntegerBytes(psm)+
        TLinkNativeIntegerBytes(scale)+TLinkNativeIntegerBytes(threshold)+TLinkNativeIntegerBytes(age);
    return TLinkNativeInputFits(used,{regionUnits,langUnits,whitelistUnits,coordUnits});
}
#endif
