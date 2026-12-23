#pragma once
#include "TLinkJSFileReadStorage.h"
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace TLinkHelperConfigRead {
enum class Error {None,Read,Limit,Allocation};
struct Result {std::size_t bytes=0;Error error=Error::None;};
// Preserve the preceding 4096-byte requests, cumulative EINTR allowance and
// max+1 detection byte. Only successfully produced bytes can be published.
template<class Read> Result Into(TLinkJSFileReadStorage::Buffer &storage,std::size_t limit,Read read){
    Result result;
    if(limit==std::numeric_limits<std::size_t>::max()){result.error=Error::Limit;return result;}
    unsigned interruptions=0;
    for(;;){
        const std::size_t room=limit+1-result.bytes,amount=room<4096?room:4096;
        uint8_t *destination=storage.destination(result.bytes,amount);
        if(!destination){result.error=Error::Allocation;return result;}
        const int64_t count=read(destination,amount);
        if(count<0){if(errno==EINTR&&++interruptions<=32)continue;result.error=Error::Read;return result;}
        if(!count)return result;
        if(static_cast<uint64_t>(count)>amount){result.error=Error::Read;return result;}
        result.bytes+=static_cast<std::size_t>(count);
        if(result.bytes>limit){result.error=Error::Limit;return result;}
    }
}
}
