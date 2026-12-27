# S3m — Owned ImageHandle wait with bounded native observations

`device.wait.image(image, scanOptions, timing?)` uses the same frozen private
ImageHandle already created by `device.image.open` or `FrameHandle.crop`. It
does not reopen an encoded file or allocate/replace the source image; the
caller continues to own and close that image.

```js
var opened = device.image.open('sample.png');
if (!opened.ok) throw Error(opened.code);
try {
    var result = device.wait.image(opened.value, {
        region: {x: 10, y: 20, width: 120, height: 80, space: 'frame-pixels'},
        minScorePermille: 950,
        step: 1
    }, {timeoutMs: 5000, intervalMs: 100});
    console.log(result.code, result.value);
} finally {
    opened.value.close();
}
```

### Timing and result

Exactly two or three arguments: genuine ImageHandle from this run, S3k fixed
scale `frame.matchImage` options, and optional existing wait timing.
Data-only integer ROI, step 1..1024 default 1, threshold 0..1000 permille
default 900. Timing timeout 0..300000 default 5000 ms and interval 1..60000
default 100 ms, both integer. Unknown keys/getters/symbols/coercion are refused.
The image fit, possible supported native ROI geometry, and 16 Mi pixel-
comparison worst-case bound are checked **before** acquiring the screen; the
actual frame containment is validated by the native matcher afterward.

The shared monotonic loop clips sleep to the wait deadline, rejects backward
or non-progressing clocks, and permits at most four nested waits. A positive
timeout sets one absolute steady-clock deadline shared by all observations,
and a nested wait inherits the earlier parent deadline. Timeout zero permits
one immediate probe; nested zero still honors its parent. Standalone zero has
no added wait deadline but still obeys existing native child operation ceilings.
Only a **completed miss** can lead to another observation; errors, cancellation,
expired/native owner mismatch, revoked permission/license, output/work limits
and cleanup failures stop with no retry.

Success returns the existing `wait_v2` envelope:
`{ok:true,code:'ok',value:{schema:'wait_v2',kind:'image',matched:true,attempts,
elapsedMs,timeoutMs}}`. Deadline exhaustion is code `timeout`, matched false
with the same wait metadata. A child-native timeout before the overall wait
deadline remains the original failure. No matched point, rect, score,
FrameHandle, token, pixel buffer or touch target escapes this observation.
It is a historical visual observation, not evidence today’s UI is still there.

### One private native observation

The shared JS loop passes the existing ImageHandle identity (private WeakMap
token) and the exact absolute monotonic deadline into a private typed
`waitImageProbe` host callback. It obtains an ImageLease and verifies immutable
origin, exact owner/run/endpoint and match/capture authorization before capture.
The source image lease stays alive throughout the synchronous probe.

The private helper `TLinkJSWaitImageProbe.h` calls the existing
`Frame::Run::capture`, `matchImage`, and exact `close` **once** for each admitted
observation (with capture TTL 5000ms). There is no new native capture/matcher,
rasterization, template decode, global cleanup, raw task, helper RPC or
transport tunnel. Absolute deadline is converted from the common steady-clock
milliseconds to native nanoseconds with overflow/upper-bound checks, and clipped
to the inherited caller budget and existing per-probe cap. Capture child ≤5s;
match child ≤3s, both clipped to the same overall deadline and actual frame TTL.
The native drivers' compute, memory, owner, generation, dual lease and final
live frame store rejoin are reused unchanged.

Capture failure retains no newly published JS-visible handle. After capture,
guarded frame retirement is attempted on every exit, prior to returning,
sleeping or advancing a poll. A close failure after successful match/miss is
a failure, never success or another probe. If match and cleanup both fail,
preserve the primary error; existing terminal run cleanup owns any unretired
native frame. Explicit cleanup closes only its temporary frame; existing native
frame capacity, TTL and eviction rules remain unchanged. The caller-owned
source image is never closed by the wait. Capture admission can run on the
native main queue; image identity is rechecked exclusively by the owner thread
before and after that synchronous capture. Native image authority and caller stop
are rechecked after retirement and reply preparation. Native synchronous
work remains cooperative; no hard-stop or physical timing benchmark is claimed.

### Manifest and qualification

Manifest declares `wait.image`, `screen.capture`, `frame.matchImage` plus the
actual template source intent: `image.open` (asset origin) or `frame.crop`
(cropped origin). Required preflight refuses unavailable native drivers or
missing declaration before module evaluation. Every observation rechecks
manifest and genuine native provenance; a crop-only script cannot reopen
assets. Root script/task19, image task48, retained frame task66 and match task68
gates are preserved; TrollStore current session/run/generation + script/
automation gates remain unchanged. Helper remains unsupported. Existing TCP,
RAW, controller and legacy Smart Wait are unchanged.

`Examples-JavaScript-v2/WaitImage.tl` is native common script/asset and defaults to preview
(enabled:false; enable only after selecting the ROI/template in scenario.json).
Preview opens no asset or capture; enabled path opens the image once and closes
it after the wait, with no input or touch.

The shared Node tests exercise same example bytes on both controlled identities,
crop-only use, no asset reopen, nested deadline/zero probe, stop/errors and
strict option/WeakMap handling. The portable C++ probe fixture tests exact
absolute nanosecond ceiling, license/owner/ROI refusal before capture, completed
miss/match, capture/match/cleanup failure and exception, source/foreign lease,
unrelated retained frame and terminal cleanup. Actual Apple Foundation/JSCore
controlled asset/crop wait fixtures include native budget TLS, deadline clipping,
closed/forged/missing declarations, cancellation after capture and exact
release counts, including the native cross-thread capture admission callback.
They require macOS; device/package qualification is independent.

Windows MSVC regression: 24 strict SDK native C++ executables plus the shared
Node/source cases. Full 110 manifest checkers + diagnostic runner unit: **111/111
PASS** (345s) in one run; the final capture admission fix was in place before
the strict SDK runtime checker. No retry or Apple Q1/Q2/Q3 claim.

Next: [S3n typed frame.ocr](js-sdk-v2-s3-frame-ocr.md) is now source-wired. Evaluate screenshot and remaining Rich providers after
checking existing Apple evidence and contracts. Q1/Q2/Q3 remain separate.
