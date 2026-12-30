#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <utility>
#include <vector>
// Model the historical FileHandle extraction fixture's actual 3-argument
// POSIX interception macro before both declaration and calls. A namespaced
// generic read() name still expands; the positional primitive must not.
#define read(fd,bytes,count) TLinkUnexpectedPositionalReadMacro(fd,bytes,count)
#include "../shared/jsruntime/TLinkJSFileReadAtCore.h"
#ifndef read
#error The legacy read macro must remain active for this regression.
#endif
namespace R=TLinkJSSDK::FileReadAt;
int main(){
    const auto ready=[]{return false;};
    size_t calls=0;uint64_t next=0;bool interrupted=false;
    auto reader=[&](uint8_t *out,size_t count,uint64_t at)->int64_t{
        ++calls;assert(at==next&&count<=R::Chunk);
        if(!interrupted){interrupted=true;return R::Interrupted;}
        const size_t n=std::min<size_t>(count,4093);
        for(size_t i=0;i<n;++i)out[i]=uint8_t((at+i)%251);
        next+=n;return int64_t(n);
    };
    next=13;
    auto result=R::readPositional(13,R::MaxCount,R::MaxCount+17,reader,ready);
    assert(result.status==R::Status::OK&&result.bytes.size()==R::MaxCount&&!result.eof&&result.nextOffset==13+R::MaxCount);
    for(size_t i=0;i<result.bytes.size();++i)assert(result.bytes[i]==uint8_t((13+i)%251));
    assert(calls>8);
    next=90;result=R::readPositional(90,100,100,reader,ready);
    assert(result.status==R::Status::OK&&result.bytes.size()==10&&result.eof&&result.nextOffset==100);
    const size_t previous=calls;
    result=R::readPositional(100,1,100,reader,ready);
    assert(result.status==R::Status::OK&&result.bytes.empty()&&result.eof&&result.nextOffset==100&&calls==previous);
    result=R::readPositional(110,7,100,reader,ready);
    assert(result.status==R::Status::OK&&result.bytes.empty()&&result.eof&&result.nextOffset==110&&calls==previous);
    result=R::readPositional(17,0,100,reader,ready);
    assert(result.status==R::Status::OK&&result.bytes.empty()&&!result.eof&&result.nextOffset==17&&calls==previous);
    result=R::readPositional(R::MaxOffset,0,1,reader,ready);
    assert(result.status==R::Status::OK&&result.eof&&result.nextOffset==R::MaxOffset);
    assert(R::readPositional(R::MaxOffset,1,R::MaxOffset+2,reader,ready).status==R::Status::Invalid);
    assert(R::readPositional(R::MaxOffset+1,0,1,reader,ready).status==R::Status::Invalid);
    assert(R::readPositional(0,R::MaxCount+1,1,reader,ready).status==R::Status::Invalid);
    unsigned step=0;
    const auto shortThenZero=[&](uint8_t *out,size_t,uint64_t)->int64_t{
        if(step++==0){out[0]=7;return 1;}return 0;
    };
    result=R::readPositional(0,5,5,shortThenZero,ready);
    assert(result.status==R::Status::ContextChanged&&result.bytes.empty());
    auto bad=[](uint8_t *,size_t size,uint64_t)->int64_t{return int64_t(size)+1;};
    result=R::readPositional(0,1,1,bad,ready);assert(result.status==R::Status::IOError&&result.bytes.empty());
    size_t interrupts=0;auto forever=[&](uint8_t *,size_t,uint64_t)->int64_t{++interrupts;return R::Interrupted;};
    result=R::readPositional(0,3,3,forever,ready);
    assert(result.status==R::Status::IOError&&result.bytes.empty()&&interrupts==R::MaxCalls);
    unsigned checks=0;
    auto stop=[&]{return ++checks>=3;};
    auto one=[](uint8_t *out,size_t,uint64_t)->int64_t{out[0]=7;return 1;};
    result=R::readPositional(0,1,1,one,stop);
    assert(result.status==R::Status::Cancelled&&result.bytes.empty());
    puts("SDK v2 positional read: exact range, cursor-independent offsets, bounded short/EINTR, EOF/overflow/stop refusal, legacy read macro isolation.");
}

#undef read
