# P5c SDK v2 typed application launch

## Contract and availability

`device.app.open({bundleId:"com.apple.calculator"})` accepts exactly one data-only
options record with one own enumerable `bundleId` string. The native and JS
validators independently enforce the shared ASCII bundle identifier grammar:
1–255 bytes, ASCII letters, digits, underscore, hyphen and nonempty dot-delimited
components. URL, scheme, path, extra options, arbitrary parameters, and
accessor/coercion input are refused. This operation is distinct from read-only
app queries and observation. It does not open links, send intents, terminate
apps, wait for foreground, or change app settings.

Declare `app.open` explicitly in the admitted bundle manifest. The operation is
native Rootfull profile only (the Rootfull runtime family includes Rootless and
RootHide packaging). It requires a current native owner/run, live script task19
and launch/automation task11 authorization, parent stop/output/deadline and
one bounded provider admission. Capability discovery/preflight never launches.
Root helper and TrollStore remain explicitly unsupported: the current
TrollStore legacy helper may attempt multiple launch mechanisms and publish an
expected, not observed, foreground; that lane is not a typed single-effect
provider. No new entitlements, service permissions, TCP/RAW routes or legacy
Task11 changes are introduced.

A successfully returned native status zero means the existing
`SBSLaunchApplicationWithIdentifier(bundle,false)` accepted the request. It
does not prove that the requested app is installed, visible, active, owns
pixels, or is foreground. The success value is intentionally constant-size:

```json
{"ok":true,"code":"ok","value":{"schema":"app_open_v2","effect":"accepted","foregroundVerified":false,"deviceQualified":false}}
```

A refusal before commit returns the precise error with
`retryable:false,effect:"none"`. A status failure, exception, stale authority,
cancellation, deadline or publication failure after commit produces
`outcome_uncertain, retryable:false, effect:"maybe_launched"`. There is no
automatic retry or alternate launcher, no app identifier echoed in the
result or new logging, and no synthesized foreground record. An application
may be observed using the independent, explicitly declared
`device.app.frontmost()` or `device.wait.app(bundleId,{state:"foreground",...})`
if available and authorized.

## Effect and retirement boundary

One provider worker is admitted at a time per process. At most eight admitted
attempts per run (including admitted preflight that refuses), and an absolute
5-second local ceiling clipped by the existing parent/native budget. The
worker owns only copied typed plan, native owner, stop/authority checks and
budget. Before the one-use commit gate, Stop, deadline, stale endpoint,
revoke, or run close prevents the native invocation. Immediately before the
single SBS call the adapter additionally checks its owner and both license
tasks. The gate rechecks live authorization, then atomically commits only if
the caller and endpoint remain current. No effect starts on the main thread.

The underlying private service call is synchronous and has no proven
cancellation guarantee. The caller can stop waiting at its deadline; after
commit this is an uncertain outcome, not a false cancel or successful launch.
The process-wide SDK reservation remains occupied until this exact original
worker returns. A stalled native call is never overlapped by another SDK
launch. The reservation is released before terminal publication, no global
legacy app state is reset and there is no forced cancellation or app
restoration.

## Evidence and physical acceptance

The canonical AppOpen example is preview-only by default. An operator can
explicitly enable the bounded Calculator scenario on a supported lab device;
no package/import/preflight automatically invokes it. Required unsupported
capability admission fails before JavaScript or a provider runs.

Portable fixtures exercise strict bundle grammar, owner, exact commit,
one-call authorization, quota, cancellation, timeout, scanner-free result,
and outstanding-worker exclusion. Controlled Apple Foundation/JavaScriptCore
fixtures exercise typed parsing, native budgets, live ownership/authorization
and exact result forwarding; the Apple Root adapter fixture injects only the
ABI-compatible test launch function, not a device launch. Physical acceptance
requires an exact package on an authorized lab device, a benign target and
independent foreground observation before/after; no actual app launch or
Rootless/RootHide/TrollStore device qualification is implied by these
portable/controlled checks.
