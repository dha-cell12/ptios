#include "../shared/jsruntime/TLinkJSStorageCore.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Storage;
int main(){
    HandleSlots run,other;std::vector<uint64_t> tokens;
    for(size_t i=0;i<MaxOpenFiles;++i){uint64_t t=0;assert(run.reserve(t)==i&&t==i+1&&run.find(t)==i);tokens.push_back(t);}
    uint64_t none=7;assert(run.reserve(none)==HandleSlots::Invalid&&none==0);
    run.retire(4);assert(run.issued(tokens[4])&&run.find(tokens[4])==HandleSlots::Invalid);
    uint64_t fresh=0;assert(run.reserve(fresh)==4&&fresh==MaxOpenFiles+1&&fresh!=tokens[4]);
    assert(other.find(fresh)==HandleSlots::Invalid&&!other.issued(fresh));
    for(size_t i=0;i<100000;++i){const size_t slot=i%MaxOpenFiles;run.retire(slot);uint64_t next=0;assert(run.reserve(next)==slot&&next>fresh);fresh=next;}
    for(size_t i=0;i<MaxOpenFiles;++i)run.retire(i);
    assert(run.find(fresh)==HandleSlots::Invalid&&run.issued(fresh));
    {Admission a,b,c,d,e;assert(a&&b&&c&&d&&!e&&pending()==4);}assert(!pending());
    puts("SDK v2 owned FileHandle slots/caps/nonreuse/shared admission fixtures PASS.");
}
