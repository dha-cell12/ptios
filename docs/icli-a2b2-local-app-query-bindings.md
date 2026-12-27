# A2b2 — local script app-query bindings

2026-12-26. **IMPLEMENTED_UNREVIEWED — APPLE/DEVICE OUTSTANDING.**

Base `18c69d29d6127b7a5ab4df1007d374b4b066a497`, branch
`codex/consolidate-legacy-implementations`. Started with the existing uncommitted
A2a/A2b1 working tree (three tracked edits, twelve new files, empty index).
The user requested continuation. This implements local typed binding, not
review/build/device PASS for previous batches. No CI dispatch/rerun, commit,
push, install/launch or device setting action was performed.

## Public script contract

Root in-process and TrollStore local JavaScript gain:

```js
device.listRunningApps();
device.listRunningApps({limit: 32});
device.canHandleURL('example://host/path', {limit: 1});
```

Responses are the A2a `{ok, query}` / `{ok:false, error}` envelopes using
`app_query_v1`. Limits are finite integers 1..64; missing/null options use the
default 64. Unknown enumerable option names, excess enumerable names, arrays,
functions and nonnumeric/boolean/fractional limits are rejected. URL input is
an ASCII scheme-bearing URI, at most 2,048 characters, with A2a grammar/escape
checks. No object-to-string coercion is used for URLs or limit values.

The JS converter copies one recognized option rather than converting a complete
object graph. It bounds string length before copying its characters and sends
only `lowercase-scheme:` to the native typed request; the original URL/host/path/
query/fragment is discarded. JS strings/property arrays have RAII release on
normal/error/unwind paths. Property enumeration/getters remain opaque JS engine
work and can execute caller code; these bounds do not promise hard preemption
or a heap limit inside the JS engine. Caller identity is pinned before getters.

The A2b1 provider is now included in Root and streamd source lists. It dynamically
reports partial/unsupported/unavailable based on actual registry/kernel access.
All results retain complete=false, verified=false and deviceQualified=false.
Foreground remains `unknown`, and the provider's URL handler remains
`unsupported` with canHandle=null and launchability=unknown. A query does not
launch an app. No capability claims exact-scheme association or full inventory.

`device.runtimeInfo().appQueries` distinguishes API presence from provider
availability/qualification: schema, apiAvailable, local_script_only transport,
remoteSupported=false, dynamic_partial_provider, foregroundSupported=false,
urlHandlerSupported=false and deviceQualified=false. Root reports API presence
only for effective in-process execution. This is not a device support assertion.

## Root caller/parent/license boundary

The native-only `TLinkautoDeviceBridge.appQueryRunId` is set from the core's
new run UUID when that context's device object is created. It is outside the
JSExport protocol. Each method keeps that bound ID through JS argument handling
and passes it with the request through the additive typed native method
`appQueryV1`. A stale device object cannot adopt the current run ID after a getter.

The bridge handles this method before compatibility context creation and calls
the current `TLinkAppQueriesRoot.inc` adapter. It requires the exact facade
actor, active matching run, explicit task context and cancellation token. The
actor callback pins facade identity/run and the caller's token; it does not
consult a globally active session. Native parent comes from the supplied
context via TLinkTaskBudget; there is no fallback to an unrelated TLS parent.

Authorization uses the unchanged `TLinkRootfullLicenseTaskAllowed(25)` policy
under the operation's parent budget. Stop is checked before/after authorization
and throughout the native query. Denial returns fixed app_query_license_required,
without lease/private diagnostic contents. Existing app launch/kill/query
methods and task-25 handling are preserved.

## TrollStore caller/session/run/generation boundary

The context installer copies session ID and captures run/generation before any
script executes. Device blocks retain those immutable values and only a weak
reference to their own session. The current `TLinkAppQueriesTroll.inc` validates
the bound session ID/run/generation, then uses the production
TLinkFrameRequestOwner stop/epoch predicate for that exact session. It also
rechecks session ID during the operation; no globally active session is adopted.

An existing native parent is preserved. A direct JS call without a native TLS
parent gets an explicit 0.5-second/32-KiB operation parent tied to the captured
actor callback. The entry checks the existing automation license feature (the
same feature as task 25) under that budget. Native deadline/output errors remain
distinct from actor cancellation. The adapter does not replace the global frame
owner TLS slot or mutate a frame/image store. Closed/stopped sessions, changed
session ID/run/generation and expired parents prevent a result from escaping.

## Admission and transport policy

Two binding operations may be admitted before license checks, with RAII release
on every path. This gate is independent of the existing two-provider admission
domain, so authorization cannot grow an unbounded new queue or consume the same
ticket twice. Saturation returns app_query_busy before authorization/provider.
Child deadline is at most 0.5 seconds, inherits the exact parent, and output is
bounded by the 32-KiB success envelope and parent allowance. Actor cancellation
is latched. Opaque license/framework/kernel/filesystem calls are not hard-preempted.

