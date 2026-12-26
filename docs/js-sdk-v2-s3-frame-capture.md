# S3e — Owned native capture and FrameHandle

Implemented source boundary: Rootfull native and TrollStore native, not Root helper.
The registered Core operations are `screen.capture` (21) and `frame.close` (39).
The manifest has to declare `screen.capture` (required or optional) and the existing script and automation licenses must permit the call.
The provider reports `qualification:not_run`; this is not evidence of physical capture.

```js
var result = device.screen.capture({format: 'native', ttlMs: 1000});
if (!result.ok) throw new Error(result.code + ': ' + result.error);
var frame = result.value;
try {
    console.log(frame.width, frame.height, frame.pixelFormat, frame.coordinateSpace);
} finally {
    var closed = frame.close();
    if (!closed.ok) throw new Error(closed.code + ': ' + closed.error);
}
```

- Optional object has own data fields only. `format` is `native`; default TTL 1000, integer 1..5000 ms. No pixel order conversion is required: Root stores BGRA, TrollStore stores RGBA. Neither has a public pixel-buffer export here. The handle exposes frozen dimensions, true storage pixel format, frame-pixel coordinate reference, requested TTL, deviceQualified=false and close; not a raw ID/token, screenshot, bytes, UI mapping, or orientation claim.
- At most three active native leases per SDK run. The table has a native-only unique epoch/sequence token, owner thread, per-run driver, no reusable public integer identifier. A capture expiring before reply is refused and cleaned up. Explicit close is exact, idempotent for closed/expired entries and remains callable when cancelled or license-revoked. No global cleanup; terminal closes every adopted frame before dropping the driver. A native cleanup error does not become success; the existing native expiry timer remains the backstop.
- One capture under the 5s cooperative operation deadline and native inherited stop/output budget. Metadata is checked again immediately before return; cancelled/failed output rolls back the exact captured id. Existing synchronous native queue operations may wait for a previously admitted non-cooperative operation; no hard wall-time preemption claim.
- Root reuses the existing numeric `captureStoredFrame`/ `releaseStoredFrames` engine with immutable nonempty native run UUID owner tuple, both task 19 and 66 gates and explicit scoped single-id cleanup. An observed legacy kept-screen cache before/after capture is refused, never silently toggled or used. TrollStore binds the exact session/currentRun/generation and inherited frame request budget in the native runner; uses the existing capture, real payload charge, transaction/store/expiry and a typed metadata branch instead of formatting/parsing task 66. The typed main capture samples scale on main with propagated budget; format is RGBA. Scoped native release validates the captured generation/owner and does not use task 67, which remains global for historical numeric clients.
- Shared native store capacity/eviction remains historical (Root 3 / TS 4); a legacy capture may evict a leased frame, and the existing producer can evict other legacy frames according to its store policy. SDK neither calls global release nor promises isolation from independent legacy store activity. We do not widen those independent TCP/controller or legacy routes. Later frame reads must recheck actual native id, stored owner and TTL without recapture. The current close-only handle does not retain expired pixel buffers.
- No new helper permission or RPC. `execution:helper` advertises unsupported and required capability preflight fails. Both Rootfull/TrollStore native can run identical `FrameCapture.tl` bytes using native execution. Image open/close, color, match, crop, OCR, screenshot and physical coordinate mapping remain separate scope.

Source tests run the shared ES5 metadata/owner wrapper and historical exact inverses. Portable C++ checks run cap, expiry, epoch/sequence, owner-thread rejection, cancellation/license revoke/late publication and cleanup errors. Strict Apple test compiles the actual Root adapter against controlled numeric capture/release and uses real JavaScriptCore; the existing TrollStore frame fixture executes the typed producer with controlled CoreGraphics capture/session generation alongside untouched RAW cases. Both actual Apple fixture runs require macOS, and real device capture only the later authorized Q3 matrix.

```sh
node scripts/check-js-sdk-runtime.mjs --require-native
node scripts/check-js-sdk-contract.mjs
node scripts/check-trollstore-frame-safety.mjs
# macOS
node scripts/check-js-sdk-runtime.mjs --require-apple
node scripts/check-trollstore-frame-safety.mjs
```

Windows evidence: SDK native 14 C++ executables and shared JavaScript/source PASS, TrollStore frame portable native C++ PASS, retained legacy contract 61 operations and 103/113/75 bindings PASS. Single full workflow-discovered suite + diagnostic runner gave 109/111 in 321s; historical C1b label/G1 legacy scale failures were fixed with exact hashes and assertion retained. Final targeted rerun 12/12 in 100s; no second full regression or real Apple execution claimed. Manifest remains 110 checks, zero unsupported.

S3f continues this handle with [typed retained pixel queries](js-sdk-v2-s3-frame-colors.md); the original S3e test evidence above describes the close-only tranche.

No package build, install or device action performed. Q2/Q3 outstanding.
