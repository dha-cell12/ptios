# S5e — Rootfull helper SDK v2 read-only regression

Base aeed835a (S5d). This adds an independently selected qualification lane,
not a replacement for the old helper regressions or the physical-device matrix.

## How to use later on an authorized Rootfull lab device

1. Build and install the exact current Rootfull artifact and confirm its existing
   helper daemon/license is ready. No change to helper/admin configuration is
   needed or made by this command.
2. From the managed Scripts root, explicitly import the **current** SDK v2
   Examples using S5b. If a prior import exists, keep it and explicitly rename
   it elsewhere (if desired) before importing current bytes into a new
   `SDK v2 Examples` folder. S5e never modifies, repairs, overwrites or deletes an
   existing example or auto-imports anything. The fixed managed root is
   `/private/var/mobile/Library/TLinkauto/scripts/SDK v2 Examples` (stock /var alias).
3. With no other active helper script, invoke one standalone regression:

       /usr/libexec/tlinkauto-jsd --client-run-sdk-v2-regression --repeat 1 --json

   Explicit repeated soak runs accept 1..20; invalid/duplicate/unknown flags
   are rejected. No free-form bundle path, case selection or admin switches
   are accepted in this lane. Rootless and RootHide report unsupported because
   their S5b import scope is not qualified.

The command reports per-case results, counts attempted/passed/failed/notRun,
and returns exit 0 only when **all five** cases in every requested iteration pass.
It stops at the first failure and never retries an uncertain start. A timeout
or invalid current session can request one best-effort stop for its own known
helper/session, never for an unknown or replacement session. Each case has a
15-second observation window; socket operations are bounded to two seconds
and the existing server deadline may be shorter. No actual remote/device
operation has been performed as part of S5e implementation.

## Exact case coverage

| Bundle | Positive proof required before a single final marker |
|---|---|
| Runtime.tl | Actual v2 runtime identity, CommonJS module and exact Unicode JSON fixture, requested 20 ms and observed elapsed >=20 ms; standalone helper screen.capture capability must be unsupported (no capture attempted). |
| StorageRead.tl | Exists true, exact UTF-8 text including newline, exact fixture JSON source/writesEnabled fields, read-only local storage. |
| StorageHandle.tl | Owned read-only file, line 'one', seek offset '0', Base64 b25l, close success / not already closed before marker, close also attempted on failure. |
| SystemInfo.tl | Actual local Foundation schema/NSProcessInfo source, bounded positive OS/CPU integers, active <= logical, monotonic times, atomic=false, exact unsigned decimal memory representation (no identity/available-memory claim). |
| Wait.tl | wait_v2 until matched true, exactly three probes/attempts, finite integer elapsed within 1000 ms; no capture/app/action. |

The same five example sources continue to run with Root-native, Root-helper
and TrollStore-native v2 identity. The marker names the actual runtime,
execution, API version, and run ID; it is emitted **after** the assertions and
cleanup. Storage logs escape the literal newline to preserve one log record.
No file payloads are written by these examples. Helper's existing per-run and
latest console file writes still occur as normal runtime behavior.

The sixth auto example, StorageCreate, is deliberately excluded because it
creates a storage file; the 27 native-only scenarios are not simulated or
marked passed in the helper smoke. Optional screen.capture being unsupported
is required for this standalone helper test, not promoted as screen support.

## Evidence and authority

The separate native CLI uses only existing handshake/status/start/stop
commands on the fixed local helper Unix socket, with existing monotonic
bounded framing and requestDeadline, command/request/instance correlation and
exact helper/session/run UUIDs throughout. It deliberately does NOT opt in to
accepted_start_v1 or broker native RPC; the existing helper-server license
checks remain authoritative. It waits for completed + normal + empty lastError
and retired worker, zero pending/native/failed/blocked RPC, zero legacy file
handles, inactive heartbeat and unchanged process-lifetime revocation counter.
The FileHandle example additionally proves the SDK close result.

For each case the compiled package inventory supplies exact expected files,
sizes and hashes; only the selected five case inputs are checked pre/post
through descriptor-contained no-follow paths. Bundle directories and file
stamps rejoin; normal helper _logs is the sole permitted extra case-root
entry. The CLI checks safe existing log directory/latest *type* before the
helper writes it, but reads only the exact private run UUID log path with
bounded regular single-link descriptor. Header and all console lines must
match the run; one exact case+v2+rootfull+helper+run marker and final parsed
normal summary must match. No latest fallback, substring success or accepting
a terminal state while the worker is still writing summary. No dynamic test
source is supplied by the CLI.

The later [S5j offline candidate preflight](js-sdk-v2-s5-qualification-preflight.md) validates the five pristine local inputs and optionally the exported JSON summary with an independently chosen repeat and source SHA. It does not reverify run logs or installed runtime SHA.

This is local runtime smoke evidence, not tamper-proof or signed attestation.
The client checks exact canonical bytes before/after and exact run-specific
evidence; it does not pin the helper process's separate file reads against a
malicious same-UID concurrent editor. Do not edit fixture trees while testing.
The output's inventory digest identifies the compiled canonical suite, but
only these five selected cases are observed. This does not establish native
touch, capture, OCR, UI/AX, transport security, app lifecycle or Q3 device
qualification. There is no change to the production helper server, its
native bridge/capability registry, IPC protocol, Root native runner, or
external RAW/TCP/controller behavior.

## Legacy Rootfull audit — none can yet be removed safely

All 21 legacy Rootfull manifests declare API v1 (23 JS source files including
modules). Their existing static baselines, bytes, package paths and distinct
CLI/manual qualification are unchanged. New cases cover a **subset** only.

