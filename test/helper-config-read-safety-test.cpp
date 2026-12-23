#include "../shared/TLinkHelperConfigRead.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>
namespace R=TLinkHelperConfigRead;
struct Trace {
    std::map<void *,size_t> live;unsigned allocations=0,failAt=0;bool throws=false;
    static void *resize(void *context,void *old,size_t size){
        auto &trace=*static_cast<Trace *>(context);++trace.allocations;
        if(trace.allocations==trace.failAt){if(trace.throws)throw std::runtime_error("allocation");return nullptr;}
        void *next=std::malloc(size);assert(next);std::memset(next,0xa5,size);
        if(old){const auto found=trace.live.find(old);assert(found!=trace.live.end());std::memcpy(next,old,std::min(found->second,size));
            std::memset(old,0xdd,found->second);std::free(old);trace.live.erase(found);}
        assert(trace.live.emplace(next,size).second);return next;
    }
    static void destroy(void *context,void *bytes){auto &trace=*static_cast<Trace *>(context);assert(trace.live.erase(bytes)==1);std::free(bytes);}
    TLinkPersistenceJSONStorage::Allocator allocator(){return {this,resize,destroy};}
};
struct Input {
    std::vector<uint8_t> bytes;size_t position=0,chunk=4096,calls=0;unsigned interrupts=0;int fault=0;
    std::vector<size_t> requests;
    int64_t read(uint8_t *out,size_t amount){
        assert(out&&amount>0&&amount<=4096);++calls;requests.push_back(amount);
        if(interrupts){--interrupts;errno=EINTR;return -1;}
        if(fault==1){errno=EIO;return -1;}if(fault==2)return (int64_t)amount+1;
        if(fault==3)throw std::runtime_error("read");
        const size_t count=std::min(std::min(amount,chunk),bytes.size()-position);
        if(count)std::memcpy(out,bytes.data()+position,count);
        position+=count;return (int64_t)count;
    }
};
// Independent preceding staging loop: same read requests and error precedence.
static R::Result preceding(Input &input,size_t limit,std::vector<uint8_t> &bytes){
    R::Result result;unsigned interruptions=0;uint8_t buffer[4096];
    for(;;){
        const size_t amount=std::min(limit+1-bytes.size(),sizeof(buffer));const int64_t count=input.read(buffer,amount);
        if(count<0){if(errno==EINTR&&++interruptions<=32)continue;result.error=R::Error::Read;break;}
        if(!count)break;
        if((uint64_t)count>amount){result.error=R::Error::Read;break;}
        bytes.insert(bytes.end(),buffer,buffer+(size_t)count);result.bytes=bytes.size();
        if(bytes.size()>limit){result.error=R::Error::Limit;break;}
    }
    return result;
}
int main(){
    for(unsigned n=0;n<100000;++n){
        const size_t limit=n%257,length=n%311;Input current;current.bytes.resize(length);
        for(size_t k=0;k<length;++k)current.bytes[k]=(uint8_t)(k*31+n);
        current.chunk=n%19+1;current.interrupts=n%41==0?33:n%4;current.fault=n%101==0?int(n%3+1):0;
        Input old=current;Trace trace;std::vector<uint8_t> expected;
        bool oldThrow=false,newThrow=false;R::Result before,result;
        try{before=preceding(old,limit,expected);}catch(const std::runtime_error &){oldThrow=true;}
        {
            TLinkJSFileReadStorage::Buffer storage(limit+1,trace.allocator());
            try{result=R::Into(storage,limit,[&](uint8_t *bytes,size_t count){return current.read(bytes,count);});}
            catch(const std::runtime_error &){newThrow=true;}
            assert(newThrow==oldThrow&&current.requests==old.requests&&current.position==old.position);
            if(!newThrow){
                assert(result.error==before.error&&result.bytes==before.bytes);
                if(result.error==R::Error::None){assert(storage.seal(result.bytes)&&storage.size()==expected.size());
                    if(!expected.empty())assert(std::memcmp(storage.data(),expected.data(),expected.size())==0);}
            }
            assert(storage.capacity()<=limit+1);
        }
        assert(trace.live.empty());
    }
    for(unsigned kind=0;kind<2;++kind)for(unsigned fault=1;fault<=4;++fault){
        Trace trace;trace.failAt=fault;trace.throws=kind!=0;Input input;input.bytes.assign(20000,42);
        {
            TLinkJSFileReadStorage::Buffer storage(32769,trace.allocator());bool threw=false;R::Result result;
            try{result=R::Into(storage,32768,[&](uint8_t *bytes,size_t count){return input.read(bytes,count);});}
            catch(const std::runtime_error &){threw=true;}
            if(trace.allocations>=fault){assert(kind?threw:result.error==R::Error::Allocation);}
        }
        assert(trace.live.empty());
    }
    for(size_t count:{size_t(0),size_t(4096),size_t(1024*1024),size_t(1024*1024+1)}){
        Trace trace;Input input;input.bytes.assign(count,73);
        {
            TLinkJSFileReadStorage::Buffer storage(1024*1024+1,trace.allocator());
            const auto result=R::Into(storage,1024*1024,[&](uint8_t *bytes,size_t amount){return input.read(bytes,amount);});
            assert(result.bytes==count&&result.error==(count>1024*1024?R::Error::Limit:R::Error::None));
            if(result.error==R::Error::None){assert(storage.seal(count));for(size_t n=0;n<count;++n)assert(storage.data()[n]==73);}
            assert(storage.capacity()<=1024*1024+1);
        }
        assert(trace.live.empty());
    }
    TLinkJSFileReadStorage::Buffer invalid(0);bool called=false;
    assert(R::Into(invalid,SIZE_MAX,[&](uint8_t *,size_t)->int64_t{called=true;return 0;}).error==R::Error::Limit&&!called);
    puts("Helper config direct reads passed: 100k preceding byte/request/EOF/EINTR/error oracles, poisoned moving storage, short/over-return/throwing reads, allocation refusal/unwind, exact 0/4-KiB/1-MiB/max+1 bounds and zero final blocks.");
}
