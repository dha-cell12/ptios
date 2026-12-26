#pragma once
#include <cstdint>
#include <cstddef>

// This registry describes contracts only. Native admission, authorization,
// ownership, deadlines and availability stay with each provider.
namespace TLinkJSSDK {
constexpr unsigned ContractVersion = 2;
constexpr size_t MaxTransferBytes = 512 * 1024;
constexpr size_t MaxOpenFiles = 32;
constexpr uint32_t MaxTouchDurationMs = 60000;
constexpr uint32_t MaxWaitDurationMs = 300000;
enum class Operation : uint16_t {
#define TLINK_JS_OP(id, symbol, name, capability, profile, permission, owner, deadline, arguments, value) symbol = id,
#include "TLinkJSContract.def"
#undef TLINK_JS_OP
};
struct OperationContract {
    Operation operation;
    const char *name, *capability, *profile, *permission, *owner;
    uint32_t deadlineMs;
    const char *arguments, *value;
};
inline const OperationContract *Contracts(size_t &count) {
    static const OperationContract contracts[] = {
#define TLINK_JS_OP(id, symbol, name, capability, profile, permission, owner, deadline, arguments, value) \
        {Operation::symbol, name, capability, profile, permission, owner, deadline, arguments, value},
#include "TLinkJSContract.def"
#undef TLINK_JS_OP
    };
    count = sizeof(contracts) / sizeof(contracts[0]);
    return contracts;
}
}
