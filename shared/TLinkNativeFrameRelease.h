#ifndef TLINK_NATIVE_FRAME_RELEASE_H
#define TLINK_NATIVE_FRAME_RELEASE_H
#include <cstdint>
#include <string>
#include <memory>
struct TLinkNativeFrameReleaseRequest {
    uint32_t frameId=0;
    bool all=false,scoped=false;
    std::string sessionId,runId,runtime;
};
// D1 internal rollback: only the just-adopted frame, with a pre-created cleanup budget.
bool TLinkReleaseDescribeFrame(uint32_t frameId,const std::shared_ptr<const void> &snapshot);
#endif
