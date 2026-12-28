# S5g — Typed SDK v2 AppQueries and live ScreenGeometry observations

Base a092a7e4 (S5f). Extend the same dedicated, manually prepared TestHost lab
source tree to four independent SDK v2 native Rich bundles. This is the
S5g four-bundle checkpoint; [S5h](js-sdk-v2-s5-describe-observations.md)
extends the same offline preparer to six bundles with a new inventory hash. No production
runtime, provider, license, helper, transport, native TestHost, app packages,
external controller or device gate changes. The seven v1 companion source
files and their dedicated checkers remain byte-for-byte unchanged.

Post-P3a: the current ScreenGeometry lab/reviewer includes the additional
eight exact metadata fields described in [P3a](js-sdk-v2-p3-coordinate-contract.md).
The original S5g data below is a historical checkpoint, not the current
live-display shape. Bare frame IDs, arbitrary generation claims and unverified
mapping remain rejected.

## Actual typed subset and independent gaps

| Case | v2 operation and evidence | Deliberate gaps |
| --- | --- | --- |
| AppQueries | `device.app.running({limit:64})`: strict `app_running_v2` typed response from A2 binding; validate each bounded, unique and sorted bundle/PID, unknown state, exact schema/provenance/counters and monotonic <2000ms after P2 bulk-only ceiling adjustment; persist only a counts/flags projection. | No app identity or executable details stored, no foreground inference, URL handler not run (v2 unsupported), no complete inventory or absence claim. No launch/kill/openURL/fallback. |
| ScreenGeometry | `device.screen.geometry()`: exact v2 `liveDisplay` schema from S4c/G1; independent UI/reference point and integer native-pixel sizes, scale/nativeScale, exact source and monotonic <2000ms. | No capture, stored-frame query, conversion, AX/marker ground truth, rotation or proof of orientation, UI-to-pixel transform or stability. Null capture sizes and false verification flags enforced. |

AppQueries provider `TLinkJSAppBindings.h` intentionally returns only
`bundleId,pid,state:'unknown'` per candidate. Validate the native ASCII
bundle grammar (1..255 characters, no leading/trailing or repeated dots),
integer PID 1..INT32_MAX, unique sorted bundle IDs and unique PIDs; 0..64
items, 0..1024 rejected/ambiguous and sum <=1024. Truncation can be true below
64 if the upstream bounded candidate buffer overflowed. A successful zero
observation is partial, not evidence of absence. Reject any additional or
missing provider field. Raw candidate identity is ephemeral and is **never**
written to the report or logs; no names, PIDs, executable detail, paths,
raw response or errors are emitted. The stored projection has the explicit
schema `app_running_summary_v2`, providerSchema `app_running_v2`, itemCount,
rejectedCount, ambiguousCount, truncated, original conservative provenance,
warnings and time bounds, `urlHandler:'not_run_unsupported_v2'`,
`foreground:'not_observed'`. Review validates only this bounded projection,
not a reconstruction or external verification of the original inventory.

Geometry provider `TLinkJSScreenBindings.h` returns only live-display
`screen_geometry_v2`, with three separate sizes from UIScreen.mainScreen,
point versus native pixel provenance and independent scales within 1..8.
Strictly positive finite sizes <=32768; native pixels must be integers with
area <=16,777,216. No size/aspect formula asserts orientation or mapping.
`capturePixels/capturePoints:null`, `orientation:'unknown'`,
`orientationSource:'unavailable'`, `uiMapping:'unsupported'`,
`pixelsVerified/rotationTracked/contextStable/verified/deviceQualified:false`
and `atomic:false` are mandatory. Equal endpoint samples are not proof of
intermediate stability. Extra frame IDs/generation or mapping flags reject.

Neither payload has an embedded platform (unlike S5f settings/status); report
`runtime.info()` identifies the current API v2 native platform/run, not
independent artifact SHA, TestHost state or device provenance. Runtime's
existing typed native provider owner/gates remain responsible for admission.
No query is attempted on helper or if required manifest capability is denied.

## Preparation and local structural review

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

