#include "../shared/TLinkHistoryElapsedProof.h"
#include "../shared/TLinkRunElapsed.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace TLinkHistoryElapsedProof;
int main(){
    Boot boot{};assert(parseBoot("00112233-4455-6677-8899-aabbccddeeff",36,boot));
    Boot other=boot;other[0]^=1;
    for(unsigned n=0;n<100000;++n){
        const std::string id="run-"+std::to_string(n);
        const uint64_t wall=UINT64_C(1730000000000)+n,mono=(uint64_t)n*31,now=mono+n;
        Wire wire{};assert(encode(wire,boot,id.c_str(),wall,mono,n,123+n));
        uint64_t out=UINT64_MAX;
        assert(duration(wire.data(),wire.size(),boot,id.c_str(),wall,now,n,123+n,out)&&out==n);
        assert(get(wire.data()+24)==wall&&get(wire.data()+32)==mono);
        Wire broken=wire;broken[n%Bytes]^=1;out=987;
        assert(!duration(broken.data(),broken.size(),boot,id.c_str(),wall,now,n,123+n,out)&&out==987);
        assert(!duration(wire.data(),wire.size(),other,id.c_str(),wall,now,n,123+n,out));
        assert(!duration(wire.data(),wire.size(),boot,id.c_str(),wall+1,now,n,123+n,out));
        assert(!duration(wire.data(),wire.size(),boot,"different",wall,now,n,123+n,out));
        assert(!duration(wire.data(),wire.size(),boot,id.c_str(),wall,now,n+1,123+n,out));
        assert(!duration(wire.data(),wire.size(),boot,id.c_str(),wall,now,n,124+n,out));
        assert(!duration(wire.data(),wire.size()-1,boot,id.c_str(),wall,now,n,123+n,out));
        assert(!duration(wire.data(),wire.size()+1,boot,id.c_str(),wall,now,n,123+n,out));
        assert(!duration(wire.data(),wire.size(),boot,id.c_str(),wall,UINT64_MAX,n,123+n,out));
        if(mono)assert(!duration(wire.data(),wire.size(),boot,id.c_str(),wall,mono-1,n,123+n,out));
        TLinkRunElapsed<2> local;assert(local.remember("scope",id.c_str(),wall,mono));
        assert(local.lookup("scope",id.c_str(),wall,now,out)&&out==n);
        out=987;assert(!local.lookup("elsewhere",id.c_str(),wall,now,out)&&out==987);
        assert(!local.lookup("scope",id.c_str(),wall+1,now,out));
        local.forget("scope",id.c_str());assert(!local.lookup("scope",id.c_str(),wall,now,out));
    }
    Wire wire{},untouched{};untouched.fill(42);wire=untouched;
    for(const char *id:{"",".","..","../x","x/y","x\\y","x;y","\xc3\xa9"})assert(!encode(wire,boot,id,1,2,3,4)&&wire==untouched);
    const std::string maximum(96,'a'),oversize(97,'a');
    assert(encode(wire,boot,maximum.c_str(),0,0,0,0));
    uint64_t out=999;assert(duration(wire.data(),Bytes,boot,maximum.c_str(),0,UINT64_MAX-1,0,0,out)&&out==UINT64_MAX-1);
    assert(!encode(wire,boot,oversize.c_str(),0,0,0,0));
    assert(!encode(wire,Boot{},"run",0,0,0,0));assert(!encode(wire,boot,"run",0,UINT64_MAX,0,0));
    assert(!parseBoot("00000000-0000-0000-0000-000000000000",36,other));
    assert(!parseBoot("00112233_4455-6677-8899-aabbccddeeff",36,other));
    assert(!parseBoot("00112233-4455-6677-8899-aabbccddeezz",36,other));
    assert(!parseBoot(nullptr,36,other));assert(!duration(nullptr,Bytes,boot,"run",0,0,0,0,out));
    puts("History elapsed proof passed: 100k fixed-wire/identity/boot/inode/wall/clock/corruption oracles, canonical ID/padding/length, UINT64 bounds and local lookup precedence.");
}
