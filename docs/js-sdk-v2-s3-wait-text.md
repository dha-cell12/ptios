# S3o - Bounded owned-frame Tesseract text wait

`device.wait.text(expected, options, timing?)` (registry operation 74,
Rich capture/run, capability wait.text) is the same synchronous visual wait
on native Rootfull and TrollStore. It composes the existing S3n typed Tesseract
provider and does not invoke a raw Task 91 route or experimental Vision OCR.

```js
var result = device.wait.text('READY', {
    region: {x: 40, y: 100, width: 335, height: 120, space: 'frame-pixels'},
    language: 'eng', psm: 7, scaleUp: 2, thresholdMode: 0,
    matchMode: 'contains', caseMode: 'ascii-insensitive', minConfidence: 60
}, {timeoutMs: 5000, intervalMs: 200});
console.log(result.code, result.value);
```

### Literal match/options

Two or three arguments exactly. Expected text must be a nonempty primitive
strict UTF-8 string, 1..512 encoded bytes, no embedded NUL. The options record
uses the existing [S3n OCR options](js-sdk-v2-s3-frame-ocr.md) (strict contained
integer frame ROI, model identifiers, PSM 6/7/8, scale 1..4, threshold 0..2,
whitelist ≤256 bytes). The default language is eng; all selected models must
be installed in the existing native location. All three optional match fields
are data-only and bounded:

| Option | Contract |
| --- | --- |
| matchMode | contains (default) or equals; literal match, no regex/backtracking |
| caseMode | exact (default) or ascii-insensitive; only ASCII A–Z fold to a–z |
| minConfidence | absent/null = no threshold; otherwise integer 0..100 inclusive |

The native matcher compares valid UTF-8 byte sequences; it does not trim input,
normalize Unicode, remove accents or apply locale-specific Unicode case folding.
For example Vietnamese uppercase Đ and lowercase đ remain different in both
modes. OCR text itself reflects existing native engine output. With an explicit
confidence threshold, unavailable native confidence never satisfies it (even
threshold 0); a result below the threshold is a **completed miss**, not an
error. Empty OCR text is also a completed miss. The portable KMP literal scan
is linear in bounded recognized text (≤16KiB) and the needle (≤512 bytes), with
stop checks during the scan. It publishes no recognized text, confidence, box,
coordinates, FrameHandle or raw token.

Shared JS/native validation refuses unknown keys/getters/symbols/coercion,
malformed Unicode, regex/unsupported modes, out-of-range numeric options and
OCR ROI/work that cannot fit any supported native frame before capturing.
Actual ROI must still fit the captured frame and existing resource policy; an
impossible current ROI is an error, never a clamped search or retry. The shared
S3n limit remains 4,000,000 scaled pixels with 12MiB visible gray cap and
existing per-process native memory/compute/admission limits.

### Timing / result

Timing is the same strict wait record as wait.image: timeoutMs integer
0..300000 (default 5000), intervalMs integer 1..60000 (default 100), monotonic
clock and a maximum of four nested waits. Positive timeout uses one absolute
steady-clock deadline; nested waits inherit the earlier outer deadline.
Standalone timeout zero permits one immediate bounded native observation,
with no added wait deadline; nested zero still honors its parent. The shared
loop sleeps only after a completed miss and clips sleep to the deadline.
Cancellation or failure (busy, expired, context/owner change, license/permission,
native OCR/worker failure or output limit) ends the wait; none triggers an
automatic retry or is converted to a miss. Native timeout before the actual
whole-wait deadline remains the original failure. Wait-deadline exhaustion uses
the existing wait_v2 summary and no retry. An attempt counter means a shared
loop admission; when the deadline expires between admission and the final
pre-probe clock check, it can count a boundary attempt without a physical capture.

Success returns:

```js
{ok:true, code:'ok', value:{schema:'wait_v2',kind:'text',matched:true,
                           attempts:1,elapsedMs:200,timeoutMs:5000}}
```

