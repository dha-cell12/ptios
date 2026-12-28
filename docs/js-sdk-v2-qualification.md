# SDK v2 implementation and qualification checkpoint

Design: [clean-break plan](PTIOS-JavaScript-SDK-v2-Rootfull-TrollStore-Clean-Break.md).
Contract/evidence: [SDK v2 contract](js-sdk-v2-contract.md).

Current test entry point: [SDK v2 test runbook](sdk-v2-test-runbook.md).
It generates the exact 8-artifact / 330-example / 100-lifecycle matrix and
separate PC/Apple/manual-device evidence. The v1 JS example sources described
in older checkpoints below are now isolated under `test/fixtures/legacy-js-v1/`;
they are absent from the product layout/app/TestHost script directories.
The historical tables below retain their checkpoint dates/counts; they are
not a current device/build PASS or a claim that all legacy runtime routes retired.

| Tranche/gate | State at this checkpoint | Evidence |
|---|---|---|
| S0 | Implemented | Registry, complete 103/113/75 mapping, reasons, caller locations, independent consumer/permission retain list. |
| S1 components | Source implemented; Apple execution pending | Strict native bundle admission, shared bootstrap/console/module factory, fresh caches, monotonic millisecond sleep and native argument revalidation. |
| S1 runner integration | Staged v2 routes wired; full exit pending | All three runners use one bootstrap. Runtime/module/sleep are common; S2c adds Root/TrollStore native touch. V1 paths remain for unmigrated callers. |
| S1 project creation | Source implemented | Both UIs use one v2 template and entry truth. Existing compatibility imports remain explicitly v1; common `Runtime.tl` example added. |
| S2a touch components | Source implemented | Typed ES5 methods, native decoder and local planner/executor with owner/lease cleanup. |
| S2b input admission | Source wired; native execution pending | One process broker covers both numeric injectors and the diagnostic digitizer path; current-source contention fixtures added. |
| S2c native dispatch | Root/TrollStore providers source wired | Numeric endpoints register during touch initialization with policy, caller stop, ceilings and dispatch outcomes. Portable C++ fixtures executed; Apple/iOS pending. |
| S2d helper touch RPC | Source wired | Typed operation/batch through a single replay-reserved owner request, 5s transport window, owner/session/run and geometry checks. Portable C++ fixtures executed; Apple actual runner/device pending. |
| S2e system.info | Shared provider source wired | Local Foundation OS/CPU/physical-memory schema, uint64 decimal bytes, native validation, cooperative deadline/stop and terminal closure. Common example and Node matrix added; current Apple Foundation/JSC execution pending. |
| S2f app.running | Root/TrollStore native source wired | Existing licensed A2 provider, partial observations only, 1–64 items, shared admission caps, P2 bulk-only 2000ms cooperative ceiling clipped by parent deadline, and stale/closed/revoke checks. Helper remains unsupported; Apple/device pending. |
| S2g app.info | Root/TrollStore native source wired | Task-33/automation gates, bounded UTF-8 nullable metadata and repeated primary registration checks. Node/native C++ PASS; actual Foundation/Darwin/JSCore and device execution pending. |
| S2h app.state | Root/TrollStore native source wired | Task-32/automation gates, requested primary registration, repeated PID/birth/executable checks. Positive observation or explicit unknown; no absence/foreground inference. Apple/device pending. |
| S2i app.list | Root/TrollStore native source wired | Task-53/automation gates, sorted bounded partial registry, dedup/conflict checks and selected registration rechecks; P2 bulk-only 2000ms cooperative ceiling clipped by parent deadline. No process dependency. Apple/device pending. |
| S2j system.battery | Root/TrollStore native source wired | Task-25/automation gates, read-only UIDevice observation, explicit null unknowns, percent units, shared S1 admission and run/endpoint/revoke checks. Helper unsupported; Apple/device pending. |
| S2k screen.size | Root/TrollStore native source wired | Actual G1 sampler, repeated valid native-display observations, independent metadata support, shared Device lifecycle/admission and task-25/automation gates. Capture/orientation unverified; Apple/device pending. |
| S2 exit | Outstanding | Typed app/device providers and actual Apple runner/build/device/legacy-contention evidence still required. |
| S3 | Outstanding | Opaque native-backed frame/image/file objects and descriptor-bounded storage adapters still required. |
| S3a predicate/app waits | Shared source implemented | One ES5 factory, strict timing, private monotonic clock, clipped sleeps, error/exception propagation and nested deadlines. wait.app retains app.state gates; helper app wait unsupported. Owned visual resources and Apple/device evidence pending. |
| S3b read-only storage | Shared source implemented | readText/readJSON/exists reuse the pinned bundle reader, strict paths, 512KiB inputs, metadata-only existence, hard-link/symlink/type refusal, retained chain recheck and bounded depth before JSON parsing. Writes and Apple/device evidence pending. |
| S3c FileHandle read-only | Shared source implemented | Pinned descriptor adoption in the legacy engine, frozen run-private 32-slot owner table, 512KiB read/line, seek/tell/idempotent close, identity/revoke checks and terminal cleanup. Writable modes, visual resources and Apple/device pending. |
| S3d create-only storage | Shared source implemented | Manifest intent, managed root/owner checks, 512KiB text/JSON, 32 attempts/run, private stage + one exclusive Darwin publication, exact bytes, known existing refusal and uncertain postcommit results. Overwrite/remove/writable modes and Apple/device pending. |
| S3e owned capture/FrameHandle | Root/TrollStore native source wired | One typed native capture, manifest intent and existing script+automation gates, actual BGRA/RGBA metadata, 3 leases/run, exact owned close/expiry/terminal cleanup. Helper, image and frame vision methods remain unsupported; Apple/device pending. |
| S3f stored-frame RGB picks | Root/TrollStore native source wired | Exact owner/TTL/live store verification; integer frame-pixels; one or up to 512 ordered RGB samples, no conversion, pixel copy, recapture or helper RPC. Apple/device pending; remaining vision/image deferred. |
| S3g bounded findColor/isColors | Root/TrollStore native source wired | Explicit contained integer frame ROI and RGB deviation, first row-major step 1..1024, dense 512-point all-match, max 8Mi samples, TTL/live identity and terminal stop for match/miss/false. Apple/device pending; multi-color/image/remaining vision deferred. |
| S3h owned color wait | Shared Root/TrollStore native composition | One fresh owned frame per observation, close before sleep/recapture, stop/deadline recheck before scan, explicit dependency intent and immediate typed/cleanup failures. Helper unsupported; Apple/device pending. |
| S3i owned multi-color | Root/TrollStore native source wired | Signed offset patterns, full candidate-footprint prevalidation, 512-point/8Mi comparison limits, shared legacy BGRA/RGBA kernel and existing owner/TTL/live-store/gates. Helper unsupported; Apple/device pending. |
| S4 | Outstanding | Runtime capability snapshots/preflight and proven Rich subset still required. |
| S4a system.status | Root/TrollStore native source wired | Direct S1 sampler/formatter reuse, partial/null fields, decimal uint64 bytes, all peer services unobserved, checked final battery and shared Device/S1 lifecycle/admission. Helper unsupported; Apple/device pending. |
| S4b settings.read | Root/TrollStore native source wired | Direct S2a read-only sampler/formatter, paired brightness/power observations, explicit unsupported/inconsistent fields, closed setters, shared S2a admission and 500ms/run gates. Helper unsupported; Apple/device pending. |
| S4c screen.geometry | Root/TrollStore native source wired | Direct G1 live sampler, separate UI/fixed/native units, repeated field/generation agreement, explicit unknown capture/orientation/mapping, shared Device/S1 admission and run gates. No frame query/transform; helper unsupported; Apple/device pending. |
| S5a common example packaging | Source wired; local package fixture PASS | One canonical 33-bundle suite, fixed package-owned destinations, exact extracted DEB/TIPA comparison, no overwrite/import/start; actual Q2 pending. |
| S5b explicit example import | Rootfull/TrollStore UI and shared native source wired | Compiled exact source SHA-256 inventory, fixed source and managed root, private no-overwrite atomic publish, no task44 or automatic run. Rootless/RootHide import unsupported; Apple/runtime/device pending. |
| S5c new native recorded RAW | TrollStore recorder/replay source wired | Fresh canonical counted RAW (fixes previous missing count), exclusive owned artifact, strict marker/POSIX parse, 20-finger private native broker, microsecond speed and ownership cleanup. Existing files/JS/Root RAW/TCP retained; Apple/device pending. |
| S5 exit | Outstanding | Audit final legacy JS retirement/old saved artifacts, actual Apple native/build/device qualifications; dynamic bootstrap import and S4g AX/other blocked providers not falsely migrated. |
| Q0 components | PASS on Windows/Node | Contract, arguments, actual ES5 module/bootstrap code, same on-disk example across three simulated identities, exact inverse/source-wiring gates. |
| Native C++ SDK fixtures | PASS on Windows MSVC | Visual Studio 2019 BuildTools x64 enabled; `check-js-sdk-runtime.mjs --require-native` now executes twenty C++ executables, including owned FileHandle, publication fencing, frame leases/RGB/scans/multi-color, partial status/settings and live geometry lifecycle. Actual Darwin providers and iOS behavior remain pending. |
| Q1 components | NOT RUN locally | Requires macOS Foundation/JavaScriptCore and Clang; CI is wired, not dispatched. Includes registered default-native endpoint, revoke/missing-client/terminal fixtures with fakes. |
| Q1 actual three runners | NOT RUN | Production v2 branches are source-wired, but full actual runner execution has not run on Apple. |
| Q2 Root/helper and TrollStore observe/enforced packages | NOT RUN | No exact-candidate Apple builds or artifacts produced. |
| Q3 iPhone ground truth/performance/resource matrix | NOT RUN | No device actions taken. |

