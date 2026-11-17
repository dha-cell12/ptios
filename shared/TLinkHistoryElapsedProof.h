#ifndef TLINK_HISTORY_ELAPSED_PROOF_H
#define TLINK_HISTORY_ELAPSED_PROOF_H
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

// Optional elapsed-time evidence, never history/index authority. No native struct ABI on disk.
namespace TLinkHistoryElapsedProof {
using Boot = std::array<uint8_t,16>;
constexpr size_t IDLimit=96, Bytes=161;
using Wire = std::array<uint8_t,Bytes>;
inline bool bootValid(const Boot &boot){uint8_t any=0;for(auto b:boot)any|=b;return any!=0;}
inline size_t idLength(const char *id){
    if(!id)return 0;
    for(size_t n=0;n<=IDLimit;++n){
        const unsigned char c=(unsigned char)id[n];
        if(!c)return n && std::strcmp(id,".") && std::strcmp(id,"..") ? n : 0;
        if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'))return 0;
    }
    return 0;
}
inline void put(uint8_t *out,uint64_t value){for(unsigned n=0;n<8;++n)out[n]=(uint8_t)(value>>(56-8*n));}
inline uint64_t get(const uint8_t *in){uint64_t value=0;for(unsigned n=0;n<8;++n)value=(value<<8)|in[n];return value;}
// Detect accidental corruption; this is not authentication or history authority.
inline uint64_t checksum(const uint8_t *in){uint64_t value=UINT64_C(14695981039346656037);for(size_t n=0;n<153;++n)value=(value^in[n])*UINT64_C(1099511628211);return value;}
inline bool encode(Wire &out,const Boot &boot,const char *id,uint64_t wall,uint64_t mono,uint64_t device,uint64_t inode){
    const size_t count=idLength(id);
    if(!count||!bootValid(boot)||mono==UINT64_MAX)return false;
    Wire next{};
    const uint8_t magic[8]={'T','L','E','L','A','P',1,0};
    std::memcpy(next.data(),magic,8);put(next.data()+8,device);put(next.data()+16,inode);
    put(next.data()+24,wall);put(next.data()+32,mono);std::memcpy(next.data()+40,boot.data(),boot.size());
    next[56]=(uint8_t)count;std::memcpy(next.data()+57,id,count);put(next.data()+153,checksum(next.data()));out=next;return true;
}
inline bool duration(const uint8_t *data,size_t length,const Boot &boot,const char *id,uint64_t wall,
                     uint64_t now,uint64_t device,uint64_t inode,uint64_t &out){
    if(!data||length!=Bytes||now==UINT64_MAX)return false;
    const uint64_t start=get(data+32);Wire expected{};
    if(now<start||!encode(expected,boot,id,wall,start,device,inode)||std::memcmp(expected.data(),data,Bytes))return false;
    out=now-start;return true;
}
inline bool parseBoot(const char *text,size_t count,Boot &out){
    if(!text||count!=36)return false;
    Boot next{};unsigned digits=0;
    for(size_t n=0;n<count;++n){
        if(n==8||n==13||n==18||n==23){if(text[n]!='-')return false;continue;}
        const unsigned char c=(unsigned char)text[n];unsigned value;
        if(c>='0'&&c<='9')value=c-'0';else if(c>='a'&&c<='f')value=c-'a'+10;
        else if(c>='A'&&c<='F')value=c-'A'+10;else return false;
        next[digits/2]=(uint8_t)((next[digits/2]<<4)|value);++digits;
    }
    if(!bootValid(next))return false;
    out=next;return true;
}
}
#endif
