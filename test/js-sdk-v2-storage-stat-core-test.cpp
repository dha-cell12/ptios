#include "../shared/jsruntime/TLinkJSStorageStatCore.h"
#include <cassert>
#include <cstdio>
#include <limits>
namespace S=TLinkJSSDK::Storage;
int main(){
    S::StatStamp baseline;
    baseline.device=4;baseline.inode=9;baseline.size=3;baseline.mtimeSec=12;
    baseline.mtimeNs=34;baseline.ctimeSec=56;baseline.ctimeNs=78;
    baseline.regular=true;baseline.singleLink=true;baseline.nonnegativeSize=true;
    assert(S::sameStat(baseline,baseline));
    auto changed=baseline;changed.device++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.inode++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.size++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.mtimeSec++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.mtimeNs++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.ctimeSec++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.ctimeNs++;assert(!S::sameStat(baseline,changed));
    changed=baseline;changed.regular=false;assert(!S::sameStat(changed,changed));
    changed=baseline;changed.singleLink=false;assert(!S::sameStat(changed,changed));
    changed=baseline;changed.nonnegativeSize=false;assert(!S::sameStat(changed,changed));
    changed=baseline;changed.inode=0;assert(!S::sameStat(changed,changed));
    changed=baseline;changed.mtimeNs=-1;assert(!S::sameStat(changed,changed));
    changed=baseline;changed.ctimeNs=1000000000;assert(!S::sameStat(changed,changed));
    assert(S::statSizeDecimal(0)=="0");
    assert(S::statSizeDecimal(9007199254740993ULL)=="9007199254740993");
    assert(S::statSizeDecimal(std::numeric_limits<uint64_t>::max())=="18446744073709551615");
    puts("StorageStat exact internal metadata stamps and canonical uint64 decimal PASS");
}