The completed S2d Windows regression ran 110 independent workflow checkers and the diagnostic runner test. First pass 109/111 successful; both historical-comparison failures were fixed and reran successfully (see [S2d](js-sdk-v2-s2-helper-touch-rpc.md)). Current Root/TrollStore injector C++ fixtures also PASS. Apple-only checks were not run.

The [S2e system.info continuation](js-sdk-v2-s2-system-info.md) passed the SDK
contract and runtime gates with VS 2019 x64: Node/source checks and all five
C++ executables. Its added Foundation/JSCore tests remain NOT RUN on this
Windows host. This targeted run does not replace the full S2d regression or
the actual Apple runner/package/device matrix.

The S2f continuation also passed the SDK contract/Node/source gates and the
six-executable native runtime gate with VS 2019 x64. Existing A2 portable
identity, backend-join and TestHost companion cases passed through
`check-app-queries-safety.mjs`. A new Apple fixture compiles the current Root/
Troll registration blocks and exercises the actual SDK in JSCore with a
controlled provider. Those Apple portions are NOT RUN on Windows. This adds
one partial Rich query, not completion of the Core app-provider tranche.

The [S2g app.info continuation](js-sdk-v2-s2-app-info.md) passes SDK contract,
Node/source and seven C++ runtime executables on Windows MSVC, plus the
existing A2 portable/TestHost checks. New Apple fixtures exercise the actual
registration reader against owned fixture files and the SDK in JSCore with
controlled callbacks. Those Apple fixtures are wired and NOT RUN locally;
Core app/device completion and Q1–Q3 remain open.

