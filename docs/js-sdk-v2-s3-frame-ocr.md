# S3n - Owned stored-frame Tesseract OCR

One SDK v2 call, the same native script on Rootfull/TrollStore; no helper OCR
lane. The registry already defines operation 38 with capability
`ocr.tesseract` (Rich, capture, handle scope). This tranche installs the typed
`FrameHandle.ocr(options)` method, not a generic OCR/task dispatcher.

```js
var captured = device.screen.capture({ttlMs: 5000});
if (!captured.ok) throw Error(captured.code);
try {
    var result = captured.value.ocr({
        region: {x: 40, y: 100, width: 335, height: 120, space: 'frame-pixels'},
        language: 'vie+eng',
        psm: 7, scaleUp: 2, thresholdMode: 0, whitelist: ''
    });
    if (result.ok) console.log(result.value.text, result.value.confidence);
} finally {
    captured.value.close();
}
```

### Strict contract

Exactly one own-data options record with a required contained integer positive
ROI in original stored frame pixels. Unknown keys, getters, symbols, coercion,
fractions, point/UI coordinates, implicit full-screen bounds and clipped ROI
are rejected. No recapture; OCR reads a retained native frame and makes only
the necessary bounded grayscale ROI/engine work copy. No screenshot file/URL
or arbitrary filesystem path is accepted.

| Option | Contract |
| --- | --- |
| region | x/y >= 0, width/height >= 1, strictly inside the existing frame; optional space is frame-pixels |
| language | default eng; one to three distinct lower-case model names, each 2..16 ASCII characters, starts a-z then a-z/0-9/underscore, joined with + |
| psm | 6 (single block), 7 (single line, default), 8 (single word) only, common actual modes |
| scaleUp | integer 1..4, default 2 |
| thresholdMode | 0 none/default, 1 Otsu, 2 adaptive Gaussian; same options, native preprocessing may differ |
| whitelist | optional primitive valid UTF-8 string, max 256 bytes, no NUL; default empty |

All requested models must be installed at the existing configured Tesseract
model location on the respective runtime. Names cannot express paths, config
files, special Tesseract switches or duplicate languages. No auto-install or
model enumeration is exposed by this API. Fixed OEM request 1 (LSTM), using
each existing native engine and its configured behavior; TrollStore retains its
engine-init fallback policy. OCR engine/model versions, raster conversion,
preprocessing and confidence can differ, so cross-flavor text/latency identity
is **not** claimed. Native processing enforces the existing 4,000,000 scaled
pixel bound and 12MiB visible grayscale limit, plus actual memory/admission
gates (a valid theoretical plan may still return busy).

Success has exactly the OCR value fields:

```js
{ok:true, code:'ok', value:{engine:'tesseract', text:'recognized text', confidence:83.25}}
```

Confidence is native approximate 0..100, null when unavailable. Empty
recognized text is a valid result, not a timeout. Strict UTF-8 text (max
16KiB, no embedded NUL), finite confidence and exact encoded envelope (max
64KiB) are checked before publication. No native ID, pixels, private path,
worker diagnostic, engine configuration, bounding boxes or touch target
escapes. Error envelopes contain bounded standard SDK codes, not raw response
fields or potentially sensitive native details; no automatic retry or prefix
result after error.

### Owned native adapter

Manifest explicitly declares both screen.capture and ocr.tesseract. Required
preflight refuses missing declaration or unbound/denied native provider; a
script cannot invoke private host callbacks directly. The existing native
license/authentication, owner run/session/generation and frame-store identity
are validated before, during permitted checkpoints and after OCR, then again
at final result publication. Closing, replacing, expiring or evicting the frame
never publishes stale OCR success. A caller owns and closes its existing frame;
OCR does not release all frames or make a new capture. No raw task route,
external TCP/RAW/controller or new helper authorization is installed.

The binding clips the native task's 5s outer ceiling to the same steady-clock
frame-token expiry and inherited budget; existing 3s OCR worker/engine
admission remains in force. Frame expiry, timeout, cancellation, owner/license
or compute/memory failure refuse publication, including after recognition. Native
operations are cooperative, not a guaranteed hard interrupt or physical latency
benchmark. Using the existing 5000ms capture TTL is advisable for a cold OCR.

Root: one exact SDK-owned retained BGRA frame; task 19/66/91 gates, existing
bounded ROI copier and native image gate, visible grayscale memory charge,
serialized Tesseract queue, two active/queued requests and two cached engines.
The trusted typed adapter checks exact snapshot identity before/after conversion
and before publish. The worker does not invoke owner-thread JS frame state;
budget TLS is propagated, and the caller rechecks the live lease. Root checks
all requested fixed-root model files before entering ROI/engine work, and the
SDK result bypasses legacy Base64/wire formatting.

TrollStore: existing script/automation license/session generation and exact
native frame/store/pixel checks; one OCR compute/memory admission and existing
white-composited gray crop. The existing isolated child, bounded anonymous FD
transport, 3s request budget, stop poll and retirement/reaper remain. Only the
private worker boundary encodes its existing canonical metadata/result, never
an external task route. Its validated reply is decoded once to typed text and
confidence; error text/path never reaches the script. Explicit live-store checks
reject retirement while the typed request is in flight; the pre-existing raw
Task 91 behavior (including legitimate legacy snapshot lifetime) is unchanged.

`Examples-JavaScript-v2/FrameOCR.tl` is the identical native manifest/script
for both flavors with a preview default (no capture) and explicit scenario
options for an authorized manual test. Enabled makes one capture, one OCR and
one exact close; no input. Legacy OCR paths remain unchanged and protected by
existing tests and exact historical inverse.

### Qualification

Windows targeted Node/shared example and portable C++ tests exercise strict
arguments, model-token grammar, UTF-8, ROI/work caps, owner thread/expiry,
provider/license/stop, output and final join. Native Root and TrollStore OCR
checkers plus their existing regression fixtures are preserved. Apple-only
Foundation/JSCore controlled backend and actual stored-frame/engine-worker
fixtures are wired but not run here. Root/TrollStore package builds (Q2) and
actual device OCR result/performance (Q3) remain separate, NOT RUN.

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

Next: [S3o bounded typed wait.text](js-sdk-v2-s3-wait-text.md) is now source-wired; evaluate remaining
screenshot/storage/Rich operations after checking qualification evidence.
