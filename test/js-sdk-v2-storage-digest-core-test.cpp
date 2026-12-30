#include "../shared/jsruntime/TLinkJSStorageDigestCore.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstring>

namespace S=TLinkJSSDK::Storage;
// Controlled consumer for portable stream semantics, not a SHA implementation.
// The actual CommonCrypto digest vectors are covered by the Apple fixture.
struct Hash {
    bool failBegin=false,failUpdate=false,failFinish=false;
    unsigned starts=0,updates=0,finishes=0;
    std::vector<uint8_t> seen;
    bool begin(){++starts;return !failBegin;}
    bool update(const uint8_t *p,size_t n){++updates;if(failUpdate)return false;seen.insert(seen.end(),p,p+n);return true;}
    bool finish(std::array<uint8_t,S::DigestBytes> &out){++finishes;out.fill(0xab);return !failFinish;}
};
struct Rig {
    std::vector<uint8_t> input;
    Hash hash;
    unsigned interrupts=0,calls=0,checks=0,cancelAt=0;
    size_t shortRead=0;
    bool badCount=false,ioError=false;
    S::DigestResult run(uint64_t expected){
        return S::boundedDigest(expected,[&](uint64_t offset,uint8_t *out,size_t count)->S::DigestRead{
            ++calls;assert(count&&count<=S::DigestChunkBytes);
            if(ioError)return {S::DigestReadKind::Error,0};
            if(interrupts){--interrupts;return {S::DigestReadKind::Interrupted,0};}
            if(badCount)return {S::DigestReadKind::Data,count+1};
            if(offset>=input.size())return {S::DigestReadKind::End,0};
            const size_t used=static_cast<size_t>(offset);
            const size_t n=std::min(count,input.size()-used);
            const size_t amount=shortRead?std::min(n,shortRead):n;
            std::memcpy(out,input.data()+used,amount);
            return {S::DigestReadKind::Data,amount};
        },hash,[&]{++checks;return !cancelAt||checks<cancelAt;});
    }
};
static void failure(const S::DigestResult &result,S::DigestCode code){
    assert(result.code==code);
    for(uint8_t b:result.digest)assert(b==0);
}
int main(){
    {Rig r;const auto result=r.run(0);assert(result.code==S::DigestCode::OK&&r.calls==1&&r.hash.starts==1&&
        !r.hash.updates&&r.hash.finishes==1&&r.hash.seen.empty());}
    {Rig r;r.input={0,0xff,0x80};const auto result=r.run(3);assert(result.code==S::DigestCode::OK&&r.calls==2&&r.hash.seen==r.input);
        assert(S::digestHex(result.digest)==std::string("abababababababababababababababababababababababababababababababab"));}
    {Rig r;r.input.resize(S::DigestChunkBytes+1,0x61);assert(r.run(r.input.size()).code==S::DigestCode::OK&&r.calls==3&&r.hash.updates==2&&r.hash.seen==r.input);}
    {Rig r;r.input.resize(TLinkJSSDK::MaxTransferBytes,0x7f);assert(r.run(r.input.size()).code==S::DigestCode::OK&&r.calls==65&&r.hash.updates==64&&r.hash.seen==r.input);}
    {Rig r;failure(r.run(TLinkJSSDK::MaxTransferBytes+1),S::DigestCode::OutputLimit);assert(!r.calls&&!r.hash.starts);}
    {Rig r;r.input={1,2,3,4};r.shortRead=1;r.interrupts=S::MaxDigestInterrupts;
        assert(r.run(4).code==S::DigestCode::OK&&r.hash.seen==r.input&&r.calls==S::MaxDigestInterrupts+5);}
    {Rig r;r.input={1};r.interrupts=S::MaxDigestInterrupts+1;failure(r.run(1),S::DigestCode::BackendUnavailable);assert(!r.hash.finishes);}
    {Rig r;r.input={1,2};failure(r.run(3),S::DigestCode::ContextChanged);assert(!r.hash.finishes);}
    {Rig r;r.input={1,2,3};failure(r.run(2),S::DigestCode::ContextChanged);assert(!r.hash.finishes);}
    {Rig r;r.input={1};r.badCount=true;failure(r.run(1),S::DigestCode::BackendUnavailable);}
    {Rig r;r.input={1};r.ioError=true;failure(r.run(1),S::DigestCode::BackendUnavailable);}
    {Rig r;r.input.resize(S::MaxDigestReadCalls+1,1);r.shortRead=1;failure(r.run(r.input.size()),S::DigestCode::BackendUnavailable);assert(r.calls==S::MaxDigestReadCalls);}
    for(unsigned cancelAt:{1u,2u,3u,4u,5u,6u}){
        Rig r;r.input={1};r.cancelAt=cancelAt;failure(r.run(1),S::DigestCode::Stopped);
    }
    {Rig r;r.input={1};r.hash.failBegin=true;failure(r.run(1),S::DigestCode::BackendUnavailable);assert(!r.calls);}
    {Rig r;r.input={1};r.hash.failUpdate=true;failure(r.run(1),S::DigestCode::BackendUnavailable);}
    {Rig r;r.input={1};r.hash.failFinish=true;failure(r.run(1),S::DigestCode::BackendUnavailable);}
    std::array<uint8_t,S::DigestBytes> hex{};for(size_t i=0;i<hex.size();++i)hex[i]=static_cast<uint8_t>(i);
    assert(S::digestHex(hex)=="000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    puts("Storage SHA256 bounded positional stream, exact EOF, interruption/short-read/stop and lowercase hex PASS (digest consumer fixture).");
}