The [S2h app.state continuation](js-sdk-v2-s2-app-state.md) passes SDK contract,
Node/source, all eight C++ runtime executables and existing A2 portable/
TestHost checks on Windows. The Darwin fixture uses owned registration files
with controlled PID/process callbacks; JSCore exercises the actual current
registration blocks with a controlled provider. Those Apple portions are
NOT RUN locally. Actual kernel/device observations and complete Core parity
remain pending.

The [S2i app.list continuation](js-sdk-v2-s2-app-list.md) passes SDK contract,
Node/source and nine C++ executables on Windows MSVC, plus existing A2
portable/TestHost cases. Apple fixtures now cover actual registry collection
against owned registrations and controlled workspace/proxy classes, and SDK
JSCore with controlled callbacks. Those Apple portions remain NOT RUN locally.

The [S2j battery continuation](js-sdk-v2-s2-battery.md) passes SDK contract,
Node/source and ten C++ executables on Windows MSVC, plus existing A2 and S1
system-status portable/companion checks. Apple fixtures use the current native
registration blocks with a UIDevice double and actual shared SDK/JSCore;
those Apple portions are NOT RUN locally. Monitoring writes are never requested
and unknown values never imply an empty battery or unplugged device.

The [S2k screen.size continuation](js-sdk-v2-s2-screen-size.md) passes SDK
contract, Node/source and eleven C++ executables on Windows MSVC. Existing G1,
S1 and A2 portable/TestHost gates also pass. The Apple fixture uses controlled
UIScreen objects with the actual G1 sampler and current native registrations;
it is NOT RUN locally. Native-display dimensions do not establish capture
mapping or orientation. Q1–Q3 and S2 exit remain outstanding.

The [S3a wait continuation](js-sdk-v2-s3-waits.md) passes SDK contract,
Node/source and eleven existing C++ fixtures on Windows MSVC, plus the retained
Smart Wait v1 regression. The actual shared ES5 wait and on-disk examples run
against controlled clocks/providers. Native-clock JSCore and current-registration
app wait fixtures are wired but NOT RUN locally. S3 resources/storage and visual
waits, S2 exit, Apple runner/build/device gates and S4–S5 remain open.

The [S3b read-only storage continuation](js-sdk-v2-s3-storage-read.md) passes
SDK contract/Node/source, eleven existing C++ fixtures and portable/source
FileHandle regressions on Windows. Those C++ fixtures do not execute Foundation
storage. A new actual POSIX/Foundation/JSCore fixture is wired into Q1 and NOT
RUN locally. Writable storage, visual owned handles, full runners/builds and device
qualification remain outstanding. The [S3c FileHandle continuation](js-sdk-v2-s3-file-handle.md) passes shared ES5 and all twelve C++ executables on Windows MSVC plus the retained FileHandle checker. Actual Foundation/POSIX/JSCore FileRun tests are wired and NOT RUN locally.

S3c full Windows regression: 110 manifest checkers plus the diagnostic runner unit test, **111/111 exit PASS** in one pass (331s), no retries. Apple-only tests and actual iOS runs/builds remain NOT RUN. See [S3c](js-sdk-v2-s3-file-handle.md).

S3d full Windows regression: **111/111 exit PASS** for the 110 independent workflow checkers and diagnostic runner unit in one pass (430s), no retries. SDK runtime executed thirteen C++ fixtures. Actual Darwin exclusive writer, Apple Foundation/JSCore and iOS build/device remain NOT RUN; see [S3d](js-sdk-v2-s3-storage-create.md).

S3e Windows regression: the single full suite ran 109/111 PASS (321s), with two historical source-check failures (C1b inverse error label and G1 legacy scale assertion). Both exact checks were preserved/fixed; subsequent **12/12** focused final-tree checkers passed (100s), including both failures, SDK (14 C++ executables), TrollStore frame/OCR, D1, A2b2, native budget, touch, modern image, RAW playback and contract. No second full suite and no Apple execution are claimed. See [S3e](js-sdk-v2-s3-frame-capture.md).

S3f full Windows regression: **111/111 exit PASS** (323s) in one pass on the final production/fixture candidate: 110 independent workflow checkers plus diagnostic runner unit, zero failures/retries. SDK runtime executed 15 native C++ fixtures, including stored BGRA/RGBA RGB picks; retained 61 operations and 103/113/75 legacy bindings. Apple-only Foundation/JSCore and actual iOS build/device Q1/Q2/Q3 NOT RUN locally. See [S3f](js-sdk-v2-s3-frame-colors.md).

S3g full Windows regression: **111/111 exit PASS** (334s) in one pass on the final production/fixture candidate: 110 independent workflow checkers plus diagnostic runner unit, zero failures/retries. Strict SDK native ran 16 C++ executables including the bounded BGRA/RGBA scan, and the identical FrameSearch example passed both simulated native identities. Retained 61 operations and 103/113/75 legacy binding inventory. Apple-only Foundation/JSCore and actual iOS build/device Q1/Q2/Q3 NOT RUN locally. See [S3g](js-sdk-v2-s3-frame-scan.md).

The [S3h owned color wait continuation](js-sdk-v2-s3-color-wait.md) passes SDK
contract/Node/source, sixteen retained C++ fixtures and targeted Smart Wait v1,
modern image/color and TrollStore frame lifecycle regressions on Windows. It
executes the actual ES5 composition and common example with controlled native
hosts. Current Root registration/controlled TrollStore JSCore lease-cleanup
fixtures are wired and NOT RUN locally; no new Apple/device PASS is claimed.

