# SDK v2 S2h: observed registered-app state

`device.app.state(bundleId)` is connected to the Root/TrollStore native SDK.
It accepts exactly one bounded ASCII identifier, independently validated in
JS and native code. Root rechecks the existing task-32 gate and TrollStore
rechecks automation. There is no new helper RPC, admin grant, wire conversion,
app activation/kill or public process/path input.

The reader queries only the requested primary app registration, then uses
the existing bounded PID/process readers. A candidate must match the exact
registered executable, with stable PID and birth token across repeated reads.
The registration is rechecked after scanning, and a matched process is read
again before return. Multiple matching processes, PID reuse or changed
registration/executable return `context_changed` rather than choosing one.
Unusable registration or failed/oversized PID inventory return
`backend_unavailable`.

`app_state_v2` reports a corroborated observation as `running:true`,
`state:'running_observed'` and a numeric PID. With no corroborated candidate,
it reports `running:null`, `state:'unknown'` and `pid:null`. A partial or empty
process observation never proves absence/stopped state. The result is always
partial, non-atomic, uncached, unverified and device-unqualified. No private
executable path or birth token is returned, and no foreground state is inferred.

The existing shared admission caps, caller/endpoint/run closure, latched
revoke/stop, 500ms cooperative ceiling and inherited 32KiB output bound apply.
Private/Foundation getters are not forcibly interruptible. The raw reader's
autorelease pool retains no native objects after returning the copied result.
Helper fails required capability preflight before user modules.

Native app capability snapshots now check class/selector and process-path
symbol metadata without invoking a workspace/proxy factory or querying PIDs.
A missing known provider is rejected during required preflight, before user
modules. This applies to running/info/state using the same registered endpoint;
it does not probe app state, grant authorization or imply device qualification.

`Examples-JavaScript-v2/AppState.tl` uses the same native bundle on Root and
TrollStore and makes one query. Its unknown branch explicitly avoids a stopped
or foreground conclusion. Existing legacy/controller task-32 behavior is
unchanged; v1 aliases remain on their staged paths.

Validation on Windows: SDK contract/Node/source and all eight C++ runtime
executables PASS with VS 2019 x64. New cases cover positive/unknown results,
PID deduplication/reuse, ambiguous primary processes, registration changes,
source failure/caps, strict inputs, operation-specific license, shared
contention, latched stop/revoke, clock/deadline, stale endpoint and terminal
closure. Existing A2 portable identity/backend-join and TestHost companion
checks PASS.

Apple fixtures now cover the actual Darwin registration wrapper using owned
files and controlled PID/process callbacks, plus the SDK/current Root/Troll
registration blocks in JSCore with a controlled provider. They test nullable
unknown results, separate task-32 denial, output limits, exceptions and late
callbacks. These Foundation/Darwin/JSCore portions and actual iOS runner/
package/kernel/device qualification are NOT RUN on this Windows host. App
frontmost/list/open, remaining device providers and S3–S5 remain open.
