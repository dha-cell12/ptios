# SDK v2 S2b: native input admission and broker driver

Follow-up: [S2c native dispatch](js-sdk-v2-s2-native-dispatch.md) now registers
Root/TrollStore numeric providers with run/permission/deadline gates. This file
records the preceding S2b checkpoint; current native/device evidence is still pending.

This source checkpoint adds input arbitration beneath the staged S2a executor.
It does not install a physical SDK touch provider or complete S2. Native C++,
Apple and device execution remain NOT RUN on the current Windows host.

## Production entry points

`shared/TLinkTouchInputBroker.h` supplies one process-wide broker and one
thread-local SDK claim across translation units. These production entry points
now participate:

| Entry | Producers covered by that entry |
|---|---|
| Root `performTouchFrame` | Numeric touch helpers, gestures/zoom, touch profiles, bounded task-10/RAW parser and replay cleanup. |
| TrollStore `POCPerformTouchFrame` | Numeric helpers, touch macros/profiles, legacy task-10/RAW input and self-test. |
| `HIDInjectDispatchTouch` / `HIDInjectDispatchTap` | The separate native diagnostic digitizer path. |

Keyboard/hardware-key dispatch remains independent. This broker does not
control physical user touches, other processes or third-party HID senders.
It does not confer helper authority, and no helper RPC/allowlist entry is added.

Each primary frame validates before taking the guard; the guard precedes HID
allocation and covers state update and dispatch. Reentrant injection refuses
admission rather than deadlocking. Create-rule parent retirement also covers
dispatch exceptions. Normal paths retain their explicit CFRelease and original
wire conversion, framing and response code paths.

## Ownership and contention

A nonzero opaque lease pins session/run/generation and the planned SDK finger
set. SDK uses fingers 0..9; the legacy 0..19 range is preserved. The broker
reserves the entire injector for a batch because HID parents include other
active fingers: disjoint finger masks alone cannot isolate those parents.

SDK lease admission is non-waiting and returns `busy` while another lease, primary DOWN,
diagnostic call/DOWN or uncertain dispatch remains. A live SDK lease rejects
foreign and unclaimed frames before allocation, including foreign UP. It does
not queue, preempt or replay legacy input. Rejected legacy calls use their
existing failed-admission return path; no wire task IDs or new ACK encoding
are introduced. Legacy convenience wrappers that ignore an injector's boolean
result still require review before a physical SDK provider is enabled.

The diagnostic path reserves its whole call across the tap's existing sleep
without holding the broker mutex through that sleep. Its active/uncertain mask
is separate: a primary injector's UP cannot clear a diagnostic DOWN. Existing
out-of-domain diagnostic finger IDs remain native inputs but conservatively
block subsequent SDK acquisition until process restart; they are not silently
reassigned as SDK fingers.

Dispatch exceptions retain conservative active/uncertain state. An accepted
owned UP can resolve that state; failed UP/release retains the lease rather
than freeing possibly active input for another owner. There is no global
release, forced reassignment or JS-visible reset. The staged executor still
attempts at most one owned cleanup UP and never automatically retries an effect.

## Local driver and remaining activation work

`TLinkJSTouchBrokerDriver.h` implements the existing `Driver` interface using
this broker. It enforces thread affinity, immutable owner identity, exact
lease/claim scope and geometry checks. All callbacks are mandatory. Admission
and waiting callbacks must enforce current license/revoke/cancellation and the
existing caller's absolute deadline. An early wake cannot advance a frame.
Owned UP bypasses stop/revoke admission while still checking owner/lease.

This is a local numeric adapter, not a per-frame helper transport. The physical
Root/TrollStore callbacks are deliberately not installed: their dispatch
functions currently return no client/dispatch status, and legacy helpers may
ignore injector failures. A physical adapter must report actual admission,
pin geometry, bind real run identity/budget/authorization and preserve legacy
failure behavior before activation. The helper still needs one bounded,
authorized operation/batch RPC with its existing replay/session/deadline policy.

Production capabilities consequently remain unchanged: touch methods exist,
but `backendAvailable:false`, `authorized:false`, `qualification:"not_run"` and
`reason:"exclusive_input_owner_unavailable"`. The reason describes the absence
of an installed owned provider, not absence of this source component. Required
touch capabilities still fail before user modules execute.

## Evidence

Node/source gates check exact current-source insertions, historical inverses,
all three production admission paths and continued closed SDK activation. The
four predecessor file hashes and all earlier protected baselines are retained.
Historical comparison uses the inverse; native fixtures compile current source.

Native fixtures are wired, **not locally executed**:

- Pure C++ broker/driver: two-translation-unit broker/claim identity, concurrent
  lease contention, SDK versus RAW/diagnostic input, stale/foreign leases,
  reentrancy, partially committed dispatch, UP quarantine and stop/deadline codes.
- Current injector fixtures: both production Root/TrollStore bodies compile
  against the existing retain-counted HID harness. They exercise no-allocation
  rejection, RAW isolation, stale/foreign UP, allocation rollback and a numeric
  broker driver through the actual injector functions.
- Foundation/JSCore: Objective-C dispatch exception unwinds the parent/claim/
  frame guards and reaches the existing SDK owned cleanup path.

`check-js-sdk-runtime.mjs --require-native` requires the C++ core/broker fixtures;
`--require-apple` also requires Foundation/JSCore. `check-touch-safety.mjs`
compiles both current injectors and their SDK fixtures. Native compilation is
blocked here by `spawnSync cl ENOENT`; no native or physical PASS is claimed.

Remaining S2: dispatch-aware physical providers and legacy failure review,
one-RPC helper adapter, typed app/device providers, actual Apple runner/build
execution and device input ground truth. S3–S5 remain outstanding.