The [S3i multi-color continuation](js-sdk-v2-s3-multi-color.md) passes SDK
contract/Node/source, seventeen C++ executables and targeted modern image/color
and TrollStore frame regressions on Windows. It adds an independent scalar
oracle and a common multi-color example in both simulated native identities.
Current Root/TS native-store and JSCore fixtures are wired and NOT RUN locally;
earlier historical source hashes remain protected by the exact S3i inverse.

The [S4a partial system.status continuation](js-sdk-v2-s4-system-status.md)
passes SDK contract/Node/source, eighteen C++ executables and existing S1
system-status portable/companion cases on Windows. Current-registration Device
and JSCore fixtures cover direct S1 sampling/formatting and controlled battery
values; these Apple portions remain NOT RUN locally. S3 completion, remaining
Rich providers, actual runners/packages and device qualification remain open.

The [S4b read-only settings continuation](js-sdk-v2-s4-settings-read.md) passes
SDK contract/Node/source, nineteen C++ executables and the existing S2a settings
and mutation-candidate portable/source regressions on Windows. Current-registration
and shared JSCore fixtures are wired and NOT RUN locally. Production mutation
stays closed; S3 completion, remaining S4 providers and S5 remain outstanding.

The [S4c live display geometry continuation](js-sdk-v2-s4-screen-geometry.md)
passes SDK contract/Node/source, twenty C++ executables and existing G1 portable/
TestHost regressions on Windows. The same native Rich example executes in both
simulated identities without capture/input effects. Current-registration/G1
and shared JSCore fixtures are wired and NOT RUN locally; no actual device
mapping, orientation or qualification is claimed. S3/S4/S5 remain incomplete.

The [S3j private owned assets continuation](js-sdk-v2-s3-image-open.md) passes
shared ES5/Node/source, 21 C++ executables and focused existing image-storage,
modern image/color and TrollStore frame regressions on Windows MSVC. It admits
only manifest-declared, pinned bundle PNG/JPEG assets and retains a private
native payload until exact close/terminal cleanup. Native Apple Foundation,
ImageIO, JSCore and controlled TrollStore registration fixtures are wired and
NOT RUN locally; actual Root/OpenCV/iOS/device qualification remains outstanding.
Match/crop/OCR and remaining Core/Rich/S5 work are not implied.

S3j full Windows MSVC regression: **111/111 exit PASS** (362s) in one pass on
its final production/fixture candidate, 110 independent workflow checkers plus
one diagnostics runner unit; no failures/retries in that run. SDK strict native
executed 21 C++ fixtures. Manifest discovery: 110 checks, 0 unsupported.
Apple/Q1, iOS package/Q2 and device/Q3 remain NOT RUN locally.

The [S3k retained-frame image match continuation](js-sdk-v2-s3-frame-match.md)
passes the shared Node/source/contract tests and 22 portable C++ executables
on Windows MSVC, including 2,000 independent scalar RGB SAD oracle cases,
strict ROI/work/score/ownership and held private image leases. The same on-disk
script/asset is used in controlled Root/TrollStore identities. Existing native
image-storage, modern image/color and TrollStore frame regressions also pass.
Actual Apple ImageIO/CoreGraphics/JSCore/native seam fixtures are wired and
NOT RUN locally. No actual package/device qualification or benchmark claimed.

S3k final Windows MSVC regression: **111/111 exit PASS** (360s), one full run
on the final production/fixture candidate, 110 independent workflow checkers
plus diagnostics runner unit. Zero failures/retries in that run. SDK strict
native executed 22 C++ fixtures. Manifest 110 checks, 0 unsupported. Actual
Apple Q1, iOS package Q2 and device Q3 remain NOT RUN locally.

The [S3l exact retained-frame crop continuation](js-sdk-v2-s3-frame-crop.md)
passes shared Node/source/contract, 23 C++ executables and 1,176 independent
padded-row scalar crop cases on Windows MSVC, plus image-storage, modern
image/color and TrollStore frame regressions. It creates independently charged
BGRA/RGBA images, enforces source-specific Asset/Crop provenance and permits
crop-only matching without asset reads. Apple Root/TrollStore crop and
Foundation/JSCore provenance fixtures are wired and NOT RUN locally.

S3l final Windows MSVC regression: **111/111 exit PASS** (351s), one full run
on final production/fixture candidate, 110 workflow checkers plus diagnostics
runner unit; zero failures/retries. Strict SDK ran 23 C++ fixtures, crop oracle
1,176 cases. Manifest 110 checks, 0 unsupported. Actual Apple Q1, package Q2 and
device Q3 remain NOT RUN locally.

The [S3m owned image wait continuation](js-sdk-v2-s3-wait-image.md) passes
shared Node/source/contract, 24 C++ executables, existing Smart Wait v1 and
modern image/color and TrollStore frame regressions on Windows MSVC. It uses a
single private native capture/match/close probe per observation with absolute
monotonic deadline clipping, current image provenance and no asset reread.
Actual Apple Foundation/JSCore asset/crop wait, budget TLS and cleanup fixtures
are wired and NOT RUN locally. No package/device qualification is claimed.

S3m Windows MSVC regression: **111/111 exit PASS** (345s) in one run,
110 independent manifest checkers plus diagnostics runner unit, with no
failures or retries. The final cross-thread capture admission fix was in place
before the strict SDK runtime checker executed. The manifest lists 110 checks,
0 unsupported. Actual Apple Q1, package Q2 and device Q3 remain NOT RUN.

The [S3n stored-frame Tesseract OCR](js-sdk-v2-s3-frame-ocr.md) wires Root native
and TrollStore native with strict ROI/model/result, remaining frame TTL and
exact final owner/store join, reusing their existing engine/worker and budgets.
No recapture, raw task tunnel, path or helper permission is added. Apple-only
Foundation/JSCore, actual Root OCR engine/TS worker fixtures and iOS Q2/Q3
remain NOT RUN locally.

