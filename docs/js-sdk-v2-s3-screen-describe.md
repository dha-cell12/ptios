# SDK v2 S3q: partial owned screen description

Operation 24, Rich, native Rootfull/TrollStore:

    var overview = device.screen.describe();
    var scoped = device.screen.describe({
      timeoutMs: 3000, maxOutputBytes: 65536, ocrTimeoutMs: 1500,
      ocr: {region: {x: 0, y: 0, width: 200, height: 100},
            language: 'eng', psm: 7, scaleUp: 2}
    });

One optional data-only options record; omitted/undefined/empty record accepts
defaults. No raw ID, frame handle, path, AX query, caller-selected provider,
retainFrame, conversion, arbitrary OCR model or inline pixel payload.

| Field | Contract |
|---|---|
| timeoutMs | Integer 50..4000; default 3000, absolute monotonic operation deadline, bounded also by native caller budget. |
| maxOutputBytes | Integer 8192..65536; default 65536, final JSON envelope and native parent cap. |
| ocr | Default null (no OCR). Explicit data-only frame.ocr options with required contained integer frame-pixel ROI. |
| ocrTimeoutMs | Integer 25..3000, default 1500; only meaningful with OCR. Inherits operation deadline and frame lease. |

Manifest must declare screen.describe **and** screen.capture. Explicit OCR also
requires ocr.tesseract; required unavailable capabilities fail before module
loads, optional denied OCR refuses before capture. The actual run-bound native
driver is checked separately. Helper is unsupported; no IPC lane is opened.

The provider has one private owned BGRA/RGBA frame, acquired through the existing
frame.capture driver, then obtains the immutable stored G1 geometry from the
exact native owner/run/generation/TTL snapshot. The Root adapter preserves tasks
19/66/25 license policy and disallows kept images as existing V2 capture does;
TrollStore preserves script/automation policy and session frame generation.
No pixel copy/materialization, extra capture, raw task dispatch, new permission
or live display query is made by the description provider. OCR, if explicitly
requested, uses the current typed Tesseract adapter on that same frame with
its existing language/model/rectangle/work/output/owner limits. No fallback
recapture, no raw task, no boxes invention.

One D1 admission (shared two-operation process ceiling) is retained through
serialization. The frame's G1 snapshot is checked twice, around the optional
OCR, with native live-store identity/owner/TTL rejoin before release. Native
caller cancellation, absolute deadlines, local run closure and authority are
checked before and after each stage. A bounded isolated OCR child can report
timeout, busy, backend_unavailable or output_limit without poisoning the overall
observation if the parent/frame/authority remains valid. Permission/license,
owner/context/expiry/cancellation, invalid actual ROI, inconsistent G1 metadata,
and failed native cleanup fail the whole request; no success is returned for
unretired frame. Every successful observation releases its exact frame before
publication. Terminal run cleanup remains a backstop for failed native release.
No hard interruption of opaque UIKit/OCR work is promised.

Result is a standard SDK reply, containing value schema screen_describe_v2,
version 2, status partial, atomic:false, uiStateVerified:false,
deviceQualified:false, consistency:unknown, start/completion monotonic times.
Capture reports dimensions/pixelFormat and retained:false/released:true; no raw
ID, token, bytes or path. G1 geometry reports actual capture dimensions plus
captured UI/fixed/native display dimensions and scale if sample available;
otherwise those values are null. captureEndpointSamplesEqual is only G1's
same-generation endpoint observation at capture, not proof of stable UI.
orientation unknown, rotationTracked false, uiMapping unsupported and verified
false. pixelsVerified means only retained snapshot pixel dimensions match.
No app/PID inference: context and ax are explicitly unsupported, even on runtime
where the separate legacy D1 task77/78 adapters exist. Their raw/base64 route and
optional internal fingerprint captures are intentionally not reused. AX/foreground
context require a separate typed capability/privacy review; no implied parity.
inlineImageStatus unsupported. OCR returns success text and confidence on explicit
request, or unavailable with stable code/null fields; no boxes. Oversized JSON
drops the entire optional OCR component with output_limit/truncated rather than
silently cutting text. Final output bounds apply to the complete reply.

Example ScreenDescribe.tl is shared, defaults preview only and logs neither
pixel nor OCR content. Enable only on an authorized screen. Return value remains
local to that script; no new remote protocol or controller field. Existing legacy
device.describeScreen, D1/AX source and external TCP/RAW controllers are preserved.

Validation: strict SDK checker now includes dedicated Node argument/example and
source checks; portable C++ adversarial exact frame/G1, invalid metadata, optional
OCR isolation, cap, expiry, cancellation and cleanup; Apple JSCore/Foundation
fixture plus actual Root/Troll native fixtures using current extracted adapter
sources. Apple execution is separate from portable Windows/MSVC, as are Q2
iOS builds and Q3 authorized device runs. No device or CI action is performed.

Final Windows/MSVC: strict SDK 28 portable C++ executables and Node/source
PASS; full final code regression 111/111, 388 seconds, zero retries/failures.
Manifest 110 independent checkers, 0 unsupported. Apple Q1/Q2/Q3 NOT RUN.
Next: typed foreground/app observation or remaining Rich providers without
raw AX fallback; preserve this partial contract until their scope is qualified.

Follow-up [S4f](js-sdk-v2-s4-screen-context.md) adds explicitly opted-in direct
foreground endpoint context to the one-frame description; the default remains
unsupported, and no foreground/pixel provenance or AX claim is introduced.

## SDK v2 manual observation subset (S5h)

The separate lab-only DescribeScreen and DescribeScreenOCR projects run the existing typed private-frame description, without OCR by default or explicitly requesting a fixed small ROI in a separate native project. They save only exact partial metadata and OCR status, no content/identifiers/markers/AX or independent device claim. Historical TestHost D1 companion and qualification remain unchanged. See [S5h](js-sdk-v2-s5-describe-observations.md).
