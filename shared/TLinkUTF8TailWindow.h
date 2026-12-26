#ifndef TLINK_UTF8_TAIL_WINDOW_H
#define TLINK_UTF8_TAIL_WINDOW_H
#include <cstddef>
#include <cstdint>
// Align only the left edge of a truncated byte window, then validate the
// complete suffix separately before Foundation decoding. Neither step repairs
// bytes or needs a lookbehind, allocation, or IO.
namespace TLinkUTF8TailWindow {
struct Range {bool valid;size_t offset,length;};
inline bool continuation(uint8_t byte){return (byte&0xc0)==0x80;}
inline Range align(const uint8_t *bytes,size_t length,bool truncated){
    if(!bytes&&length)return {false,0,0};
    size_t skip=0;
    if(truncated){
        while(skip<length&&skip<3&&continuation(bytes[skip]))++skip;
        if(skip<length&&continuation(bytes[skip]))return {false,0,0};
    }
    return {true,skip,length-skip};
}
// Strict UTF-8 scalar grammar. Check the byte buffer itself rather than
// relying on platform decoder behavior for malformed sequences. A legitimate
// U+FEFF/BOM, U+FFFD, NUL or other valid scalar remains valid.
inline bool validUTF8(const uint8_t *bytes,size_t length){
    if(!bytes&&length)return false;
    for(size_t i=0;i<length;){
        const uint8_t first=bytes[i++];
        if(first<0x80)continue;
        size_t more=0;
        if(first>=0xc2&&first<=0xdf)more=1;
        else if(first>=0xe0&&first<=0xef)more=2;
        else if(first>=0xf0&&first<=0xf4)more=3;
        else return false;
        if(more>length-i)return false;
        const uint8_t second=bytes[i];
        if(!continuation(second))return false;
        // Exclude overlong encodings, UTF-16 surrogates and > U+10FFFF.
        if((first==0xe0&&second<0xa0)||(first==0xed&&second>=0xa0)||
           (first==0xf0&&second<0x90)||(first==0xf4&&second>0x8f))return false;
        for(size_t j=1;j<more;++j)if(!continuation(bytes[i+j]))return false;
        i+=more;
    }
    return true;
}
}
#endif