Windows/MSVC full collection: **110/111 PASS, 1 FAIL** (450s; 110 manifest
checkers plus diagnostic runner unit). The sole failure was the exact frozen
legacy OCR error-helper source in check-native-budget-safety. Restored both
legacy error helper and legacy result formatter byte-for-byte versus HEAD,
with separate SDK-only structured error handling. No gate was weakened.
After correction, **7/7 targeted final checkers PASS**: strict SDK (25 C++
executables + Node/source), native-budget, OCR, OCR P0/P1, frame-vision and
modern-image. Independent Root/TS targeted checks also passed. This resolves
the observed failure; a second full regression was not run, so this is not a
single clean 111/111 final-tree run. Manifest 110 checks, 0 unsupported. Q1/Q2/Q3
remain NOT RUN locally.

The [S3o Tesseract wait.text](js-sdk-v2-s3-wait-text.md) uses the existing owned
frame capture and OCR adapter in one private observation, with strict bounded
literal matching, actual deadline/frame-TTL clipping and exact cleanup. Root/TS
native engine/worker and legacy OCR paths remain unchanged. Apple controlled
Foundation/JSCore and package/device Q2/Q3 remain NOT RUN locally.

S3o final Windows/MSVC regression: **111/111 exit PASS** (340s), one
full run on the final candidate, 110 manifest checkers plus diagnostic runner
unit; zero failures/retries. Strict SDK executed 26 portable C++ executables,
including the 3,000-case literal matcher oracle. Native-budget/exact frozen
OCR helper, OCR P0/P1 and Root/TS OCR checkers passed. Manifest 110 checks,
0 unsupported. Actual Apple Q1, package Q2 and device Q3 remain NOT RUN locally.

The [S3p scoped PNG/JPEG screenshot](js-sdk-v2-s3-screenshot.md) reuses one
owned native frame and the descriptor-pinned exclusive managed-storage writer,
with bounded ImageIO encoder, strict ROI/format and typed metadata/uncertain
file outcome. No raw task, album, arbitrary path, pixels or helper permission
is exposed. Apple actual ImageIO/JSC/Foundation/POSIX fixtures and packages/Q3
remain NOT RUN locally.

S3p final Windows/MSVC regression: **111/111 exit PASS** (359s), one
full run on the final candidate, 110 manifest checkers plus diagnostic runner
unit; zero failures/retries. Strict SDK executed 27 portable C++ executables
plus Node/source/example checks. Root/TS frame/modern image, native-budget/
OCR and historical inverse gates passed. Manifest 110 checks, 0 unsupported.
Actual Apple Q1, iOS package Q2 and physical device Q3 remain NOT RUN locally.

The [S3q partial screen description](js-sdk-v2-s3-screen-describe.md)
adds one private owned capture + stored G1 metadata + optional typed Tesseract
OCR on the same frame. Strict capture/describe/optional OCR manifest intent,
native ownership/final join and mandatory release; no raw lane, AX or
foreground-context claim, inline pixels, mapping or atomic result.

S3q final Windows/MSVC regression: **111/111 exit PASS** (388s), one
complete pass on the final executable/source candidate, 110 manifest checkers
plus diagnostics runner unit; zero failures/retries. Strict SDK ran 28 portable
C++ executables plus Node/source/common example; current Root/TrollStore
frame/OCR, G1, D1, native budget, external RAW and frozen historical gates
passed. Manifest 110 checks, 0 unsupported. Independent source review found
no concrete Apple compile/link blocker, but Apple Q1 Foundation/JSCore,
Q2 iOS build/package and Q3 physical device remain NOT RUN on Windows.

The [S4d direct foreground bundle observation](js-sdk-v2-s4-frontmost.md)
adds native Core app.frontmost() with explicit manifest admission, direct
SpringBoard/SBS samples only and partial bundle/known-source/timestamps.
Two absent observations are unknown/null, changes fail context_changed,
no PID, raw routes, cached app result, app launch or screen pixel provenance.

S4d final Windows/MSVC regression: **111/111 exit PASS** (350s), one
complete pass on final executable/source candidate; 110 manifest checkers
plus diagnostics runner unit, zero failures/retries. Strict SDK ran 29 native
portable C++ suites plus Node/source/example; existing A2/AX, D1/G1, ROOT/TS,
RAW, licensing and native-budget checkers passed. Manifest 110 checks, 0
unsupported. Independent source audit found no concrete Apple compiler/link
blocker. Actual Apple Q1 Foundation/JSCore and direct Darwin fixture, Q2 iOS
build/package and Q3 physical device remain NOT RUN on Windows.

The [S4e foreground-aware app wait](js-sdk-v2-s4-wait-app.md) adds explicit
foreground mode using S4d two direct samples while preserving default running
state semantics and wait_v2 shape. Both modes use a private Boolean native
probe clipped by the absolute wait deadline/500ms/parent native budget;
foreground requires explicit wait.app + app.frontmost intent with per-mode
run-bound provider gates. No app launch/raw/cache/process inference in foreground.

S4e final Windows/MSVC regression: **111/111 exit PASS** (358s), one
complete pass on final executable/source candidate, 110 manifest checkers and
diagnostics runner unit; zero retries/failures. Strict SDK executed 30 portable
C++ suites plus Node/source/example, including 100k app wait deadline cases,
separate running/foreground routing and terminal drift/stop. Existing A2/AX,
legacy foreground/D1, native-budget/license/RAW and TS/VPN safety gates passed.
Manifest 110 independent checks, 0 unsupported. Independent source review found
no concrete Apple compiler/link blocker; Apple Q1 Foundation/JSCore, Q2 iOS
build/package and Q3 physical device remain NOT RUN on Windows.

