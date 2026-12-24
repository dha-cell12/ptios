#pragma once
#include "TLinkBoundedSize.h"
#include <cstddef>

class TLinkPersistenceJSONQuota {
    std::size_t limit_=0,bytes_=0;
    bool failed_=false;
public:
    explicit TLinkPersistenceJSONQuota(std::size_t limit=0):limit_(limit){}
    bool append(std::size_t bytes){
        return TLinkQuotaSizeAppend(bytes_,failed_,bytes,limit_);
    }
    void fail(){failed_=true;}
    std::size_t size()const{return bytes_;}
    bool failed()const{return failed_;}
};
