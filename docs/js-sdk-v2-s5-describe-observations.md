# S5h — Typed SDK v2 private-frame screen description observations

Base 961c5b49 (S5g). This is a lab-only extension of the existing manual
TestHost observation framework, not a new runtime provider or a replacement
for the independent D1 TestHost marker/orientation/ground-truth test. It adds
two disjoint SDK v2 native Rich projects. All seven historical companion
sources and their dedicated regression checks, native APIs/gates, physical
TestHost runner, production examples/packages and external TCP/RAW/controller
remain unchanged.

## Explicit modes and permissions

| Project | Required capabilities (in addition to runtime.info, storage.exists and storage.writeJSON) | Exact observation |
| --- | --- | --- |
| DescribeScreen | screen.describe, screen.capture | One `device.screen.describe({timeoutMs:3000,maxOutputBytes:8192})`. No OCR, foreground, AX, extra capture, retained frame, or pixels in output. |
| DescribeScreenOCR | screen.describe, screen.capture, ocr.tesseract | Same operation with explicit fixed `ocr:{region:{x:0,y:0,width:64,height:32},language:'eng',psm:7,scaleUp:2}` and `ocrTimeoutMs:1500`. Fixed native frame-pixel ROI; the underlying runtime must authorize OCR, capture and describe independently. |

The OCR mode is a separate explicitly selected project, not an option that
silently upgrades the capture-only project. It may observe text from the
top-left bounded region only; run either capture project **only after
authorizing a controlled lab device and controlled non-sensitive screen**.
Do not use on a personal screen, secure field or arbitrary app for this lab
test. Neither preparation nor review invokes the runtime or device; manual
provisioning and execution are separate. There is no app launch/tap/marker
change, AX preparation, clipboard operation, new permission or helper lane.
No automatic install, import, package inclusion, execution or retry.

The existing production SDK S3q/S4f binding acquires exactly one private owned
frame through the existing capture driver, gets its stored G1 observation,
optionally calls its typed Tesseract OCR on that exact frame, rejoins the
frame's stored geometry/owner/lease and releases the frame before successful
publication. No recapture or global release. The lab records **only** the
typed reply's explicit released/retained fields, not independent proof of
native capture or UI state on a device. The controlled Apple fixture measures
capture/geometry/OCR/release calls; the unchanged native core tests cover
authority, deadlines, cancellation and cleanup. No foreground mode requested.

## Strict report projection

Native value `screen_describe_v2`, version 2, is validated before projection;
the stored `screen_describe_summary_v2` includes providerSchema, exact
non-atomic partial/unknown flags, monotonic integer <3000 ms, capture dimensions
(integer 1..8192/edge and <=16Mi pixels), BGRA/RGBA, retained:false and
released:true. Geometry comes from `stored_capture_snapshot`, with
`capturePixels` equal to the returned capture dimensions; `pixelsVerified`
means only that native dimensions match, not physical device validation.
If sampleAvailable, independent point/reference/native-display sizes and
scale/nativeScale are bounded by G1. If not, they are all null and
captureEndpointSamplesEqual false. Orientation unknown, mapping unsupported,
verified/rotationTracked/deviceQualified false always. AX and context are
exactly unsupported, inlineImageStatus unsupported; unexpected identifiers,
pixel data/paths, frame tokens, boxes, changed context or verification fields
reject. Warnings must match native's actual sample/OCR status.

Capture-only expects skipped OCR. Explicit OCR accepts:
- success only with existing Tesseract, same_private_capture, unsupported
  boxes, a well-formed string and null or finite 0..100 confidence.
- unavailable only for existing optional busy, timeout, backend_unavailable,
  or output_limit (null text/confidence and no fabricated engine/source).
  `truncated:true` specifically pairs with native output_limit dropping the
  entire optional OCR component and output_truncated warning. Ordinary
  optional failure keeps truncated:false and ocr_incomplete.
- unexpected capability failures and malformed metadata remain FAIL; no
  automatic retry/fallback.

The string is validated in memory up to the tighter 8192-byte entire reply
cap (no NUL; proper Unicode scalar pairs and bounded UTF-8 length). The
shared data-only copier replaces valid raw OCR text with a local sentinel
**before** projection; no raw string, raw confidence, text length/hash,
pixels, IDs, names or raw diagnostic logs are persisted. The report contains
only requested mode, constant ROI or null, status, stable code, engine/source
or null, boxesStatus, confidenceReported boolean and textRetained:false.
The scope retains no textual content in report/log/result. It is not a claim
about memory erasure of the native OCR engine.

