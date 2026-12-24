#pragma once
#include "TLinkBoundedSize.h"
#include "TLinkAXWireOutput.h"

namespace TLinkAXJSONOutput {
static const size_t MaxJSONBytes = ((TLinkAXWireOutput::MaxSuccessWireBytes - 5) / 4) * 3;
class Quota {
    size_t size_ = 0;
    bool exceeded_ = false;
public:
    bool append(size_t bytes) {
        return TLinkQuotaSizeAppend(size_,exceeded_,bytes,MaxJSONBytes);
    }
    size_t size() const { return size_; }
    bool exceeded() const { return exceeded_; }
};
}
