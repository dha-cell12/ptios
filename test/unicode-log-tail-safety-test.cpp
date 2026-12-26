#include "../shared/TLinkUTF8TailWindow.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>
// Independent code-point UTF-8 oracle. Production validates the aligned
// byte suffix separately, then uses Foundation for text conversion.
static bool strict(const uint8_t *p,size_t n){
    for(size_t i=0;i<n;){const uint8_t a=p[i++];if(a<0x80)continue;
        unsigned need;uint32_t value,minimum;
        if(a>=0xc2&&a<=0xdf){need=1;value=a&31;minimum=0x80;}
        else if(a>=0xe0&&a<=0xef){need=2;value=a&15;minimum=0x800;}
        else if(a>=0xf0&&a<=0xf4){need=3;value=a&7;minimum=0x10000;}
        else return false;
        if(need>n-i)return false;
        for(unsigned j=0;j<need;++j){const auto b=p[i++];if(b<0x80||b>0xbf)return false;value=(value<<6)|(b&63);}
        if(value<minimum||value>0x10ffff||(value>=0xd800&&value<=0xdfff))return false;
    }
    return true;
}
static bool accepted(const std::vector<uint8_t> &bytes,bool truncated){
    const auto r=TLinkUTF8TailWindow::align(bytes.data(),bytes.size(),truncated);
    if(!r.valid)return false;
    const uint8_t *suffix=r.length?bytes.data()+r.offset:nullptr;
    const bool actual=TLinkUTF8TailWindow::validUTF8(suffix,r.length);
    assert(actual==strict(suffix,r.length));
    return actual;
}
static std::vector<uint8_t> utf8(uint32_t cp){
    if(cp<0x80)return {uint8_t(cp)};
    if(cp<0x800)return {uint8_t(0xc0|(cp>>6)),uint8_t(0x80|(cp&63))};
    if(cp<0x10000)return {uint8_t(0xe0|(cp>>12)),uint8_t(0x80|((cp>>6)&63)),uint8_t(0x80|(cp&63))};
    return {uint8_t(0xf0|(cp>>18)),uint8_t(0x80|((cp>>12)&63)),uint8_t(0x80|((cp>>6)&63)),uint8_t(0x80|(cp&63))};
}
int main(){
    using namespace TLinkUTF8TailWindow;
    assert(align(nullptr,0,true).valid&&!align(nullptr,1,true).valid);
    assert(validUTF8(nullptr,0)&&!validUTF8(nullptr,1));
    const uint8_t ascii='a';assert(align(&ascii,SIZE_MAX,true).length==SIZE_MAX);
    for(size_t n=0;n<=5;++n){std::vector<uint8_t> bytes(n,0x80);bytes.push_back('x');
        const auto cut=align(bytes.data(),bytes.size(),true),whole=align(bytes.data(),bytes.size(),false);
        assert(cut.valid==(n<=3));if(cut.valid)assert(cut.offset==n&&cut.length==1);
        assert(whole.valid&&whole.offset==0);assert(accepted(bytes,false)==(n==0));
    }
    for(size_t n=1;n<=3;++n){std::vector<uint8_t> bytes(n,0xbf);const auto r=align(bytes.data(),n,true);assert(r.valid&&r.offset==n&&!r.length);}
    const std::string marker=u8"Lỗi thử nghiệm 🚦";
    for(size_t offset=0;offset<=3;++offset){std::string file=u8"ế";
        file.append(262144+offset-file.size()-marker.size(),'x');file+=marker;
        const auto bytes=reinterpret_cast<const uint8_t *>(file.data());
        const auto r=align(bytes+offset,262144,offset>0);assert(r.valid&&strict(bytes+offset+r.offset,r.length));
        assert(validUTF8(bytes+offset+r.offset,r.length));
        assert(r.offset==(offset==1?2U:offset==2?1U:0U));
        assert(std::string(reinterpret_cast<const char *>(bytes+offset+r.offset),r.length).find(marker)!=std::string::npos);
    }
    for(const auto &bytes:std::vector<std::vector<uint8_t>>{{0xc0,0xaf},{0xed,0xa0,0x80},{0xf4,0x90,0x80,0x80},{0xff,'x'},{'x',0x80,'y'},{0xe1,0xba},{0xf0,0x9f,0x9a}}){
        assert(!accepted(bytes,false)&&!accepted(bytes,true));
    }
    // Exact edge cases: all overlong classes, surrogate endpoints, > U+10FFFF,
    // missing/incorrect continuation bytes, and legitimate FEFF/FFFD/NUL.
    for(const auto &bytes:std::vector<std::vector<uint8_t>>{
        {0},{0x7f},{0xc2,0x80},{0xdf,0xbf},{0xe0,0xa0,0x80},{0xed,0x9f,0xbf},
        {0xee,0x80,0x80},{0xef,0xbb,0xbf},{0xef,0xbf,0xbd},{0xef,0xbf,0xbf},
        {0xf0,0x90,0x80,0x80},{0xf4,0x8f,0xbf,0xbf},{'x',0,'y'}}){
        assert(validUTF8(bytes.data(),bytes.size())&&strict(bytes.data(),bytes.size()));
    }
    for(const auto &bytes:std::vector<std::vector<uint8_t>>{
        {0x80},{0xbf},{0xc0,0x80},{0xc1,0xbf},{0xc2},{0xc2,'x'},{0xe0,0x9f,0xbf},
        {0xed,0xa0,0x80},{0xed,0xbf,0xbf},{0xe1,0x80},{0xe1,0x80,'x'},
        {0xf0,0x8f,0xbf,0xbf},{0xf4,0x90,0x80,0x80},{0xf5,0x80,0x80,0x80},
        {0xf0,0x90,0x80},{0xff},{'x',0x80,'y'},{0xef,0xbb},{0xef,0xbf}}){
        assert(!validUTF8(bytes.data(),bytes.size())&&!strict(bytes.data(),bytes.size()));
    }
    std::mt19937 random(731);
    for(unsigned n=0;n<100000;++n){uint32_t cp=0x80+random()%(0x110000-0x80);if(cp>=0xd800&&cp<=0xdfff)cp=0x1f6a6;
        const auto scalar=utf8(cp);std::vector<uint8_t> bytes=scalar;
        bytes.insert(bytes.end(),marker.begin(),marker.end());
        for(size_t cut=0;cut<=scalar.size();++cut){const auto r=align(bytes.data()+cut,bytes.size()-cut,cut>0);
            assert(r.valid&&r.offset==(cut&&cut<scalar.size()?scalar.size()-cut:0));
            assert(strict(bytes.data()+cut+r.offset,r.length));
            assert(validUTF8(bytes.data()+cut+r.offset,r.length));
            assert(validUTF8(bytes.data()+cut,bytes.size()-cut)==(!cut||cut==scalar.size()));
            assert(r.offset<=3&&r.length==bytes.size()-cut-r.offset);
        }
    }
    for(unsigned n=0;n<100000;++n){
        std::vector<uint8_t> bytes(random()%25);
        for(auto &byte:bytes)byte=uint8_t(random());
        assert(validUTF8(bytes.data(),bytes.size())==strict(bytes.data(),bytes.size()));
        (void)accepted(bytes,true);(void)accepted(bytes,false);
    }
    puts("L1 portable passed: 100k scalar/cut plus 100k arbitrary-byte strict UTF-8 oracles, 262144+0/1/2/3 Vietnamese/emoji marker windows, at most three leading continuation bytes only for truncated windows, BOM/U+FFFD validity, no overflow/null reads and strict suffix fault corpus. Foundation/file IO not run here.");
}
