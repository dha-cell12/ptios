# SDK v2 S2a: typed touch components, native admission gated

Follow-ups: [S2b input admission](js-sdk-v2-s2-input-broker.md) adds broker guards;
[S2c native dispatch](js-sdk-v2-s2-native-dispatch.md) connects Root/TrollStore
numeric endpoints. The statements below record the preceding S2a checkpoint.
Current native/Apple/device execution remains unqualified; helper touch is unsupported.

This checkpoint implements shared typed touch components. It does not enable
physical touch in the Root native, Root helper or TrollStore v2 runners and
does not satisfy the S2 exit gate. App/device providers also remain outstanding.

## Public and native boundaries

The shared bootstrap derives `device.touch.tap`, `swipe`, `longPress`, `gesture`
and `batch` from the five corresponding SDK registry operations. These are SDK
IDs, not wire task IDs. There is no JS task dispatcher, RAW input, legacy timing
alias, zoom provider or automatic action retry. One batch produces one typed
host call after complete JavaScript preparation.

`TLinkJSTouchBindings.h` revalidates normalized input natively. It rejects
unknown fields, mismatched operations, booleans/strings as numbers, non-finite
numbers, unsupported coordinate provenance and legacy/raw commands. The native
execution planner validates the entire batch again against pinned geometry
before acquiring an input lease. Limits are 256 commands, 512 points per
gesture, 8192 total points, 60000ms per command and 300000ms planned duration.

JavaScript preparation preserves fractional coordinates. The current native
HID component accepts integer native pixels only, within the actual display
and the existing four-digit input range `0..9999`; unsupported precision fails
before any DOWN. Only newly generated swipe interpolation samples are rounded.
There is no implicit orientation or UIKit point conversion.

## Local driver contract

`TLinkJSTouchCore.h` implements preparation and synchronous execution without
Foundation, JS serialization or a legacy task parser. Its trusted native
`Driver` seam requires an exclusive broker covering **all** native input
producers. An SDK-only mutex cannot satisfy this contract.

A driver pins session/run/generation and obtains a nonzero opaque lease for
the batch's finger set once. Every emit and release must validate that lease
and owner, including cleanup after cancellation or revocation. Checks and
bounded waits must enforce current authorization, geometry, cancellation and
the existing caller's absolute deadline. Planned duration never extends a
caller deadline. Acquire must publish a lease before a partial failure or
exception so the executor can clean up its reservation.

The executor schedules exact millisecond durations using absolute monotonic
nanosecond targets. It checks admission before acquisition, between commands
and after each wait. It attempts at most one owned UP for each attempted DOWN,
including a partially committed DOWN or MOVE exception, then releases the exact
lease. It never sends global release-all or releases a replacement owner's
input. Failed/throwing UP, stale-owner cleanup and release failure yield
`outcome_uncertain` with `cleanupComplete:false`; there is no automatic retry.
An actual broker must quarantine an uncertain lease rather than reassign it
while input may remain down.

`SafeDriver` translates Objective-C exceptions at each driver callback into
C++ exceptions so execution still reaches the same lease/UP cleanup path.
Results report completed command and accepted frame counts, effect status and
cleanup evidence. `physicalCompletionVerified` remains false: accepted injector
frames do not prove a device action physically completed.

The helper must proxy a complete typed operation/batch to its native owner in
one bounded authorized RPC. Implementing `emit` as a per-frame RPC is expressly
unsupported. This checkpoint adds no helper RPC opcode or allowlist permission.

## Why production admission stays closed

The current Root and TrollStore injectors keep global finger state. They do
not yet arbitrate exclusive ownership across SDK, TCP/RAW, replay and other
native producers; existing convenience helpers can also ignore injection
failure. Connecting those helpers directly would not meet the lease contract.

Existing production runners therefore still invoke `TLinkJSSDKRun` without a
touch driver. All five touch capability entries report `apiAvailable:true`,
`backendAvailable:false`, `authorized:false`, `qualification:"not_run"` and
`reason:"exclusive_input_owner_unavailable"`. Required touch capabilities fail
before user modules execute; optional touch calls return `unsupported`.

`TLinkJSSDKRunWithTouch` is a trusted C++ integration seam for future qualified
drivers and component fixtures. Neither a manifest nor JS supplies a driver.
Its callbacks become inactive at run terminal; retained JS callbacks cannot
inject input after return. The three production runners do not install it.

## Evidence and remaining work

Node tests exercise actual ES5 preparation/bootstrap sources, closed capability
admission, one host call per batch, point limits and the three simulated host
identities. They do not run JavaScriptCore or physical input.

The native C++ fixture exercises the production planner/executor with a fake
broker: exact timing targets, complete validation, denial/revoke/cancel/timeout,
busy/owner/geometry changes, partially committed DOWN/MOVE, UP failure and lease
cleanup. The Foundation/JavaScriptCore fixture additionally tests the actual
native decoder, Objective-C exception translation, typed bootstrap and terminal
callback closure using that fake broker. Passing it does not qualify a physical
driver or helper transport.

`check-js-sdk-runtime.mjs --require-apple` compiles/runs these fixtures on macOS
with strict Clang warnings and ASan/UBSan. They are **NOT RUN on this Windows
host**, where the required C++/Apple toolchains are absent. Local PASS applies
to Node/source gates only; CI wiring is not an execution result.

The default gate also attempts the pure C++ fixture on Windows/Linux. A missing
default compiler prints SKIP; a compile/runtime error always fails the gate.
`--require-native` rejects a missing compiler, and `CXX` selects a configured
compiler explicitly (a missing explicit compiler also fails). Windows MSVC
uses `/W4 /WX /EHsc`; Clang/GCC use strict warnings and ASan/UBSan. The Apple
fixture remains independently mandatory with `--require-apple`.

To finish S2: implement/review broker integration across existing input
producers while preserving external wire/ACK behavior; connect native Root and
TrollStore drivers; add the bounded one-RPC helper adapter; implement typed
app/device providers; run actual Apple runner/build gates and device ground
truth. Do not refresh protected-boundary hashes just to bypass a failing gate.
