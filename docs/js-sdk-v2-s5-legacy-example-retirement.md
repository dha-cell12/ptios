# S5d - Retire the production TrollStore v1 example producer

Later retirement: Rootfull v1 packaged JS examples, TrollStore compatibility
source scripts and old TestHost JS entry files have now moved out of product/
active script paths into the byte-pinned `test/fixtures/legacy-js-v1/` archive.
Only v2 JS examples ship. Existing device data and independent native/RAW/
controller APIs remain untouched. See [current test runbook](sdk-v2-test-runbook.md).
The source locations below describe the historical S5d checkpoint.

Base d5820a68 (S5c); native Codex checkpoint complete, branch codex/consolidate-legacy-implementations.
Clean break: no user production JS scripts need migration, but independent
controllers, native APIs, and actual qualification fixtures still have callers.
This tranche removes one proven live producer and its package resources.
It does not retire all runtime aliases, grant capabilities or claim Q1/Q2/Q3.

## Current user path

- In Rootfull/TrollStore, create new projects with the canonical shared v2 template.
- In the managed Scripts root, choose Add, then Import SDK v2 Examples and confirm.
  This is the existing S5b exclusive 33-bundle import, no auto-run or overwrite.
- On TrollStore opening Scripts no longer creates Compatibility Tests.
  The old Compatibility Suite menu, seed state, legacy manifest writer,
  dead alternate demo and compatibility copy loops are removed.
- New Script and Demo Script still call the same v2 template; no legacy fallback.
  Existing user files/folders, including older Compatibility Tests or recordings,
  are **not** deleted, modified, relabeled, automatically executed or reimported.

The old app resource is no longer included by either Theos or the aggregate
embed step. The existing cleanup is limited to the package staging app, not
to a device Scripts directory. Staging/extracted TIPA verification refuses
CompatibilityExamples (including case variants and links) rather than reading
or merging it. The CI archive path check fails if a legacy resource is listed.
The exact S5a v2 inventory remains 33 bundles / 87 files, including 6 auto and
27 native-only. No change to pairing, license, device, helper or runtime policy.

## S5d caller audit (actual source before change)

Coverage: enumerated Git tracked JS/manifest/package/UI/Makefiles/workflows;
followed device binding/bootstrap evaluation selectors, JS-generated strings,
script creation/entry resolution, task19/20, record/replay, scheduler/autolaunch,
helper client/direct CLI, all fixed JS fixture roots, and external controller
entrypoints. The S0 machine-readable 42-file source map remains locked,
including 103 Root in-process, 113 TS, 75 helper binding names. Direct call
counts cannot prove dynamic property access or arbitrary out-of-repository
callers are absent. No binding or provider is marked retirement-authorized.

| Consumer / actual source | S5d disposition |
|---|---|
| Root native JS loader: pccontrol/ScriptPlayer.xm TLinkJSSDKRequested and RAW branch, pccontrol/jsruntime/TLinkautoJSRuntime.mm native/helper selection, TLinkJSRuntimeCore.mm legacy bridge, console/module/helper/SmartWait preludes | Preserve live legacy route, independently gated strict v2 route. |
| Root helper: tlinkauto-jsd/TLinkJSHelperServer.mm runSessionId / runScriptDirectAtPath, manifest/bootstrap vs apiVersion 1 dictionary, console/module/TouchProfile; tlinkauto-jsd/main.mm --client-run-regression and --examples-root | Real legacy CLI qualification suite still selects named bundles and verifies result markers/states. Do not weaken or silently repoint old CLI. |
| Root templates: TLinkauto/TLinkauto/ScriptManagement/AdderPopOverViewController.m, shared/jsruntime/TLinkJSBundleTemplate.h | Already canonical v2, S5b import unchanged. |
| Root package legacy examples: layout/var/mobile/Library/TLinkauto/scripts/examples (21 v1 manifest bundles, 23 JS files incl. modules) | Retained because the actual helper regression and device smoke tools still expect them. Future separate test-only migration must not remove user files on package upgrade. |
| TrollStore creation: stream-app/app/ScriptsViewController.mm historical viewDidLoad / seedCompatibilitySuiteIfNeeded / installCompatibilitySuite / writeCompatibilityScriptAtPath | Removed active v1 producer. Current UI only creates v2 template or explicit canonical import. |
| TrollStore old source: stream-app/app/CompatibilityExamples (12 JS files); app/Makefile and stream-app/Makefile old resource copy | Source retained exclusively for frozen/local lab qualification; excluded from production TIPA. No duplicate shipping. |
| TrollStore JS runtime: stream-app/streamd/POCSocketServer.mm TLinkHandlePlayScript / TLinkConfigureScriptContext / run loop | Existing legacy user/lab route remains, sdkV2 uses distinct strict bootstrap. No generic task fallback for v2. |
| S5c native recorded RAW: TLinkRecordedArtifact.h and TLinkRecordedReplayTroll.inc; Root pccontrol/Record.xm/ScriptPlayer.xm, shared/TLinkRawPlayback.h | New TS recordings no generated JS. Old saved script/RAW, Root counted RAW and task10/14/15/19/20 contracts unaffected. |
| Root scheduler/Task19: Scheduler.xm -> Play.xm -> ScriptPlayer.xm; TrollStore TLinkSchedulerTimerFired / TLinkRunAutoLaunchEntries -> TLinkHandlePlayScript | Use selected existing project path; no own JS generator. Preserve scheduling, license and run ownership. |
| TestHost: AppQueries.js, ClipboardInfo.js, DescribeScreen.js, DeviceSettings.js, ScreenGeometry.js, SmartWait.js, SystemStatus.js | Seven v1 fixture files; some intentionally exercise legacy report writes, AX/UI and metadata gates which v2 does not implement. Keep evidence; do not migrate to fake coverage. |
| Test-TLinkSmartWaitV1.ps1 / Test-TLinkRunHistoryV1.ps1 / Test-TLinkEventChannelV1.ps1 | Root defaults unchanged. An authorized TrollStore v1 smoke requires a separately provisioned explicit -ScriptPath; capability-only/status/cancellation paths remain unchanged. |
| WebTango IDE AutomationIdeApp.tsx and services/scriptRuntime.ts / tlinkautoSdk.ts, browser AsyncFunction, Python client, Rust relay, tlinkauto-binary SocketServer, WireProtocolParser, external Task IDs and H264 | Separate asynchronous remote SDK/controller/RAW/native consumers; same name does not imply local JS alias. No transport or behavior changes. |
| Example-Scripts/ Python/RAW, device UI boot/play/shortcut and helper/admin/license/native backend | Independent source/transport/selection or protected policy, not auto-generated JS v1 templates. Retained. |

