#ifndef TLINK_NATIVE_NUMBER_H
#define TLINK_NATIVE_NUMBER_H
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <locale.h>
#ifdef __APPLE__
#include <xlocale.h>
#endif
// One immutable C numeric locale per process; no per-call locale creation.
#ifdef _WIN32
inline _locale_t TLinkNativeNumberLocale(){static _locale_t value=_create_locale(LC_NUMERIC,"C");return value;}
#elif defined(__APPLE__)
inline locale_t TLinkNativeNumberLocale(){static locale_t value=newlocale(LC_NUMERIC_MASK,"C",nullptr);return value;}
#endif
inline bool TLinkNativeDecimal(char *out,size_t size,int precision,double value) {
#ifdef _WIN32
    const auto locale=TLinkNativeNumberLocale();
    if(!locale)return false;
    const int count=_snprintf_s_l(out,size,_TRUNCATE,"%.*f",locale,precision,value);
#elif defined(__APPLE__)
    const auto locale=TLinkNativeNumberLocale();
    if(!locale)return false;
    const int count=snprintf_l(out,size,locale,"%.*f",precision,value);
#else
    // Portable non-Apple test hosts: honor the usual C numeric locale. Production
    // Darwin and Windows test paths above use an explicit immutable locale.
    const int count=std::snprintf(out,size,"%.*f",precision,value);
#endif
    return count>0&&size_t(count)<size;
}
// Preserve the explicit-locale float/double parse used by typed touch/frame
// requests. Float narrowing happens before widening back to the return type.
inline double TLinkNativeReadDecimal(const char *text,bool narrow) {
#ifdef _WIN32
    const auto locale=TLinkNativeNumberLocale();if(!locale)return NAN;
    return narrow?double(_strtof_l(text,nullptr,locale)):_strtod_l(text,nullptr,locale);
#elif defined(__APPLE__)
    const auto locale=TLinkNativeNumberLocale();if(!locale)return NAN;
    return narrow?double(strtof_l(text,nullptr,locale)):strtod_l(text,nullptr,locale);
#else
    return narrow?double(std::strtof(text,nullptr)):std::strtod(text,nullptr);
#endif
}
inline double TLinkNativeDecimalRoundTrip(double value,int precision,bool narrow,size_t *encodedBytes=nullptr) {
    if(encodedBytes)*encodedBytes=0;
    if(!std::isfinite(value))return NAN;
    char text[384];if(!TLinkNativeDecimal(text,sizeof(text),precision,value))return NAN;
    if(encodedBytes)*encodedBytes=std::strlen(text);
    return TLinkNativeReadDecimal(text,narrow);
}
// %d has no grouping flag: its ASCII byte length can be calculated directly.
// Unsigned magnitude also handles INT_MIN without signed negation overflow.
inline size_t TLinkNativeIntegerBytes(int value) {
    uint32_t magnitude=value<0?0U-uint32_t(value):uint32_t(value);size_t bytes=value<0?2:1;
    while(magnitude>=10){magnitude/=10;++bytes;}return bytes;
}
#endif
