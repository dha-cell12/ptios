#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace TLinkJSSDK { namespace FileReadAt {
constexpr uint64_t MaxOffset=9007199254740991ULL;
constexpr size_t MaxCount=512*1024,Chunk=64*1024,MaxCalls=1024;
constexpr int64_t Interrupted=-2;
enum class Status {OK,Invalid,Cancelled,IOError,ContextChanged};
inline bool valid(uint64_t offset,size_t count){
    return offset<=MaxOffset&&count<=MaxCount&&uint64_t(count)<=MaxOffset-offset;
}
struct Result {
    Status status=Status::IOError;
    std::vector<uint8_t> bytes;
    uint64_t nextOffset=0;
    bool eof=false;
};
// Reader is positional and returns a positive short count, zero, Interrupted,
// or another negative error. Caller independently pins/rechecks metadata.
// Never publish partial bytes or mutate a sequential cursor on this boundary.
template<class Reader,class Stop>
Result readPositional(uint64_t offset,size_t count,uint64_t size,const Reader &reader,const Stop &stop){
    Result result;
    if(!valid(offset,count)){result.status=Status::Invalid;return result;}
    if(stop()){result.status=Status::Cancelled;return result;}
    const size_t expected=offset>=size?0:size_t(std::min<uint64_t>(count,size-offset));
    std::vector<uint8_t> bytes(expected);
    size_t produced=0,calls=0;
    while(produced<expected){
        if(stop()){result.status=Status::Cancelled;return result;}
        if(calls++>=MaxCalls){result.status=Status::IOError;return result;}
        const size_t amount=std::min(Chunk,expected-produced);
        const int64_t got=reader(bytes.data()+produced,amount,offset+produced);
        if(got==Interrupted)continue;
        if(got<0||uint64_t(got)>amount){result.status=Status::IOError;return result;}
        if(got==0){result.status=Status::ContextChanged;return result;}
        produced+=size_t(got);
    }
    if(stop()){result.status=Status::Cancelled;return result;}
    result.status=Status::OK;result.nextOffset=offset+produced;
    result.eof=result.nextOffset>=size;result.bytes=std::move(bytes);return result;
}
}}