| Existing v1 bundle (under scripts/examples) | Active coverage retained / overlap |
|---|---|
| Clipboard Image Demo | Clipboard image write/album capture path, v2 metadata/content gates closed. |
| Failure Evidence Smoke | Intentional failure and run-history/event capture; not a happy-path v2 replacement. |
| Helper Admin Blocked Demo | Legacy admin shell deny count; no shell in v2. |
| Helper Default Experiment Demo | Legacy helper-default routing, write/read/delete/toast; new CLI uses explicit standalone helper. |
| Helper Frame Color Demo | Helper legacy RPC capture, color, releases; v2 helper capture unsupported. |
| Helper Full Safe Smoke Demo | App/geometry/battery, writes/deletes/frame/OCR/toast; five local cases are not equivalent. |
| Helper JS Exception Demo | Expected failed terminal, distinct negative qualification. |
| Helper OCR Demo | Legacy helper OCR/frame RPC; v2 helper lacks it. |
| Helper Stop Mid Run Demo | Stop lifecycle/manual UI control; new happy cases not a substitute. |
| Helper Storage Demo | New storage read/handle cover read subset, not legacy write/delete/toast. |
| Helper Timeout Demo | Expected timeout/controlled failure; separate hard-stop qualification. |
| JavaScriptCore API Demo | Root in-process mixed rich API, frame/OCR, metadata and storage writes. |
| JavaScriptCore Helper Input RPC Demo | Native input RPC via owner; new standalone path intentionally forbids RPC. |
| JavaScriptCore Helper Native RPC Demo | Legacy native RPC/bootstrap with toast; separate owner path. |
| JavaScriptCore Helper Pure Demo | Runtime/module-like overlap but legacy globals, toast and explicit helper location. |
| JavaScriptCore Helper RPC Smoke Demo | Geometry, app/PID, orientation, battery/wifi and toast. |
| JavaScriptCore Helper UI RPC Demo | Clipboard and UI RPC; no new v2 permission. |
| Rootfull Compatibility Smoke | Broad legacy raw task, clipboard/input/shell, vision and writes. |
| Smart Wait Smoke | Stable visual/current app/foreground wait and color. New v2 Wait only predicate logic. |
| Touch Profile Demo | Legacy touch-profile controls and physical input. |
| UI Tree Smoke | AX capability/tree provider; S4g remains blocked. |

`tlinkauto-jsd/main.mm --client-run-regression safe|phase7|all|test-list`
continues to select its historical eight named tests and path. The main file
source test reverses only insertion of the S5e branch/include and checks the
complete preceding SHA; legacy CLI implementation is unchanged.
The five examples are now an **additive** v2 qualification entrance; no v1
fixture can be declared superseded or package-isolated yet.

### Independent TestHost companion coverage

| test-host v1 script | Why remains |
|---|---|
| AppQueries.js | listRunningApps, exact canHandleURL and report write. URL provider still unsupported in v2. |
| ClipboardInfo.js | Legacy metadata provider / context and report write; v2 metadata gate remains closed. |
| DescribeScreen.js | AX find/tap, describeScreen, OCR, releaseFrame and report; v2 safe context differs. |
| DeviceSettings.js | Legacy settings query plus report write; qualification checks exact source/ground truth separately. |
| ScreenGeometry.js | AX find, frame/geometry ownership/rotation and report; v2 native geometry is not full TestHost evidence. |
| SmartWait.js | Real AX element appearance/disappearance and UI action; S4g unavailable; host deliberately SKIPs absent separate report. |
| SystemStatus.js | Legacy status/report structure; v2 partial status is not the identical report contract. |

Do not relabel old companions as v2 or synthesize a report. The next [S5f checkpoint](js-sdk-v2-s5-testhost-observations.md) adds the independent v2 settings and system-status manual observations. Other TestHost/negative helper cases still require the correct typed contracts and independent source/device evidence. Then separate legacy lab packaging without removing
active coverage or user's old installed examples. External Python/WebTango
AsyncFunction/remote SDK, RAW recordings/task routes and native gates remain
separate.

## Verification entry points

    node test/js-sdk-v2-bootstrap-test.mjs
    node test/js-sdk-v2-helper-qualification-source-test.mjs
    node scripts/check-js-sdk-contract.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native
    # Apple computer only:
    node scripts/check-js-sdk-runtime.mjs --require-apple

The Windows portable C++ fixture exercises case selection, strict UUIDs,
terminal worker retirement, exact status, cumulative license baseline and
malformed/wrong/stale/duplicate marker/header/summary refusal. Node runs the
actual five example sources in three simulated identities, negative fixture
data/clock/close paths, and separately verifies the generated package inventory.
The Apple gate also compiles the actual native CLI qualification header with
real Foundation/JSCore, the actual five examples, POSIX scratch file validation
and an injected local transport fixture (no actual daemon or phone connection).
Actual Apple Q1, iOS package qualification Q2 and device Q3 are separate.

## Final local evidence

Final local S5e Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers plus one diagnostic runner unit = 111/111 PASS, zero failed, exit 0, 384 seconds in a single complete pass. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed in 87.0 seconds with Node/source and 34 portable C++ suites. The standalone qualification policy also compiled with MSVC `/W4 /WX /EHsc`; actual canonical example Node positive/negative tests, package/import checker, generated inventory and exact frozen legacy CLI source guards passed. Canonical package source: 33 bundles, 87 files, 49,130 bytes, inventory SHA-256 `3a283900371bb681d89c17350baecee9cd7972424f2027c16df4ea56651cb737`. Apple Foundation/JavaScriptCore actual five-case/native client fixture, actual helper daemon, iOS package Q2 and device Q3 were NOT RUN on Windows.
