# SDK v2 S4f: optional foreground endpoints for screen.describe

Native Rich operation 24 (Rootfull/TrollStore), same private one-frame S3q path:

    var observation = device.screen.describe({foreground:true,timeoutMs:3000});
    var withOCR = device.screen.describe({
      foreground:true,timeoutMs:4000,
      ocr:{region:{x:0,y:0,width:200,height:100},language:'eng'}
    });

The new foreground option is an own enumerable data Boolean. Omitted/false
(default) retains the original normalized options and response exactly:
context:{status:'unsupported'}, consistency:'unknown', original warnings and
optional OCR semantics. True requires explicit app.frontmost in required or
optional capabilities, in addition to screen.capture and screen.describe.
OCR remains separately declared as ocr.tesseract. Required unavailable native
capabilities/owner fail before modules; requested optional denial refuses
before any capture. No helper support, raw protocol or new capability ID.
Capability metadata includes foregroundContextOption, foregroundContextAvailable
and forecast foregroundContext authorization from the actual bound provider +
manifest, qualification not_run and foregroundPixelOwnershipVerified:false.
The actual host separately revalidates manifest, native app run identity,
frame authority, endpoint, caller stop and license.

A context-enabled description obtains one S4d foreground observation BEFORE
the capture call, captures exactly one private frame, validates its existing
stored G1 geometry, obtains one S4d foreground observation AFTER that capture/
geometry and BEFORE optional OCR on the same retained frame. Each foreground
observation is itself the two exact direct S4d endpoint samples; at most four
direct native bundle observations and exactly one native frame capture, no
screen fingerprint probe, process/AX lookup, app launch or extra capture.
After-context is not a current-app observation at the end of potentially
lengthy OCR. This deliberately brackets the capture call rather than guessing
which app owns its pixels.

One D1 admission is retained for the complete description. Each foreground
observation acquires existing A2 binding/query admission separately, with
isolated 500ms native context budget bounded by the original description's
absolute parent deadline/cancellation/output and (for after-context) exact
frame lease deadline. No resetting the overall maximum of 4000ms. Opaque
private calls/main-queue residence remain cooperative, not forcibly interrupted;
late results fail closed. Before/after authorization and run endpoint are
rejoined after each observation, before/after OCR, after exact live frame
geometry/store rejoin and release, and before serialized reply returns.
No context result is published if frame cleanup fails or the app/run authority
is lost. Context child busy/timeout/backend unavailable/output limit/unsupported
can yield only a partial unknown context if the overall parent and authority
remain valid. Cancellation, deadline of the entire observation, license/
permission denial, owner/endpoint replacement, expired frame and provider
context_changed terminate the description. Provider-rejected unavailable data
exposes no sample; a falsely successful malformed endpoint/bracket fails closed. A
provider context_changed includes within-pair transition or identity drift;
it is never silently converted to a partial miss. Explicit terminal identity/
permission provider errors are retained over a racing later child timeout or
output fault; cooperative cancellation from a latched deadline still maps to
the actual timeout reason. No retries/fallback.

Result (screen_describe_v2) keeps atomic:false, uiStateVerified:false,
deviceQualified:false, released private frame, stored G1 geometry and optional
typed OCR. Requested context fields:

| Field | Meaning |
|---|---|
| status | partial, or context_changed for two differing known same-source endpoint bundle observations |
| consistency | endpoints_equal_unverified, context_changed, unknown |
| before, after | each has ok, code, status (observed/unknown/unavailable), exact bounded bundleId (or null), source (or null), startedMonoMs, firstObservedMonoMs, observedMonoMs, completedMonoMs (null on failed endpoint) |
| captureStartedMonoMs, captureCompletedMonoMs | exact monotonic capture-call bracket, not pixel acquisition time |
| atomic, pixelOwnershipVerified, uiStateVerified | false |

Two valid observed endpoints with the same source and exact same bundle
report endpoints_equal_unverified. Different actual bundles with the same
source report context_changed. Unknown/absent/failed endpoint or incomparable
sources report unknown (never infer Home/SpringBoard or absence). Top-level
status is partial unless known comparable endpoints differ; top-level
consistency is foreground_endpoints_equal_unverified / context_changed /
unknown. Warnings keep ui_state_not_atomic and ui_mapping_unverified,
identify AX unavailable and foreground_pixel_ownership_unverified, and
flag incomplete or changing foreground evidence. Known endpoint observations
must have ordered monotonic sample times within the description and surround
the capture-call bracket; malformed/inconsistent metadata fails closed.
Equal endpoints cannot exclude A→B→A transitions, state changes within the
same app, scene/overlay differences, or stale/composited pixels. No app/PID
ownership, app name, other PII, AX data, UI-to-capture mapping, pixels, raw IDs,
or verification is manufactured.

Optional direct bundle identities are bounded by the S4d maximum of 255 ASCII
characters per endpoint. The full reply remains bounded by existing 8192..65536
byte option and inherited native output budget; oversized optional OCR text
still drops the entire OCR component, rather than truncating content. No
context or pixel content is sent to an external controller/route. The example
ScreenDescribeContext.tl is common to both native flavors and preview-only by
default; it logs no pixels, foreground bundle or OCR text.

Validation: the old no-context description suite remains intact; new
Node/source/common-example, portable typed context/lifecycle and Apple controlled
JSCore/Foundation fixture cover exact pair/capture/geometry/OCR order,
one capture/release, endpoint comparison/unknown/error, strict manifest and
Boolean mode, budget/TTL/stop/owner and no invented pixel provenance. Existing
legacy D1/AX/TCP/RAW and foreground adapters are unchanged. Actual Apple Q1,
Q2 package and Q3 physical device are separate from portable Windows/MSVC.
No CI/device action.

Final Windows/MSVC: strict SDK final checker 31 portable C++ executables
plus Node/source PASS; full final executable/source regression 111/111
(434s), zero failures/retries. Three focused final foreground/wait/context
core executables also passed. Manifest 110 independent checks, 0 unsupported.
Apple Q1/Q2/Q3 NOT RUN. Next: evaluate separately scoped typed ui.snapshot
with explicit accessibility authorization and partial/device-unqualified
metadata; do not add raw AX or UI-to-pixel claims to this description.