The [S4f foreground endpoint screen context](js-sdk-v2-s4-screen-context.md)
extends the one-frame description only on foreground:true with explicit
app.frontmost manifest entry. Two bounded typed endpoint observations surround
the one capture call (after stored G1, before optional OCR); same source and
bundle equal-unverified, differing comparable bundles context_changed,
missing/incomparable unknown. Child faults are isolated where safe; no raw
AX, app/pixel ownership inference, helper or device mutation. Default no-context
shape is unchanged. Explicit terminal AppFrontmost identity/permission error
retained when a later optional child deadline/output fault races.

S4f final Windows/MSVC regression: **111/111 exit PASS** (434s), one
complete pass on final executable/source candidate, 110 manifest checks plus
diagnostics runner unit; zero failures/retries. Strict SDK final checker ran 31
portable C++ suites plus Node/source/common example, including context bracket,
terminal-vs-timeout, foreground wait 100k deadline and prior frame/OCR cases.
Three final focused core checks also passed before the full suite. Legacy D1,
G1, AX, RAW, native budgets, licensing and Root/TrollStore gates passed.
Manifest 110 independent checks, 0 unsupported. Independent source audits
found no concrete Apple compiler/link blocker. Apple Q1 Foundation/JSCore,
Q2 iOS package/build and Q3 physical device remain NOT RUN on Windows.

The [S5a common example package source](js-sdk-v2-s5-common-examples.md) stages the same 33 bundles into immutable Root/TrollStore package resources, checks exact extracted artifact bytes and preserves user-managed scripts and legacy examples untouched. Local package fixture validates all 87 files, no-overwrite behavior, layout and tamper/link faults. S4g AX remains blocked; URL provider unsupported, with exact remaining capability matrix documented. Actual package builds and qualified device execution remain NOT RUN on Windows.

S5a Windows/MSVC evidence: focused package CLI/fixture PASS twice (including the final push/PR dependency path assertion); one complete regression collection **111/111 PASS** in 371s (110 independent workflow checkers plus diagnostics runner unit, zero failures or failed-check retries). Strict SDK gate used --require-native (31 portable C++ suites plus Node/source/common example fixtures and the new package test). The dependency-only TrollStore path-filter addition and its targeted test were finalized before the SDK checker in the collection; final targeted test and final manifest independently verified unchanged 110-check/0-unsupported discovery. No production/native source or earlier checker implementation changed during the collection. Rootless/RootHide build source gates, license gates, AX/D1/G1, RAW/recorder and TrollStore/VPN existing gates all passed locally. Two independent packaging source reviews found no concrete compiler/CI/layout/signing blocker; trusted build-root scope is explicit. Actual Q1 Apple Foundation/JSCore, Q2 build/artifact extraction and Q3 device remain NOT RUN locally.

The [S5b explicit example import](js-sdk-v2-s5-example-import.md) adds the confirmed root-level UI action in Rootfull and TrollStore. It copies exact compile-time inventory bytes into one new managed folder via owned private stage and exclusive Darwin rename, revalidates final identity, and never merges/overwrites/starts scripts. Rootless/RootHide resource paths remain unsupported for UI import. Source, portable policy and Apple fixtures are wired; actual Apple native/package and device execution are independent.

S5b Windows/MSVC final regression: **111/111 PASS** in 384s (one complete collection on the final code candidate; 110 independent manifest checkers + diagnostic runner unit, zero failures/retries). The strict SDK checker ran 32 portable C++ suites plus Node/source, including new exact inventory/route policy and package/source UI guards; focus SDK and final package mutation tests also PASS. Existing M1b exact prior UI checks, RAW/recorder, AX/D1/G1, all Root/Rootless/RootHide package/license source gates, TrollStore UI/VPN and legacy boundary guards PASS. Independent Linux real-filesystem fixture (test-only renameat2(RENAME_NOREPLACE) + OpenSSL SHA-256 shim) passed GCC strict and ASan/UBSan; LeakSanitizer unavailable, Apple native still NOT RUN. Independent Apple source review found no concrete compile/link/fixture blocker. Q1 actual Apple, Q2 iOS package/build and Q3 device remain NOT RUN on this Windows desktop.

The [S5c native recorded RAW](js-sdk-v2-s5-recorded-replay.md) replaces newly generated TrollStore replay JS with a strict new native recorder artifact marker and the existing ownership/licensing/input broker. Root and external RAW/task protocols and old saved artifacts remain unchanged. New portable parser/executor fixtures and actual Apple artifact/adapter fixture branches distinguish source/portable evidence from native and device execution.

Final local S5c candidate (Windows, VS 2019 MSVC x64): 110 official diagnostic-manifest checkers plus the diagnostic-runner unit, all 111/111 PASS, exit 0, 372 s. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed its Node/source checks and 33 portable C++ suites, including recorded replay core. The first collection was 110/111; the sole S0/source-order guard failure was repaired by restoring the expected contiguous terminal SDK-bundle reset/state assignment, with the guard preserved. Targeted SDK verification then passed before the immutable implementation candidate was retested in full. Apple Foundation/JavaScriptCore, native POSIX artifact and TrollStore adapter execution, iOS build/package and device qualification were NOT RUN on Windows.

The [S5d producer retirement audit](js-sdk-v2-s5-legacy-example-retirement.md) removes the active TrollStore v1 automatic/manual seed and writer; current TIPA stages/verification reject its old resource. Old fixture source is lab-only with explicit offline staging and explicit TrollStore device-smoke path. Root helper CLI/legacy TestHost runners remain on their existing routes. No old installed scripts are migrated or deleted and no runtime/transport/provider gate is relaxed.

