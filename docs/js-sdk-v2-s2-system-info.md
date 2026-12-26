# SDK v2 S2e: common read-only system information

`device.system.info()` is implemented in the shared bootstrap used by Root
native, Root helper and TrollStore. The native provider calls Foundation
directly in the executing process. It requires no new RPC method, generic task
tunnel, UIKit access or privileged endpoint. Existing runner admission remains
in force; this adds no app-launch, automation or extension permission.

The fixed `system_info_v2` schema reports OS version, logical/active CPU counts
and physical memory, with non-atomic monotonic observation times. Physical
memory is encoded as a uint64 decimal string to avoid JavaScript precision
loss. Invalid version/count/memory or clock observations return
`backend_unavailable`. No cache, device/user identifiers, available-memory
estimate or battery-monitoring writes are involved.

The JS and native boundaries both enforce zero arguments. The native provider
checks caller stop before and after sampling, and before return; it also
enforces the registry's 5,000ms cooperative deadline. Foundation getters cannot
be interrupted mid-call. Late callbacks are disabled by the shared run scope.
Required capability preflight still precedes all user modules. Device
qualification stays `not_run` independently of provider availability.

`Examples-JavaScript-v2/SystemInfo.tl` is one common `execution:auto` bundle.
Node exercises its exact on-disk source against three simulated identities,
with one query per run, argument/permission/timeout/terminal refusals and exact
decimal byte values. C++ tests validate native fields and clock/precision
boundaries. The existing Apple Foundation/JSCore gate now exercises the actual
provider, controlled faults/exceptions/stop/deadline, all three component
identities and callbacks retained after terminal. These are components, not
full device runners; no iOS package or physical device result is claimed.

Local validation on this candidate: `check-js-sdk-contract.mjs` PASS;
`check-js-sdk-runtime.mjs --require-native` PASS with VS 2019 x64 initialized
(Node/source gates and all five C++ executables, including system.info).
Foundation/JSCore portions were explicitly skipped on Windows and remain
NOT RUN for this candidate. The checker uses bounded retries for transient
Windows executable cleanup locks; it still fails if cleanup cannot complete.

S2 is not complete: typed app queries and remaining device providers, actual
Apple runners/builds and physical input/contention evidence remain. S3-S5
owned resources, capability/Rich completion, packaging and retirement likewise
remain outstanding.
