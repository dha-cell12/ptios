# S3l — Independent owned ImageHandle from an exact retained frame crop

S3l adds the next Core operation after fixed RGB match. It uses one already-
captured native FrameHandle; there is no screen acquisition, image-file read,
resizing, format conversion, global image ID or legacy task request.

```js
var captured = device.screen.capture({ttlMs: 5000});
if (!captured.ok) throw Error(captured.code);
var frame = captured.value;
var cropped;
try {
    cropped = frame.crop({x: 10, y: 20, width: 40, height: 30, space: 'frame-pixels'});
    if (!cropped.ok) throw Error(cropped.code);
} finally {
    frame.close();
}
// Source frame is closed; cropped image has its own independent native lifetime.
if (cropped && cropped.ok) cropped.value.close();
```

Contract: one data-only rectangle; integer x/y ≥0, positive integer width/
height, optional `space:'frame-pixels'` only. The rectangle must be wholly
inside the stored frame; no implicit clamp/mapping. Source frame reader remains
capped at 8 Mi pixels, crop ≤4 Mi pixels and edges ≤8192. Invalid plan fails
before native pixel reads or allocation.

The existing native image ledger is charged 4 bytes per cropped pixel before
allocating an independent compact payload. Shared cap: 16 private ImageHandles
per run, 64 SDK-private live handles per process (assets and crops combined);
the existing native vision compute and SDK staging/admission limits remain.
The sole necessary copy preserves BGRA (Root) or RGBA (TrollStore), including
alpha bytes, from the exact retained row/stride to compact independent storage.
Copy stops cooperatively at most every 4096 bytes; operation has a 3-second
cooperative ceiling, inherited deadline/output and actual source frame TTL.
No partial bytes/handle are returned on invalid/failed/cancelled/expired crop.

The public result is the same frozen opaque ImageHandle (width, height,
deviceQualified:false, close) as image.open. It carries no public token,
source frame ID, native path, or pixel bytes. Native lease keeps the allocation
and private slot alive for in-flight reads, even after close. Source frame
close/expiry **after successful publication** does not invalidate the independent
image. At publication, both resources must still be live, owned by exactly this
run and the immutable crop's exact source frame token; the native frame store
is rejoined again after reply serialization. Pending allocations are discarded
on final owner/TTL/generation/license/output/cancel failure. Terminal cleanup
retires all private images, not unrelated images.

## Capability policy

Crop declares `screen.capture` and `frame.crop` and retains independent
`image.close` cleanup. No `image.open` or bundle asset permission is required
to crop. Root uses native script/task19, retained frame/task66, image creation/
task48 and exact run; TrollStore uses script/automation and pinned session/run/
generation. Existing helper, external TCP/RAW/controller, global image store,
asset descriptor and licensing boundaries are unchanged.

For `frame.matchImage` introduced in S3k, the native lease has immutable
`Asset` or `Crop` provenance. Both require `screen.capture` and
`frame.matchImage`; the specific template source must also have its manifest
declaration (`image.open` for Asset or `frame.crop` for Crop). Crop-only
scripts do not gain filesystem read permission. The trusted private native
entry/lease verifies origin and original frame token. JS uses the same
captured WeakMap object identity and frozen image wrapper for both sources.

## Native integration and tests

Local final candidate: **111/111 PASS** (351 seconds) on Windows MSVC in one
full run: 110 workflow checkers plus diagnostics runner unit, no failures or
retries. Strict SDK ran 23 native C++ executable fixtures including 1,176
exact padded ROI scalar oracle cases. Apple-only branches were not executed.

- Shared `TLinkJSFrameCrop.h` bounded direct row copy and validation, with
  explicit alias, length, stride, ROI and cancellation refusal.
- Root `TLinkSDKImageRoot.inc` retains existing native frame snapshot and
  reserves SDK image pixels in the same native image memory ledger.
  TrollStore `TLinkSDKImageTroll.inc` allocates independent native RGBA NSData
  after the existing compute gate, with pinned exact session generation.
- `Examples-JavaScript-v2/FrameCrop.tl` has only one capture and no asset;
  exact crop matches its current source, closes frame then image.
- Portable fixtures compare exact bytes against scalar per-pixel oracle,
  include padded BGRA/RGBA/alpha, containment/alias/size/work limits, cancellation,
  shared asset+crop cap, foreign frame, forged origin, held image lifetime,
  expired source final publication and rollback.
- Apple Q1 fixtures wire actual Root and TrollStore native copy/admission
  adapters, plus actual Foundation/JSCore crop-only manifest and origin
  substitution tests. They require macOS; no iOS package or device qualification
  follows merely from fixtures. Existing exact historical source guards remain;
  S3l has its own reversible delta ahead of S3k, no frozen hash updated.

Next: [S3m device.wait.image](js-sdk-v2-s3-wait-image.md) using the existing
owned ImageHandle and repeated bounded captures, with no image reread or
implicit retry of terminal errors. Screenshot/OCR/UI Rich remain separate.