The same offline command now stages four complete projects, 16 files; SHA-256
of the canonical source inventory is
`ccc18443b31109c9cc1dba0b285ec01dc0ed8a308fe596febb98eaa3dbfb1779`.
The directory must be new. No package inclusion, install, import, device
connection, execution, write-outside-the-project or automatic retry. Existing
project/report bytes are never overwritten. Historical S5f inventory hash
belongs to its prior two-case commit, not this expanded set.

Manually provision fresh projects for an authorized lab only. Each uses
required runtime.info, only its single observation capability, storage.exists,
and storage.writeJSON; no raw tunnel. The new report paths are:

- `AppQueries.tl/storage/qualification/testhost-app-queries-v2.json`
- `ScreenGeometry.tl/storage/qualification/testhost-screen-geometry-v2.json`

Existing DeviceSettings and SystemStatus paths remain unchanged. Once a
report exists, use a different fresh project for a new authorized observation.
The native create-exclusive API requires an exact receipt. Provider failures
write bounded stable FAIL reports, then throw; failed or uncertain publication
does not retry or claim success. No raw diagnostic or candidate identifier in
logs.

    node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json

Same strict bounded local JSON reader, duplicate keys/depth/file/link checks
and report validation. Structural PARTIAL exit 0, valid observation FAIL exit 2,
invalid report exit 1. No outcome states are Q3: `device_verified:false`,
`qualification_complete:false`, `runtime_sha_verified:false`,
`testhost_ground_truth:'not_observed'`, `independent_comparison:'pending'`,
`eligible_for_qualification:false` in review.

## Legacy evidence remains necessary

AppQueries.js retains its separate legacy local running and unsupported
canHandleURL test; app.running v2 is a subset and omits executable strings.
ScreenGeometry.js retains TestHost foreground AX/state plus stored actual
capture dimensions, normalized center conversion, immutable frame geometry,
unknown orientation/mapping rejection and marker/rotation SKIP. The live
v2 observation cannot substitute for that test or independent device parity.
Keep ClipboardInfo (metadata gate), DescribeScreen (actual marker/state and
owned-frame OCR), SmartWait (AX, timeout and cancellation), DeviceSettings and
SystemStatus historical v1 evidence. Nothing in S5g makes previously denied
capabilities available.

Independent authorized Q3 comparison of app count/status requires approved
same-time corroboration (do not export personal app identity), record exact
source SHA/build/runtime/OS and explicitly account for partial/truncated
observations. Geometry needs independent TestHost viewport/readings and
orientation/scale matrix; report only observations actually independently
compared, without deducing screen mapping from aspect ratios. Existing
Q1/Q2/Q3 workflow and release criteria remain separate.

## Local implementation checks

The shared Node fixture runs the actual staged four entry modules through
the existing ES5 SDK bootstrap/module loader on two controlled native profile
identities. It covers the original S5f checks, 64/0 app counts, privacy/unknown
state, Unicode/limits, duplicate identities, counter/clock errors, malformed
geometry and false-mapping/capture fields, fractional independent point
sizes, scale/pixel edge bounds, accessors not invoked, stale reports, helper and
capability denial, backend/write errors, exclusive output and strict offline
report review. The Apple-only component fixture stages the same actual lab
bundles and calls real Foundation/JSCore serializers and native create-only
storage through controlled App/Device endpoints for each profile, success,
failure, rerun refusal and helper denial. This component is wired in existing
strict Apple SDK checker; Windows execution cannot prove Apple runtime,
package or device behavior.

## Final local evidence

Final local S5g Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 422 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 95.0s; TestHost Q0 PASS in 7.5s. Focused A2 core/backend (100k transitions and 80k concurrency each), G1 (1.92M transforms and 80k concurrent observations), TestHost state (100k transitions), 25 runner/20 evidence Python cases, legacy A2/G1 companions and actual staged four-bundle Node fixture all PASS. The lab inventory is four projects/16 files, SHA-256 ccc18443b31109c9cc1dba0b285ec01dc0ed8a308fe596febb98eaa3dbfb1779. All native runtime, legacy companion, production example, workflow, external transport and TestHost Q2/Q3 runner code unchanged. Apple Foundation/JavaScriptCore, iOS package/TestHost build, independent comparison and physical device were NOT RUN here.
