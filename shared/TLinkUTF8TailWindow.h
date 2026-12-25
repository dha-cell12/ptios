#ifndef TLINK_UTF8_TAIL_WINDOW_H
#define TLINK_UTF8_TAIL_WINDOW_H
#include <cstddef>
#include <cstdint>
// Align only the left edge of a truncated byte window. The caller must still
// strictly decode the entire suffix; this does not validate or repair UTF-8.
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
}
#endif