S5d final Windows/VS 2019 MSVC x64 implementation regression: 110 official manifest checkers plus the diagnostic-runner unit = 111/111 PASS, exit 0, 392 seconds; the strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) completed in 83.1 seconds including the actual source/Node and 33 portable C++ suites. The first immutable pass was 110/111 (305 seconds); its only failure was the historical mutation guard diagnostic label, which correctly rejected a changed source but omitted the existing `SDK v2 adoption` text. The full hash and unrelated-change assertions remained intact. Targeted historical adoption and S5b/S5d fixtures passed before the final full run. All three real PowerShell opt-in TrollStore smoke entrypoints rejected absent `-ScriptPath` before any network call. Apple Foundation/JavaScriptCore, actual iOS package builds/qualification and device tests were NOT RUN on Windows.

The [S5e Root helper v2 regression](js-sdk-v2-s5-helper-qualification.md) adds five exact common read-only examples, version/run markers, strict helper/session/run correlation, retired worker and exact per-run log check, without enabling native RPC. The old CLI and 21 legacy Root bundles + seven TestHost fixtures are unchanged because coverage is not equivalent. Actual Q1 daemon/Apple, Q2 and Q3 evidence remain separate.

Final local S5e Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers plus one diagnostic runner unit = 111/111 PASS, zero failed, exit 0, 384 seconds in a single complete pass. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed in 87.0 seconds with Node/source and 34 portable C++ suites. The standalone qualification policy also compiled with MSVC `/W4 /WX /EHsc`; actual canonical example Node positive/negative tests, package/import checker, generated inventory and exact frozen legacy CLI source guards passed. Canonical package source: 33 bundles, 87 files, 49,130 bytes, inventory SHA-256 `3a283900371bb681d89c17350baecee9cd7972424f2027c16df4ea56651cb737`. Apple Foundation/JavaScriptCore actual five-case/native client fixture, actual helper daemon, iOS package Q2 and device Q3 were NOT RUN on Windows.

The [S5j offline candidate qualification preflight](js-sdk-v2-s5-qualification-preflight.md) joins exact expected SHA, clean/dirty/index and fixed candidate blob checks, canonical 33-bundle inventory, six staged lab/24-file and five helper/15-file scopes, explicit extracted package resource and helper CLI JSON structural review. It never builds, executes a device/runner or promotes Q1/Q2/Q3.

Final local S5j Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official independent checkers plus one diagnostic-runner unit = 111/111 PASS, exit 0, 435 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 131.3s, TestHost Q0 PASS in 10.1s. Focused actual isolated preflight CLI clean/dirty/mismatch/hidden-index/replacement-object tests, data-only staged/source linked/throw canary, six lab bootstrap, canonical package verifier, helper source policy, TestHost 100k state/25+20 Python tests, settings candidate 100k/80k/7 Python cases all PASS. Real current Windows checkout preflight correctly returned BLOCKED `checkout_dirty`, with expected HEAD 03cd74fcc552103189b85326dd3532271d88e050 and 105/105 candidate Git input blobs matching; optional evidence was NOT_PROVIDED. Exact canonical 33/87, lab 6/24 and helper 5/15 inventories current. No Apple Foundation/JavaScriptCore Q1, iOS/package/TestHost Q2 or physical device Q3 executed; no build, dispatch, install, device contact, source capability, transport or release-gate change. The fixture's isolated Git commits are synthetic test-only; the actual user's index/HEAD was untouched.

The [S5i unavailable capability and retained legacy readiness gate](js-sdk-v2-s5-negative-capability-qualification.md) pins the exact 14 registry-only operations and separate hard-stop metadata, tests explicit preflight/optional/undeclared admission and non-retrying wait capability refusal across three profiles, with no provider or device action. Node/source and Apple component evidence remain distinct; all seven v1 TestHost cases and active legacy consumers retained.

Final local S5i Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official independent manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 498 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 98.9s; TestHost Q0 PASS in 11.9s. Focused AX snapshot/admission 100k+ lifecycles and 160k concurrent attempts, C1 metadata 100k lifecycles/80k concurrency, unchanged SmartWait v1 and C1 legacy TestHost companions, 25 runner/20 evidence Python tests, six staged S5f/g/h bundles and new S5i controlled Node 51 refusals/6 probes/90 unsupported waits PASS. Actual Apple Foundation/JavaScriptCore preflight/entry fixture source reviewed and wired, NOT RUN here; iOS/TestHost package Q2 and real device/independent qualification Q3 NOT RUN. No native/legacy/production/transport or gate behavior changed, and only narrow S5i fixture paths were added to existing StreamControl workflow path filters. Six lab source bundles/24 files inventory unchanged (SHA-256 d980f579b66d523e48fc63ffb8e9daf40552c3a043ed53c569bb82616eb319e0).

The [S5h DescribeScreen observation companions](js-sdk-v2-s5-describe-observations.md) extend the lab source tree to six explicit projects, one capture-only and one separately requested fixed-ROI OCR. Strict private-frame released metadata/geometry and optional OCR status, without pixels/text/confidence or identifiers in reports; no AX/marker evidence, app mutation or device qualification. All seven historical companions remain.

Final local S5h Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 385 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 87.6s; TestHost Q0 PASS in 10.0s. Focused D1 portable (100k adoption/rollback/transfer lifecycles and 80k context comparisons), existing D1 legacy companion, S3q/S4f Node tests, TestHost 100k state transitions, 25 runner/20 evidence Python fixtures and staged six-bundle Node harness PASS. Lab inventory six projects/24 files, SHA-256 d980f579b66d523e48fc63ffb8e9daf40552c3a043ed53c569bb82616eb319e0. Native runtime/legacy companion/production example/workflow/transport/Q2/Q3 runner source unchanged. Actual Apple Foundation/JavaScriptCore, package/TestHost build, independent comparison and physical device NOT RUN; controlled Apple fixture source reviewed only.