The 12 old TS files are inside their original source directory only to retain
exact S0 and historical SmartWait/run-history evidence; the package verifier
and current UI tests now independently assert that they are not shipped or
auto-created. No Q1 native evidence is replaced by an old source hash.
The S5d inverse restores only the reviewed UI delta with full before/current
SHA-256, and feeds older S5b/S1/M1b comparisons. Unrelated edits fail.

## Explicit offline legacy lab fixture workflow

If testing the actual historical v1 interfaces on a separately authorized
lab device, prepare fixtures in a new local directory (not the device root):

    node scripts/prepare-trollstore-v1-lab-examples.mjs ./new-v1-lab-fixtures

This produces 12 .tl bundles from the fixed checked-in JS byte sources with
the historical apiVersion 1 manifest/info.plist. It refuses an existing
output root and unsafe source/parent, writes exclusively and never auto-installs
or runs. A partial local output on error is not a completed suite. It is
not a signed package, installation tool or permission grant.

If a lab case requires a fixture, separately provision that exact .tl project
through your authorized lab workflow into an unused device project folder.
Then pass its explicit absolute managed-script path with -ScriptPath and
the existing opt-in -RunSmoke, -RunFailureSmoke or -RunScriptSmoke. For example,
09 Smart Wait.tl is the Smart Wait fixture; 10 Failure Evidence.tl is the
intentional failure/event fixture. Do not execute unrelated lab bundles
without reviewing their individual effects and lab authorization.
No firmware/device, CI dispatch or remote operations performed in S5d.

## Gates and next step

    node test/js-sdk-v2-examples-legacy-retirement-test.mjs
    node scripts/check-js-sdk-contract.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native
    # Actual Apple environment only:
    node scripts/check-js-sdk-runtime.mjs --require-apple

The new regression verifies no active v1 producer, exact history, all 12
fixture byte/payload mappings, explicit path guards, no overwrite/link
behavior and legacy-free staging/verification including stale TIPA trees.
CI still syntax-checks the historical source fixtures and validates the
canonical package inventory. No gate is weakened.

The next [S5e checkpoint](js-sdk-v2-s5-helper-qualification.md) adds a separate explicitly chosen v2 helper CLI qualification suite for the common read-only Runtime/StorageRead/StorageHandle/SystemInfo/Wait projects. Equivalent coverage of the legacy-only cases remains pending. Keep
Root old fixture layout, helper v1 routes and actual v1 TestHost fixtures until
that independent migration has evidence, not merely matching method names.
[S5i](js-sdk-v2-s5-negative-capability-qualification.md) re-audits the
42-file legacy source inventory and verifies that unimplemented registry
capabilities remain closed; it does not remove retained tests. After removing
all producers and independently qualifying the retained tests, audit dynamic
and public legacy entry consumers before removing the runtime/alias routes.
Apple Foundation/JavaScriptCore, actual iOS package build and device Q3 are
separate evidence gates, with S4g AX still independently blocked.

## Final local evidence

S5d final Windows/VS 2019 MSVC x64 implementation regression: 110 official manifest checkers plus the diagnostic-runner unit = 111/111 PASS, exit 0, 392 seconds; the strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) completed in 83.1 seconds including the actual source/Node and 33 portable C++ suites. The first immutable pass was 110/111 (305 seconds); its only failure was the historical mutation guard diagnostic label, which correctly rejected a changed source but omitted the existing `SDK v2 adoption` text. The full hash and unrelated-change assertions remained intact. Targeted historical adoption and S5b/S5d fixtures passed before the final full run. All three real PowerShell opt-in TrollStore smoke entrypoints rejected absent `-ScriptPath` before any network call. Apple Foundation/JavaScriptCore, actual iOS package builds/qualification and device tests were NOT RUN on Windows.
