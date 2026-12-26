# SDK v2 S2c: Root and TrollStore native touch providers

Historical S2c checkpoint: the [S2d checkpoint](js-sdk-v2-s2-helper-touch-rpc.md) now
adds helper owner transport and Windows MSVC component evidence. The statements
below describe S2c before that work.

The Root and TrollStore injectors now register numeric endpoints during their
normal touch initialization. The existing shared SDK bootstrap selects the
endpoint matching its native platform/execution, so v2 `device.touch` calls can
reach the broker-guarded numeric injector without a legacy task string/parser.
This is source integration, not an Apple/device qualification result. The
current Windows host cannot compile these native fixtures (`cl ENOENT`).

## Native admission and run lifetime

`TLinkJSTouchNative.h` is the shared endpoint registry and native run adapter.
Root rechecks the existing task-19 script and task-62 automation policies;
TrollStore rechecks the existing `script` and `automation` feature policies. No manifest grant,
helper admin permission, native task dispatch or capability effect probe is
introduced. Metadata/admission reads geometry and policy without creating a
dispatch client or probing input. Existing sender-observation initialization is retained.

An opaque native run owner, thread affinity and the process broker bind each
operation. Geometry, sender ID and dispatch variant updates refuse mutation
while an SDK lease is held, keeping the injector configuration stable through
owned DOWN/UP. A refused variant update is logged and is not queued or replayed.

Every operation starts the ceiling from its registry descriptor (65000ms for
single touch operations, 300000ms for a batch). Absolute monotonic waits use
chunks of at most 5ms and recheck the existing runner stop callback and current
automation policy. Root's callback retains its native budget's timeout/output/cancel
reasons; TrollStore retains its session stop/revoke mechanism. These checks do
not extend a caller deadline or introduce a manifest timeout grant. Owned UP
still bypasses stop/revoke admission while validating the exact owner/lease.
The native dispatch function rechecks policy/stop/deadline after client/event
preparation, immediately before the HID dispatch call. That final check does
not reenter the geometry/broker lock; frozen lease configuration remains valid.
Terminal closes both the host callbacks and native admission; it does not retry
input or forcibly release an uncertain lease.

## Dispatch evidence and legacy behavior

The SDK dispatch path distinguishes a known no-client/no-dispatch failure from
a possibly submitted event. Known rejection of the first DOWN produces
`backend_unavailable`, no injected frames, `effect:"none"` and no speculative
UP. SDK active-finger state is not committed for that rejection, and the empty
lease can be released. A throwing/uncertain dispatch still reaches one owned
cleanup UP; failed cleanup retains/quarantines its lease and reports
`outcome_uncertain`. Nothing automatically retries an action.

The dispatch API is void after submission. An accepted call therefore proves
submission to that API, not a physical UI action. Results continue to expose
`physicalCompletionVerified:false`; accepted frame/completed command counts
describe the injection sequence, not TestHost ground truth.

Legacy numeric/wire calls keep their existing state-commit timing, void
dispatcher wrapper and ACK paths. In particular, existing convenience wrappers
can ignore an injector boolean and remain best-effort; they do not acquire a
new physical-completion guarantee from SDK v2. Contention rejects foreign
frames before allocation, including legacy UP of an SDK finger. No task IDs,
wire bytes, timing conversions or helper allowlist entries are changed. Actual
mixed-producer/legacy ACK behavior still needs native/device qualification.

## Capability and transport boundaries

After native initialization, Root-native and TrollStore-native can report
touch `backendAvailable:true` and `authorized:true` when their geometry and
native policy permit. Qualification remains `not_run`. Missing initialization
or unavailable geometry/policy is reported explicitly; no HID effect is used
to discover a capability. A client-creation failure at effect time is still a
typed backend failure even if the earlier capability snapshot was available.

Helper execution cannot inherit this in-process endpoint. Required touch still
fails before helper user-module evaluation. The separate one-operation/batch
RPC adapter, remote owner/session/deadline/replay binding and result validation
remain unimplemented. No per-frame RPC fallback or helper permission expansion
has been added.

`Examples-JavaScript-v2/Touch.tl` is one native bundle for Root and TrollStore.
It defaults to a preview (`scenario.enabled:false`). Enabling the scenario
submits one typed batch with explicit 20/21/20ms durations after choosing native
pixel coordinates for the intended test surface. Packaging into both apps is
still S5 work; no example was copied to or run on a device here.

## Verification state

Node/source gates pass registry/arguments/bootstrap/example behavior, native
endpoint and permission wiring, closed helper routing and exact historical
inverses. Complete S2b and all earlier protected hashes are retained. Historical
comparison restores predecessors; native fixtures compile current injectors.

The following native fixtures are wired but **NOT RUN locally**:

- Pure C++: endpoint identity across translation units, operation ceilings,
  caller timeout, revoke, terminal closure, configuration pinning and platform/
  execution isolation, alongside the preceding broker/executor fault suites.
- Both current injector bodies: known rejected dispatch leaves no active state,
  sends no UP and permits a subsequent operation, with retain-counted parents.
- Foundation/JSCore: default bootstrap uses a registered numeric endpoint for
  both native identities; helper denial, missing client, revoke with owned UP,
  required-capability denial and post-terminal refusal are exercised with fakes.

The required macOS gates retain strict Clang warnings and ASan/UBSan. Full iOS
runner/build execution and Q3 physical/performance/resource evidence remain
outstanding. S2 also still needs helper touch and typed app/device providers;
S3–S5 are not completed by this checkpoint.
