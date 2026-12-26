#include "../shared/jsruntime/TLinkJSStorageCore.h"
#include <cassert>
#include <cstdio>
using namespace TLinkJSSDK;
using namespace TLinkJSSDK::Storage;
int main(){
    assert(createOperation(Operation::StorageWriteText)&&createOperation(Operation::StorageWriteJSON));
    assert(!createOperation(Operation::StorageRemove)&&!createOperation(Operation::StorageOpen)&&!createOperation(Operation::StorageReadJSON));
    for(bool committed:{false,true}){
        CreatePublicationFence fence;assert(!fence.mayHavePublished()&&!fence.created());
        assert(fence.begin()&&fence.mayHavePublished()&&!fence.begin());
        if(committed){fence.committed();assert(fence.created()&&fence.mayHavePublished());fence.provedNoPublication();assert(fence.created());}
        else{fence.provedNoPublication();assert(!fence.mayHavePublished()&&!fence.created());fence.committed();assert(!fence.created());}
        assert(!fence.begin());
    }
    CreatePublicationFence unknown;assert(unknown.begin()&&unknown.mayHavePublished()&&!unknown.created()&&!unknown.begin());
    assert(uncertainAfterInvocation(true,false)&&!uncertainAfterInvocation(false,false)&&!uncertainAfterInvocation(true,true));
    CreateRunQuota quota,another;
    for(unsigned i=0;i<MaxCreateAttempts;++i)assert(quota.reserve());
    assert(!quota.reserve()&&quota.attempts()==MaxCreateAttempts&&another.reserve()&&another.attempts()==1);
    {Admission a,b,c,d,e;assert(a&&b&&c&&d&&!e);}assert(!pending());
    puts("SDK v2 create-only publication fence, no retry, operation allowlist and admission C++ fixtures PASS; Darwin writer not executed.");
}