The [S5g AppQueries/ScreenGeometry observation companions](js-sdk-v2-s5-app-geometry-observations.md) extend S5f to four independently staged projects. The typed running inventory report stores only validated counts/flags; live geometry retains explicitly unknown mapping, no capture or AX. All seven legacy companions and independent Q3 gates stay intact.

Final local S5g Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 422 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 95.0s; TestHost Q0 PASS in 7.5s. Focused A2 core/backend (100k transitions and 80k concurrency each), G1 (1.92M transforms and 80k concurrent observations), TestHost state (100k transitions), 25 runner/20 evidence Python cases, legacy A2/G1 companions and actual staged four-bundle Node fixture all PASS. The lab inventory is four projects/16 files, SHA-256 ccc18443b31109c9cc1dba0b285ec01dc0ed8a308fe596febb98eaa3dbfb1779. All native runtime, legacy companion, production example, workflow, external transport and TestHost Q2/Q3 runner code unchanged. Apple Foundation/JavaScriptCore, iOS package/TestHost build, independent comparison and physical device were NOT RUN here.

The [S5f TestHost observation companions](js-sdk-v2-s5-testhost-observations.md) separately prepare and run exact v2 settings/status read-only projects, strict field/provenance/privacy/byte contracts and create-exclusive PARTIAL/FAIL report with a local offline structural reviewer. Old TestHost/native/transport coverage remains unchanged; neither observer supplies independent TestHost app ground truth or Q3 evidence.

Final local S5f Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 381 seconds in one pass. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed Node/source and the required portable C++ suites. TestHost Q0 state C++ (over 100,000 transitions), 25 runner/20 evidence Python tests, old SmartWait/S1/S2a and the staged two companion fixtures passed. The new lab inventory contains two bundles/eight files, SHA-256 9e9df533e1dbc2d689caa6c62a9de3b05d66b73921721369a2fa44d3125e2741. No actual Apple Foundation/JavaScriptCore, iOS/TestHost package, physical device or independent comparison was executed here.

The baseline inventories 121 pre-existing checkers. This batch verifies their
presence and the selected unchanged native/protocol source boundaries, not
that all 121 regressions have run. No native parity, hard-stop, owned-leak,
device performance or release readiness claim follows from Node tests.

The [S2c checkpoint](js-sdk-v2-s2-native-dispatch.md) connects the S2a/S2b components
to numeric Root/TrollStore endpoints. After native initialization, policy and
geometry determine their availability; device qualification stays `not_run`.
The [S2d checkpoint](js-sdk-v2-s2-helper-touch-rpc.md) finishes the helper source
adapter. Required touch fails before module evaluation if negotiation is denied.
`Touch.tl` is a shared native example, defaulting to preview only; full packaging is S5.

Historical S2c gate results (before the compiler environment was enabled):
`check-smart-wait-v1.mjs`, `check-ui-tree-v1.mjs`,
`check-rootfull-license-phase0.mjs` through `check-rootfull-license-phase6.mjs`, `check-ocr-p0-baseline.mjs` and
`check-zoom-p0-baseline.mjs`, `check-zoom-p1-multitouch.mjs`, plus `check-rootless-build.mjs`,
`check-roothide-build.mjs` and `check-run-history-v1.mjs`. These are source/Node
and controlled artifact-fixture gates; they do not qualify Apple/device
behavior. `git diff --check` is also clean.

`check-raw-playback-safety.mjs` was attempted: source assertions completed,
then compilation was blocked by `spawnSync cl ENOENT` on this Windows host.
The native RAW regression is **BLOCKED before execution; no PASS** here. Its Apple player fixture
now links the current SDK components so v2 additions do not bypass compilation.

`check-touch-profile-safety.mjs` also passed its JS/source assertions, then
stopped at `spawnSync cl ENOENT`. Its native execution is **BLOCKED; no PASS**.
The S2b run of `check-touch-safety.mjs` passed current-source assertions and
historical inverses, then stopped at the same missing compiler before either
current injector fixture executed. It is **BLOCKED; no native PASS**.

The native component fixture covers schema/version/permission-key refusal,
entry/plist agreement, strict UTF-8/JSON, duplicate decoded keys, bounded reads,
symlink/non-regular/FIFO rejection, descriptor walking under a trusted root,
pinned entry source, native preflight and a real shared SDK/console/JSON/Unicode/
sleep matrix for Root-native, Root-helper and TrollStore context identities.
It is a component test, not a substitute for three full iOS runner passes.
Both macOS validate jobs invoke it with `--require-apple`; Windows's default
command prints Q1 SKIP, and the explicit flag fails rather than accepting SKIP.

V2 preflight now precedes entry/module execution; Root's unsupported automatic
foreground switch is refused in this runtime-only stage. Each actual runner
admits/pins the bundle in a native scripts-root scope. Helper manifest/entry
disagreement fails, no v2 task tunnel is installed, and lost-start-ACK fallback
policy stays unchanged. Root/TS release the pinned descriptor before terminal
publication; helper owns it through its worker. Native protocol/license/admin
boundary hashes and all 103/113/75 legacy method mappings remain unchanged.

S5c migrated the recorder native-generated v1 script for new recordings.
S5d retires the TrollStore v1 example producer/resource; historical fixtures
remain usable only through explicit lab provisioning. Existing legacy
runtime/Root helper CLI/TestHost paths remain until audited migration.
Unversioned/plain JS is not v2-only startup. RAW/controller/native
task contracts remain separate.

Remaining: Apple full runner/build/device gates; S2 typed app queries and remaining device providers; S3
opaque owned resources/storage; S4 proven Rich providers; S5 example/replay
migration and common packaging. Follow the full Q1–Q3 matrix with the same
bundle bytes/hash and actual TestHost ground truth on authorized lab devices.
