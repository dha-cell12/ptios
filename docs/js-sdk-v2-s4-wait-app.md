# SDK v2 S4e: foreground-aware wait.app

Existing Core operation 71, native Rootfull/TrollStore:

    var running = device.wait.app('com.apple.Preferences');
    var foreground = device.wait.app('com.apple.Preferences', {
      state: 'foreground', timeoutMs: 3000, intervalMs: 100
    });

Exactly one validated ASCII bundle identifier and at most one data-only
options record. No arbitrary process/PID/path, app launch, predicate expression,
raw task, provider selector or getter.

| Field | Contract |
|---|---|
| state | 'running' (default, existing behavior) or 'foreground' (explicit) |
| timeoutMs | integer 0..300000, default 5000 |
| intervalMs | integer 1..60000, default 100 |

Unknown fields, accessor/symbol/non-enumerable fields, coercions, unsafe or
fractional numbers and extra arguments refuse before polling. Generic wait.until
and visual wait contracts are unchanged. A top-level timeout zero permits
exactly one bounded probe and no sleep; nested zero respects its enclosing
absolute deadline. Both modes keep wait_v2 / kind:'app' and the existing summary
matched, attempts, elapsedMs, timeoutMs. No matching bundle/app state, raw data,
PID or source identity is emitted by the private native Boolean probe or result.

Running uses the existing typed app.state backend/admission/license and
observes running:true only; a successful unknown is a miss, not proof of stopped.
Its prior capability negotiation policy is preserved (wait.app and app.state
must be available/authorized; existing wait.app-only manifest preflight follows
running when no foreground intent is declared). Foreground explicitly requires
both wait.app and app.frontmost in required/optional manifest declarations,
with independent native host revalidation and current run/owner admission.
A foreground-only manifest can qualify its required wait.app through the
direct frontmost backend even when the running backend is unsupported. Optional
or required mode availability is represented by wait.app supportedModes,
authorizedModes and per-mode capability metadata; qualification remains not_run.
The corresponding provider authorization is renewed per probe, not substituted
by the other mode's authorization. Helper is unsupported; no RPC lane or
privilege added.

Foreground calls only the S4d direct native two-sample provider (Root in-process
SpringBoard Task34 or TrollStore direct SBS automation gate). Exact same
reported nonempty bundle == requested bundle yields a match; another reported
bundle or two absent observations yields a miss. No process scan, cache result/
launch expectation, fallback nil-to-SpringBoard, app launch, AX or capture.
Within-observation bundle/source/observed-vs-absent changes fail context_changed.
Native context drift, denial, unsupported, busy, owner change, stop and output
failures terminate immediately; never retry an error as a miss. An eventual
match only establishes the direct unverified foreground bundle observation,
not continuous foreground/active UI/scene/pixel provenance and not device
qualification. The separate screen.describe context remains unsupported.

Both modes now use one private typed native app probe instead of serializing
the general app.state/foreground metadata into JavaScript. The JS wait clock
passes an exact absolute deadline using the native steady-clock epoch; the
native probe validates it independently, with a 500ms cooperative per-probe
ceiling, enclosing wait deadline, original native caller deadline, A2 binding/
query admission, owner/endpoint and dynamic stop/license checks. An opaque
private call/queue residence cannot be forcibly interrupted; after return a
late result is discarded. Native timeout coinciding with the wait deadline
returns the standard wait timeout summary; earlier native timeout/fault remains
terminal. Sleep is clipped to remaining wait time; maximum four nested waits
and monotonic/no-progress checks are unchanged. No action/retry or public raw
application information.

WaitApp.tl remains the running example; WaitForegroundApp.tl is the same
native example bundle in both flavors, one explicitly requested zero-duration
foreground observation with no app launch or console output.

Validation: shared JavaScript argument/loop/deadline/manifest/mode examples and
portable C++ deadline/provider routing, exact match/miss and stop/owner/gates.
Apple Foundation fixture exercises the private native binding; JavaScriptCore
fixture verifies actual shared SDK, required preflight and controlled separate
mode providers. Apple Q1 actual execution, Q2 iOS package and Q3 authorized
device observation are separate from Windows/MSVC portable evidence. Legacy
TCP/RAW/controller, appState/appFrontmost public direct queries and D1 context
remain unchanged. No commit/push/CI/device action.

Final Windows/MSVC: strict SDK 30 C++ executables and Node/source PASS; full
final code regression 111/111 (358s), zero failures/retries. Manifest 110
independent checks, 0 unsupported. Native portable includes 100,000 absolute
deadline oracle cases. Apple Q1/Q2/Q3 NOT RUN. Remaining foreground-informed
context for screen.describe needs separate typed provenance review; no claim
that an observed app owns the pixels, or that a direct AX path is qualified.

Follow-up [S4f](js-sdk-v2-s4-screen-context.md) adds explicitly opted-in direct
foreground endpoint context to the one-frame description; the default remains
unsupported, and no foreground/pixel provenance or AX claim is introduced.
