# S5f — Typed SDK v2 TestHost read-only observation companions

Base 00fda4b5 (S5e). This tranche adds two disjoint manual-only v2 TestHost
companions with equivalent typed observation fields. It does not replace
the independent Q3 ground truth runner, production package contents, older
script APIs or unrelated v1 qualification consumers. This document records the
S5f two-project checkpoint; [S5g](js-sdk-v2-s5-app-geometry-observations.md)
extends the same preparer to four projects with a new inventory hash.

## Why these two first

The actual shared native SDK v2 adapters in TLinkJSSettingsBindings.h and
TLinkJSStatusBindings.h use the **same** S2a/S1 typed native normalizers and
dictionary serializers as v1 (TLinkDeviceSettingsNative.h and
TLinkSystemStatusNative.h). V2 reads through device.settings.read() and
device.system.status(), not through a raw-task bridge. It retains the
read-only authorization/budgets and helper denial.

| Area | Native v2 evidence preserved |
|---|---|
| DeviceSettings | Read-only partial fields, two-sample brightness/LowPower provenance, 1e-6 brightness agreement tolerance, unavailable/inconsistent/null semantics, all unsupported volume/orientation/auto-brightness/timezone fields and write/verified/deviceQualified false. |
| SystemStatus | Partial non-atomic uncached OS/model/CPU, exact decimal uint64 RAM/storage, uptime, battery/LowPower, softwareVersion unknown, real source/unit fields. Unlike v1, all four service entries (springboard_bridge, streamd, tlinkautod, tlinkauto-jsd) are explicitly unknown/unverified/not_observed with null timestamp. No executing-peer inference. |
| Common | Payload schema/version 2, actual target native platform provenance from registered endpoint, monotonic exact integer time bounds (<500ms settings, <2000ms status); runtime.info v2 identity and run ID joined to payload platform. |

Neither companion uses TestHost app state, physical measurements, AX,
foreground changes, touch, clipboard, settings writes, shell, raw tasks,
battery monitoring toggles, other process probes or network. It queries only
the one already supported native observation. The separate report publication
uses existing explicitly declared storage.exists and create-only
storage.writeJSON. There are no provider, privilege, licensing, transport or
runtime-gate modifications.

## Source and manual staging

Source manifest/entry per case and a single shared ES5 module are preserved
in Qualification-JavaScript-v2/ outside the S0 v1 inventory, and outside
Examples-JavaScript-v2/ production resources. The source directories are not
runnable bundles until the offline prepare command creates complete projects:

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

Exactly two independent .tl projects, each native Rich apiVersion 2 with
runtime.info, one read-only observation, storage.exists and storage.writeJSON.
Each has the exact common module, fixed entry/manifest and a prepared
storage/qualification/README.txt. Eight files total, explicit fixed allowlist,
source preflight, bounded read, exclusive creation in a new local directory;
no overwriting, automatic retry or automatic device action. Source/file hashes
are printed as a deterministic inventory SHA-256. A partial newly-created
local output on error is not a completed suite.

Manually provision one complete .tl into an unused managed Scripts directory
on a separately authorized Rootfull/TrollStore device, then explicitly run it
native. Helper and missing required capability are refused before any module
executes; no alias fallback. This preparation tool does not install or run
anything, and the standard TestHost package and Python qualification runner
remain unchanged. These are not part of the 33 common production example
inventory nor the S5e helper suite.

The report path is fixed and versioned:

    DeviceSettings.tl/storage/qualification/testhost-device-settings-v2.json
    SystemStatus.tl/storage/qualification/testhost-system-status-v2.json

The script first checks storage.exists; existing output stops before the
observation. Native create-exclusive publication also rejects the race where
another writer creates the destination after the check. It validates only
bounded typed data, refuses private/extra fields, getters and malformed data,
and never stores opaque raw reply/error text, absolute paths or identifiers.
One successful receipt must match created, createExclusive, atomic, exact
ASCII report byte count and crashDurable=false; no ambiguous save is success.
An uncertain/malformed receipt or failure is not retried, removed, or claimed
to be saved. Use a fresh project for a fresh run; do not automatically delete
an earlier report.

## Report and offline review

A successful observation is always status PARTIAL, never PASS. It records
device_verified=false, qualification_complete=false, runtime_sha_verified=false,
testhost_ground_truth=not_observed and independent_comparison=pending.
The payload deviceQualified/runtime deviceQualified remain false; available
system fields having native verified=true mean getter-reported only, not
independent verification. Valid unavailable/unsupported/inconsistent fields
stay null/status, including if the whole sample is partial. Query refusal,
exception or contract contradiction may create a FAIL report with one fixed
error code and null payload, then the script throws. If required preflight,
cancellation/license or storage publication fails before completion there
may be NO report. Do not reclassify missing reports or old saved evidence as
success.

    node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json

The offline reviewer strictly reads a bounded regular single-link UTF-8
file (32 KiB), rejects BOM, duplicate decoded JSON keys, trailing/over-deep JSON
and schema, flag, precision, source, identity and payload contradictions.
It shares the same pure validation contract as the staged source. It does
not execute report contents, make a network call, inspect a device, attest
the runtime SHA or assert Q3; a structurally valid PARTIAL report exits 0 for
structure only (eligible_for_qualification=false), a valid FAIL exits 2,
malformed/unsafe input exits 1. Report hash is byte consistency, not a
signature. A report from a publication with uncertain terminal status still
requires separate operator review; it is not an execution receipt.