Deadline exhaustion returns code timeout and matched false, same summary shape.
Other failures return normal SDK errors, never partial recognized output. A
match is a historical observation, not proof of present UI or a tap target.

### Private native probe and frame lifetime

The bootstrap requires wait.text, screen.capture and ocr.tesseract declarations;
required native preflight refuses absent/unauthorized/unbound providers. The
private host rechecks all three declarations for every observation, requires
existing capture and OCR authority, and checks strict options before capture.
Root native task 19/66/91 and TrollStore script/automation + session generation
stay intact. No helper, new permission, raw task tunnel or arbitrary path.

One observation uses the existing owned Frame::Run capture (5000ms TTL),
typed OCR and bounded native matching. The same exact absolute steady-clock
wait deadline is converted using the visual probe policy: clipped to inherited
caller budget and 8s per-probe ceiling. Existing capture child ceiling 5s,
OCR child ceiling 5s additionally clipped to the **same frame token expiry**;
existing OCR queue/isolated worker 3s request deadline still applies. The frame
TTL starts before native capture, not after, and is never refreshed. A slower
capture can leave less OCR time. Capture's native main-queue callback consults
only caller stop/budget, never the JS owner's Frame::Run lease. The OCR worker
uses its existing thread-safe native budget and scoped frame join. The matching
code runs on the owner thread while the frame is live and revalidates the native
frame again immediately before exact close. The final bool is serialized and
provider/owner authorization and stop rechecked after close. The internal OCR
text cap/inherited output budget is enforced for both flavors; actual private
reply is bounded to 128 bytes, and OCR text is never sent across the JS host.

The guard attempts exact close before any reply, sleep or subsequent poll,
including native failure/exception/cancellation. If capture fails after native
publication, existing Run cancellation/retirement is retained. If close fails,
no success or new observation is returned; a primary OCR/capture error is
preserved and existing terminal run cleanup retains responsibility for an
unretired lease. Cleanup closes only the temporary frame; it never releases a
caller-owned frame, and existing native capacity/TTL/eviction behavior remains.
The existing three-frame run cap still applies (busy if full). Native operations
remain cooperative; a hard-stop or physical recognition latency is not claimed.

### Example and qualification

`Examples-JavaScript-v2/WaitText.tl` defaults to preview (no capture), with
explicit text, ROI, model, match and timing in scenario.json. Enabled takes
exactly one capture/OCR/close per admitted observation, no input/launch effect,
using identical native bundle bytes across Root/TrollStore.

New Node/source checks cover identical preview/enabled examples, data validation,
zero/nested/absolute deadline, non-retryable provider faults and no native OCR
text exposure. Portable C++ uses a 3,000-case scalar literal matching oracle,
Unicode/ASCII modes, confidence, bounded cancellation, pre-capture authority,
exact frame/TTL and primary-vs-close failure behavior. The extended Apple
Foundation/JSCore controlled OCR fixture checks native main-queue-style
admission, absolute wait/frame budget, real hosted calls and cleanup. Apple
actual fixtures, Q2 packages and Q3 physical device are separate NOT RUN here.

S3o final Windows/MSVC regression: **111/111 exit PASS** (340s), one
full run on the final candidate, 110 manifest checkers plus diagnostic runner
unit; zero failures/retries. Strict SDK executed 26 portable C++ executables,
including the 3,000-case literal matcher oracle. Native-budget/exact frozen
OCR helper, OCR P0/P1 and Root/TS OCR checkers passed. Manifest 110 checks,
0 unsupported. Actual Apple Q1, package Q2 and device Q3 remain NOT RUN locally.

Next: [S3p scoped screenshot](js-sdk-v2-s3-screenshot.md) is now source-wired. Evaluate remaining owned-frame APIs and Rich providers,
then S5 example/replay migration with actual qualification evidence.
