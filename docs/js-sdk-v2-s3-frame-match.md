# S3k — Fixed-scale matchImage of retained private resources

S3k implements the shared Core API after S3j. There is exactly one native
captured frame and one already-decoded native image; the matcher never
recaptures, reopens a path, calls a legacy task, or converts/copies pixels
on its hot path.

```js
var opened = device.image.open('sample.png');
// Require opened.ok; use the owned ImageHandle.
var captured = device.screen.capture({ttlMs: 5000});
// Require captured.ok; use the owned FrameHandle.
var found = captured.value.matchImage(opened.value, {
    region: {x: 0, y: 0, width: 64, height: 64, space: 'frame-pixels'},
    minScorePermille: 950,
    step: 1
});
```

Exactly two arguments. The image must be a genuine ImageHandle issued by
the same run. The private captured WeakMap methods cannot be intercepted
by script-level prototype changes; cloning or wrapping a handle does not
grant identity. Native token and lease checks independently enforce that
both resources were issued by the same current SDK run.

### Geometry and score

- Region is entirely inside the actual stored frame, integer x/y/w/h, positive
  width/height; the unscaled image must fit entirely inside that ROI. No
  clamping, automatic geometry conversion, resizing or multiscale fallback.
- Anchor lattice starts at the ROI top-left; `step` is integer 1..1024 default
  1. All template pixels contribute at each sampled anchor.
- Threshold integer `minScorePermille` 0..1000 default 900. RGB absolute
  differences of stored premultiplied pixels (alpha is not an independent
  channel or mask) are summed, with 64-bit arithmetic. Score =
  floor(1000 × (765 × image pixels − SAD) / (765 × image pixels)).
  No rounding up at the threshold. Same score for identical stored RGB
  in BGRA or RGBA.
- Completed best anchor wins; equal scores use the earliest row-major anchor.
  An exact first match is globally optimal. A completed result is
  `{matched:true, scorePermille:1000, rect:{x,y,width,height,space:'frame-pixels'}}`
  or `{matched:false, scorePermille:<best>, rect:null}`. No coordinates are
  returned for completed miss; errors contain no partial result.
- Worst-case anchor count × template pixels must be ≤16,777,216 RGB pixel
  comparisons before any pixel read. Each comparison includes three channel
  differences. Reduce ROI or use explicit anchor step when needed. Stored
  frame geometry remains capped at 8 Mi pixels for this reader; template at
  4 Mi pixels. This is intentionally not the old implicit scale/skip algorithm.
  Three-second cooperative deadline, stop polling at most every 1024 comparisons
  and at each anchor row; inherited caller output/deadline and frame TTL apply.

### Native integration and ownership

Both private image decoders now retain a compact device-RGB premultiplied
pixel buffer. Root uses the existing `zx_renderBGRAFromCGImage`; TrollStore
uses existing `TLinkRGBADataFromCGImage`. The encoded bytes are descriptor-
pinned and decoded once on open. Both reserve bounded decoder staging and
4 bytes/pixel retained payload in the existing native vision ledger. Legacy
Root OpenCV grayscale image decoder, legacy global stores, TCP tasks and
RAW/controller consumers are unchanged. No lazy decoding backing survives.

`TLinkJSFrameMatch.h` scans borrowed immutable rows directly, with exact RGB
channel order. Root's `TLinkSDKFrameReadRoot.inc` uses the existing snapshot
owner/TTL and native compute gate. TrollStore uses the existing session/run/
generation-scoped `TLinkSDKOwnedFrameScan` and native compute gate. Both rejoin
the live frame store after native work and again after reply construction.

An image lease retains both native payload and private slot charge throughout
the synchronous operation, including a reentrant close. No stale image,
foreign run, replaced endpoint, closed frame, expired frame, revoked license,
cancelled or over-budget operation may publish a successful result. Last
native frame validation is followed by local image/frame identity checks, not
an arbitrary callback. Root checks task19, 66, 48 and 68, TrollStore current
script/automation and exact session generation. S3k initially required `image.open`, `screen.capture`, and `frame.matchImage`.
S3l adds cropped ImageHandles: `frame.matchImage` and `screen.capture` remain
required, plus `image.open` for an asset-origin image or `frame.crop` for a
crop-origin image, checked from immutable native provenance. Helper remains
unsupported; no helper RPC, entitlement or remote permission has been added.

### Tests

Local final candidate: **111/111 PASS** in 360 seconds (110 workflow checkers
plus diagnostics runner unit) on Windows MSVC in one full run, no failures or
retries. Strict SDK ran 22 C++ executable fixtures including 2,000 scalar
RGB oracle cases. The earlier focused fixture narrowing warning was repaired
without weakening /WX. Apple-native branches were not executed.


- Same on-disk `FrameMatch.tl` script and sample PNG with controlled Root and
  TrollStore host identities, strict options/data descriptors, WeakMap identity,
  closure, preflight, cancellation and no recapture/reopen.
- Portable independent scalar oracle checks BGRA/RGBA and padded rows,
  score boundaries, tie order, work admission, cancellation, both private
  leases and held-reader accounting. Existing SDK/core/checker set retained.
- Apple fixtures compile actual Root BGRA and TrollStore RGBA rasterizers and
  owner-bound matching adapters with controlled pixels; shared Foundation/
  JSCore tests use controlled host while exercising actual native bootstrap
  and ImageIO. These require macOS and do not qualify iOS device behavior.
- Legacy source hashes remain protected by the exact S3k inverse ahead of S3j.

Next: [S3l frame.crop](js-sdk-v2-s3-frame-crop.md) into an owned ImageHandle
with the native allocation ledger, then wait.image composition using match.
No physical performance gain is claimed until exact device benchmark.