The typed native bridge is the only added transport. **There is no raw task ID,
task-25 subcommand, TCP/remote inventory route or helper RPC allowlist entry.**
The existing helper refuses appQueryV1 through its unchanged classification.
Task.xm, Process.xm, license-task policy and helper implementation remain
unchanged. No service-wide installed-app/URL scheme inventory is advertised.
Unsupported backends do not fall back to launch, AX/capture or listBundles.

## Tests, compatibility and evidence

The new exact reverse layer (`app-query-bindings-baseline.mjs` and its own
specification) describes only nine additive production-source edits against
the original HEAD. It normalizes line endings, checks complete before/current
hashes, and refuses unrelated mutations. Existing settings/makefile/final
consolidation restorers consume this predecessor layer for historical guards;
their old hashes, frozen fixtures and oracles are not rewritten. Current A2
native/JS fixtures compile current adapters, never the restored source.

Windows x64 / Visual Studio 2019 BuildTools `cl`, CXX=cl,
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-a2b1-check.cmd"` with expanded current checker: normal
  and `/O2` PASS; `%TEMP%/ptios-a2b2-final-check.log`. The portable A2a tests now
  also verify independent binding/provider admission and balanced release.
  A2b1 join/arithmetic tests remain included.
- `& "$env:TEMP/ptios-a1-all.cmd"`: 105 workflow-discovered local checkers.
  Initial log `%TEMP%/ptios-a2b2-all.log` recorded five failures: four historical
  rejection-message checks encountered the wrong wrapper label, and the helper
  client admission test completed but Windows refused its temporary exe cleanup.
  The makefile wrapper now only handles its own Makefiles, preserving the right
  predecessor guard/error for other source files. No production behavior or
  oracle was changed for that fix.
- `& "$env:TEMP/ptios-a2b2-retry.cmd"`: all five affected checkers PASS,
  `Retry failures: []` in `%TEMP%/ptios-a2b2-retry.log`. The remaining 100 passed
  in the initial suite. This is aggregate coverage with targeted retry, not a
  claim of one entirely green first run.
- `& "$env:TEMP/ptios-a2b2-final.cmd"`: after final session binding/admission
  changes, A2 normal/O2 and TrollStore frame regression PASS;
  `%TEMP%/ptios-a2b2-final.log`. Additional gate unwind/concurrency coverage is
  repeated normal/O2 in `%TEMP%/ptios-a2b2-final-check.log`.
- Git `usr/bin/sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 static
  checks PASS** (523 grep, 165 existence), `%TEMP%/ptios-a2b2-static.log`.
  This is local validation, not workflow execution.
- Final whitespace/EOF and scope checks: sixteen tracked modifications and
  twenty-two new files across A2a/A2b1/A2b2; empty index and unchanged HEAD.
  Existing frozen JSON specs/oracles, Task.xm, Process.xm, frame-store adapter,
  license/helper policies and production brightness gate are preserved.

`test-host/AppQueries.js` is a separate opt-in observation companion. It makes
only the two local queries and writes counts/statuses to
`qualification/testhost-app-queries.json` via existing project storage. It does
not persist raw inventory, names/PIDs/paths, launch/kill an app or use a raw
fallback. It keeps PARTIAL/device_verified=false/qualification_complete=false.
Its Node fixture tests partial/unavailable API, bounded contract, false
verification rejection, read-only behavior and private-inventory omission.

**Q1 NOT RUN on Windows:** the checker adds
`test/app-queries-bindings-runtime-test.mm`, using ARC/Foundation/JavaScriptCore
and ASan/UBSan. It extracts current Root public method/native dispatch and Troll
device blocks, compiles current Root/Troll adapters and the production frame
owner predicate, and links actual Root task context/request/response classes.
Only the Troll fixture class name is isolated to avoid a Root/TS class collision.
Provider/license are explicit doubles; they do not qualify actual service access.
Cases cover strict JS input, private binding non-exposure, pre-getter pinned
identity, denied/busy/stopped/stale/session-change cases, parent deadline/output
and balanced TLS/admission. Existing generic native and real-self-process/temp
registry Darwin fixtures remain wired as separate binaries.

These are fixture sources, not successful Apple runtime/build results. Q2
Rootfull/rootless/roothide/TrollStore build/package remains NOT RUN for this diff.
Q3 installed-app identity, OS/permission/update/PID reuse, latency, cancellation,
side-effect absence and device foreground/handler behavior remain outstanding.
Earlier user-reported build PASS is not assigned to this new source.

## Checkpoint

A2 local API binding source is implemented and unreviewed. No public raw/helper/
remote route or new permission was opened; S2 production write gate stays false.
Apple fixtures/build and authorized device review must establish the applicable
exit gates. A2 is not marked complete/verified, and C1 has not started. HEAD and
index are preserved; the prior A2a/A2b1 changes remain in the same working tree.

## SDK v2 manual subset (S5g)

The separate v2 AppQueries lab project observes typed app.running and saves validated counts/flags only. It does not invoke canHandleURL or the legacy companion; no app identity, foreground or device verification is claimed. The historical companion and qualification gates remain intact. See [S5g](js-sdk-v2-s5-app-geometry-observations.md).
