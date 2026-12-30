#pragma once
#include "TLinkJSContract.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace TLinkJSSDK { namespace Storage {
// Metadata-only result; neither source bytes nor a descriptor/name escapes.
constexpr size_t DigestBytes=32,DigestChunkBytes=8192,MaxDigestReadCalls=1024;
constexpr unsigned MaxDigestInterrupts=16;
enum class DigestCode {OK,Stopped,ContextChanged,OutputLimit,BackendUnavailable};
enum class DigestReadKind {Data,End,Interrupted,Error};
struct DigestRead {
    DigestReadKind kind=DigestReadKind::Error;
    size_t count=0;
};
struct DigestResult {
    DigestCode code=DigestCode::BackendUnavailable;
    std::array<uint8_t,DigestBytes> digest{};
};
inline std::string digestHex(const std::array<uint8_t,DigestBytes> &bytes) {
    constexpr char digits[]="0123456789abcdef";
    std::string out(DigestBytes*2,'0');
    for(size_t i=0;i<bytes.size();++i){
        out[2*i]=digits[bytes[i]>>4];out[2*i+1]=digits[bytes[i]&15];
    }
    return out;
}
// Read is positional; hash has begin/update/finish; check revalidates the
// owning context and exact descriptor+named stamp. No callback may escape.
template<class Reader,class Hasher,class Check>
DigestResult boundedDigest(uint64_t expected,Reader read,Hasher &hash,Check check){
    if(expected>MaxTransferBytes)return {DigestCode::OutputLimit,{}};
    if(!check())return {DigestCode::Stopped,{}};
    if(!hash.begin())return {DigestCode::BackendUnavailable,{}};
    std::array<uint8_t,DigestChunkBytes> buffer{};
    uint64_t offset=0;
    unsigned interrupted=0;
    size_t calls=0;
    while(offset<expected){
        if(!check())return {DigestCode::Stopped,{}};
        if(calls++>=MaxDigestReadCalls)return {DigestCode::BackendUnavailable,{}};
        const size_t want=static_cast<size_t>(std::min<uint64_t>(buffer.size(),expected-offset));
        const DigestRead part=read(offset,buffer.data(),want);
        if(part.kind==DigestReadKind::Interrupted&&part.count==0){
            if(++interrupted>MaxDigestInterrupts)return {DigestCode::BackendUnavailable,{}};
            continue;
        }
        if(!check())return {DigestCode::Stopped,{}};
        if(part.kind==DigestReadKind::End&&part.count==0)return {DigestCode::ContextChanged,{}};
        if(part.kind!=DigestReadKind::Data||!part.count||part.count>want)return {DigestCode::BackendUnavailable,{}};
        if(!hash.update(buffer.data(),part.count))return {DigestCode::BackendUnavailable,{}};
        offset+=part.count;
    }
    // Exact EOF: a growing file must not hash only its earlier prefix.
    for(;;){
        if(!check())return {DigestCode::Stopped,{}};
        if(calls++>=MaxDigestReadCalls)return {DigestCode::BackendUnavailable,{}};
        const DigestRead tail=read(offset,buffer.data(),1);
        if(tail.kind==DigestReadKind::Interrupted&&tail.count==0){
            if(++interrupted>MaxDigestInterrupts)return {DigestCode::BackendUnavailable,{}};
            continue;
        }
        if(!check())return {DigestCode::Stopped,{}};
        if(tail.kind==DigestReadKind::Data&&tail.count==1)return {DigestCode::ContextChanged,{}};
        if(tail.kind!=DigestReadKind::End||tail.count!=0)return {DigestCode::BackendUnavailable,{}};
        break;
    }
    DigestResult out;
    if(!hash.finish(out.digest))return {DigestCode::BackendUnavailable,{}};
    if(!check())return {DigestCode::Stopped,{}};
    out.code=DigestCode::OK;return out;
}
}}
