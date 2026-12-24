#ifndef TLINK_SATURATED_TIME_H
#define TLINK_SATURATED_TIME_H
#include <cstdint>
#include <limits>
// Arithmetic only: callers retain their units, caps, invalid-clock handling and
// expiry comparisons. Never wrap a duration into an earlier absolute target.
inline constexpr std::uint64_t TLinkSaturatedTimeAdd(std::uint64_t now,std::uint64_t span) {
    return span>(std::numeric_limits<std::uint64_t>::max)()-now?
        (std::numeric_limits<std::uint64_t>::max)():now+span;
}
#endif