Every observation writes its own fixed create-exclusive report via the
existing storage API after refusing a pre-existing destination. Exact
receipt required; uncertain publication remains uncertain and no retry.
Payload projection and report are exact allowlists, with independent flags
`device_verified:false`, `qualification_complete:false`,
`runtime_sha_verified:false`, `testhost_ground_truth:'not_observed'`,
`independent_comparison:'pending'`. Valid PARTIAL is structural only; the
typed failure writes a bounded FAIL report then throws. Runtime-info binds
API2/platform/native execution/run but not TestHost ground truth or build SHA.

## Lab workflow, local only

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

The command requires a new explicit local directory and now creates six
complete projects (24 files); source inventory SHA-256
`d980f579b66d523e48fc63ffb8e9daf40552c3a043ed53c569bb82616eb319e0`.
Prior four/two-case inventory hashes are historical. No merge into an existing
directory, no device/network operations. The new reports are:

- `DescribeScreen.tl/storage/qualification/testhost-screen-describe-v2.json`
- `DescribeScreenOCR.tl/storage/qualification/testhost-screen-describe-ocr-v2.json`

Use a fresh bundle for each separately authorized manual observation. The
four S5f/S5g report paths remain unchanged. On an explicitly exported report:

    node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json

Same local strict bounded schema reviewer: structurally valid PARTIAL -> exit0,
valid FAIL -> exit2, malformed -> exit1. eligible_for_qualification:false.
No source observation, independent comparison or actual device inference by
the reviewer.

## Coverage boundary and next step

Legacy DescribeScreen.js deliberately resets/taps the fixture with AX,
observes TestHost marker A, retains exact frame, changes app to marker B then
OCRs the old frame to demonstrate no recapture, independently checks app state,
and releases it. S5h's private-frame typed contract intentionally exposes no
stable frame handle for that experiment and never changes the app. A valid
metadata report, even OCR success, cannot replace those independent results.
Do not retire the seven historical files or their tests.

The two outstanding legacy companions have no safe equivalent of their
purpose yet. SmartWait.js relies on AX identifier search/tap, appearance and
disappearance plus reset-generation state; typed wait.app/color/text/image
do not supply AX ground truth or equivalent action verification. ClipboardInfo
legacy exercises closed metadata/privacy gate; canonical clipboard.metadata
does not have an approved typed provider and must remain unsupported, without
reading clipboard or synthesizing a successful report. [S5i](js-sdk-v2-s5-negative-capability-qualification.md) adds the explicit
component-level unavailable capability readiness check, not a fake migration
of those functions. Independent authorized qualification remains separate.

## Test entry points

Existing Node harness stages the real six projects through the shared ES5
bootstrap/module loader on controlled Rootfull/TrollStore native profile
identities. New tests verify exact normalized fixed options, capture-only
and explicit OCR, positive/optional/failure/truncation cases, no unsupported
context/AX, retained/released and geometry constraints, malformed/extra fields,
Unicode/byte bounds/accessor refusal, report privacy and create-exclusive
stale/uncertain behavior, required capture/describe/OCR/write denial and
helper rejection. Existing Apple Foundation/JSCore fixture uses actual typed
native Frame driver semantics and storage with controlled data, asserts one
capture, two geometry snapshots, same frame OCR count and exact release,
capture failure, optional busy/truncation, authorization before capture,
repeat report refusal and privacy. The actual production capture/Tesseract and
device environment are not simulated as Q3. Dedicated old D1 and v2 S3q/S4f
checks remain active. No change to Apple checker invocation or workflow gates.

## Final local evidence

Final local S5h Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 385 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 87.6s; TestHost Q0 PASS in 10.0s. Focused D1 portable (100k adoption/rollback/transfer lifecycles and 80k context comparisons), existing D1 legacy companion, S3q/S4f Node tests, TestHost 100k state transitions, 25 runner/20 evidence Python fixtures and staged six-bundle Node harness PASS. Lab inventory six projects/24 files, SHA-256 d980f579b66d523e48fc63ffb8e9daf40552c3a043ed53c569bb82616eb319e0. Native runtime/legacy companion/production example/workflow/transport/Q2/Q3 runner source unchanged. Actual Apple Foundation/JavaScriptCore, package/TestHost build, independent comparison and physical device NOT RUN; controlled Apple fixture source reviewed only.
