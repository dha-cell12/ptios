#pragma once
#import <Foundation/Foundation.h>
#include <sys/stat.h>
#include "TLinkJSStorageStatCore.h"

namespace TLinkJSSDK { namespace Storage {
inline StatStamp statStamp(const struct stat &value) {
    StatStamp stamp;
    stamp.device=uint64_t(value.st_dev);stamp.inode=uint64_t(value.st_ino);
    stamp.size=value.st_size>=0?uint64_t(value.st_size):0;
    stamp.mtimeSec=int64_t(value.st_mtimespec.tv_sec);stamp.mtimeNs=int64_t(value.st_mtimespec.tv_nsec);
    stamp.ctimeSec=int64_t(value.st_ctimespec.tv_sec);stamp.ctimeNs=int64_t(value.st_ctimespec.tv_nsec);
    stamp.regular=S_ISREG(value.st_mode);stamp.singleLink=value.st_nlink==1;
    stamp.nonnegativeSize=value.st_size>=0;
    return stamp;
}
inline bool sameFileStat(const struct stat &a,const struct stat &b) { return sameStat(statStamp(a),statStamp(b)); }
inline NSDictionary *statValue(const struct stat &value) {
    const auto stamp=statStamp(value);if(!stamp.valid())return nil;
    const auto decimal=statSizeDecimal(stamp.size);
    NSString *size=[NSString stringWithUTF8String:decimal.c_str()];if(!size)return nil;
    return @{@"schema":@"storage_stat_v2",@"kind":@"file",@"sizeBytes":size,@"atomic":@NO,@"deviceQualified":@NO};
}
}}