## Independent lab comparison remains required

For both reports record the exact candidate SHA/OS/runtime, actual authorized
lab device and operator-observed independent source/time. DeviceSettings:
compare brightness and LowPower with a separately authorized read-only
reference, retain null/inconsistent as such; do not toggle anything to make
the report easier to pass. An external change can occur between paired
samples; do not claim stable state/physical/atomic truth. A brightness
candidate setting mutation is a separate opt-in Q3 exercise and not related
to this companion.

SystemStatus: independently compare OS/model, CPU/RAM, fixed data-volume
total/free/available, uptime and already available battery/LowPower. Note
differences from APFS purgeable space or asynchronous reads; do not turn on
battery monitoring or fabricate unsupported available memory/runtime/peer
version. Use a separate actual TestHost/device qualification matrix for
physical UI/AX/input/capture/geometry/rotation and native run-stop evidence.
Neither companion is an independent TestHost app ground-truth observation.
Validation and local execution never promote Q3 or authorize production.

## Complete audit of seven historical companions

All old seven files under test-host/ and their existing checks remain
unchanged. The package builder copies native TestHost code/resources only;
the old companion scripts are explicitly manually provisioned. These two
new bundles do not replace v1 diagnostics, run-history or physical checks.

| Legacy companion (and dedicated regression) | S5f disposition |
|---|---|
| DeviceSettings.js / testhost-device-settings-test.mjs | Add independent equivalent partial v2 observation; preserve v1 raw schema/legacy report path. |
| SystemStatus.js / testhost-system-status-test.mjs | Add independent partial v2 observation with conservative all-peer unknown semantics; preserve v1 report/check. |
| AppQueries.js / testhost-app-queries-test.mjs | Typed app.running/info/list available native; original canHandleURL remains unsupported v2, no generic launch/probe substitute. Existing report privacy (no PIDs) and comparison preserved until scoped migration. |
| ScreenGeometry.js / testhost-screen-geometry-test.mjs | v2 screen.geometry live display/stored-frame metadata partial; original relies on AX ground truth and rotation/UI mapping. Separate truthful v2 geometry subset possible, not equivalent. |
| DescribeScreen.js / testhost-screen-describe-test.mjs | v2 screen.describe is bounded partial and privately captures/closes one frame; original requires reset/tap/AX and retained-frame A-to-B verification. Do not fake ownership/atomicity or recapture to mimic old case. |
| ClipboardInfo.js / testhost-clipboard-info-test.mjs | Metadata gate closed in v2; no content fallback; do not translate into clipboard reads/writes. |
| SmartWait.js / testhost-smart-wait-test.mjs | Real waitForElement/UI tree/tap/reset requires a qualified AX provider; S4g blocked, predicate wait is not equivalent. Keep host runner SKIP until external actual evidence as before. |

The 21 old Rootfull example projects, eight old helper CLI regression cases,
and S5e five read-only Core probes remain separate. No provider/legacy
runtime, RAW/TCP/controller, native TestHost, helper server or production
packaging logic is altered.

## Tests and continuation

    node test/js-sdk-v2-testhost-observations-test.mjs
    node scripts/check-js-sdk-contract.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native
    # Actual Apple host only:
    node scripts/check-js-sdk-runtime.mjs --require-apple

Both the existing TestHost Q0 checker and the strict SDK gate exercise the new Node fixture. It stages actual project bytes, runs the actual shared ES5
SDK bootstrap and module loader in two simulated native identities with
controlled observation/storage providers. It exercises positive/unknown
values, precise uint64 thresholds, impossible samples, false provenance,
unexpected/private data/getters, disabled battery, denied/helper preflight,
failure report, existing destination, race/uncertain/malformed write
receipts and offline reviewer faults (duplicate, BOM, over-depth, over-size,
hardlink and no-overwrite). It tests the code paths, not a device result.

The Apple gate additionally stages these exact projects into private scratch,
compiles actual shared Foundation/JSCore bootstrap and native serializers
with controlled endpoint fixtures, and exercises real create-exclusive
storage transaction for both partial and explicit failed observations,
rerun rejection and helper gate. It is still a component fixture, not actual
iOS package/device ground truth.

Next S5g may cover a narrowly scoped app-query or geometry observation with
explicit unsupported/independent evidence, rather than declaring all seven
migrated. Keep clipboard/AX/retained-frame and actual legacy checks until
their equivalent typed contracts and device evidence exist.

## Final local evidence

Final local S5f Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 381 seconds in one pass. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed Node/source and the required portable C++ suites. TestHost Q0 state C++ (over 100,000 transitions), 25 runner/20 evidence Python tests, old SmartWait/S1/S2a and the staged two companion fixtures passed. The new lab inventory contains two bundles/eight files, SHA-256 9e9df533e1dbc2d689caa6c62a9de3b05d66b73921721369a2fa44d3125e2741. No actual Apple Foundation/JavaScriptCore, iOS/TestHost package, physical device or independent comparison was executed here.
