#pragma once
#include <cstdint>
#include <string>

namespace TLinkJSSDK { namespace Storage {
// Internal metadata only. Never serialize a stamp or a pathname to JS.
struct StatStamp {
    uint64_t device=0,inode=0,size=0;
    int64_t mtimeSec=0,mtimeNs=0,ctimeSec=0,ctimeNs=0;
    bool regular=false,singleLink=false,nonnegativeSize=false;
    bool valid() const {
        return regular&&singleLink&&nonnegativeSize&&inode!=0&&
            mtimeNs>=0&&mtimeNs<1000000000&&ctimeNs>=0&&ctimeNs<1000000000;
    }
};
inline bool sameStat(const StatStamp &a,const StatStamp &b) {
    return a.valid()&&b.valid()&&a.device==b.device&&a.inode==b.inode&&a.size==b.size&&
        a.mtimeSec==b.mtimeSec&&a.mtimeNs==b.mtimeNs&&a.ctimeSec==b.ctimeSec&&a.ctimeNs==b.ctimeNs;
}
inline std::string statSizeDecimal(uint64_t size) { return std::to_string(size); }
}}
