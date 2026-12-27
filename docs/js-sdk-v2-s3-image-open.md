# S3j — Private owned ImageHandle from bounded bundle assets

This is the next remaining Core resource tranche following S3i and the S4a–c
read-only continuations. It completes source-level asset **open/close** only.

## Contract

```js
var opened = device.image.open('sample.png');
if (!opened.ok) throw Error(opened.code);
var image = opened.value;  // frozen, width, height, deviceQualified:false
try {
    console.log(image.width, image.height);
} finally {
    image.close();         // typed result, idempotent on this issued handle
}
```

Exactly one primitive, relative asset path is accepted; no URI, absolute path,
backslash, colon, dot/parent component, reserved staging name, control character,
overlong component, or non-PNG/JPEG extension. JS uses the existing strict path
preparer; the native descriptor walker revalidates the input independently.
The manifest must explicitly declare `image.open`; `image.close` is cleanup
of the current run's own issued handles. Roots are the already-admitted bundle
descriptor and its literal `assets/` child (not the project path string,
storage directory, arbitrary script file, or legacy image resolver). Directory
descriptors are retained, no symlink traversal, regular single-link file only,
identity checked before/after opening and throughout bounded reads, with
file size/mtime/ctime and leaf/ancestor identity rechecked. A successful
read pins the bytes, not a path to reopen later. Missing asset is `not_found`;
changed identity/content is `context_changed`; unadmitted content is refused.

- Static single-image PNG/JPEG (extension must match ImageIO-reported type),
  upright orientation only (explicit orientation if present must be 1),
  encoded bit depth 1..8. No unsupported animation or rotated EXIF fallback.
- Encoded cap **4 MiB**, decoded geometry **4,194,304 pixels**, max edge 8192.
- **16** live handles per run, **64** private live SDK handles per process,
  bounded staging admission (two), backend native image compute gate (two).
- Decode and publication under inherited 5-second cooperative operation deadline.
  Synchronous decoder work cannot be forcibly interrupted inside the decoder;
  stop/revoke is checked before/after native work and before publishing.
- The result contains width/height and `deviceQualified:false`, with no encoded
  bytes, file path, native ID, pixel format, or global resource ID visible.
  Close is exact private token, idempotent within the issuing run, no global
  or cross-owner cleanup. Terminal scope retires all of that run's resources
  and its bound driver, even if JavaScript retained a callback or license revoked.

## Direct native paths

`TLinkJSImageCore.h` is the private run/thread/epoch/slot lifetime engine,
`TLinkJSImageBindings.h` bridges metadata only, `TLinkJSImageDarwin.h` preflights
the same in-memory bytes using ImageIO. No public native task tunnel.

Root's `TLinkSDKImageRoot.inc` uses the existing OpenCV grayscale decode
(`cv::imdecode(..., IMREAD_GRAYSCALE)`), existing image compute and memory
ledger, dimension/stride checks, and an immutable charged ZXImageObject.
It uses script + task 48 license authorization and the actual run stop callback.

TrollStore's `TLinkSDKImageTroll.inc` uses real ImageIO/UIImage then the existing
native RGBA rasterizer and charge accounting. Session/run/generation and
automation licensing must match at admission and final publication. The
private retained object holds independently rendered RGBA only, not the
potentially lazy CGImage source backed by temporary encoded bytes.
Both reserve bounded decoder staging and retained image charges through the
existing process-wide vision ledger; these are logical payload/staging limits,
not a hard allocator/RSS cap for ImageIO/OpenCV internals.

Private payloads are intentionally never inserted into the legacy global
numeric image stores: otherwise legacy lookup/eviction could bypass ownership
or retire a valid unrelated image. Existing TCP/controller/RAW/task routes,
legacy global stores and policy are untouched. No helper RPC or capability
expansion. Future matching will consume the already-owned immutable payload
through a typed native seam, not re-open the asset. Rootfull grayscale and
TrollStore RGBA presently differ internally; cross-device matching equivalence
is not claimed.

## Tests and next steps

Local final candidate: **111/111** PASS in 362 seconds on Windows MSVC (110
workflow checkers plus diagnostics runner unit, no failures/retries in the
full run). SDK strict native ran 21 C++ executables. Apple-native branches
were not executed; the initial focused check caught and fixed the exact
historical source inverse, before the full run. Independent Apple source
audit also found/fixed a mixed-auto fixture declaration. Neither is Apple
execution evidence.

- `node scripts/check-js-sdk-runtime.mjs --require-native`: shared ES5 strict
  name/path/manifest/helper/cancellation/closed-handle tests, identical on-disk
  example, and portable C++ lifetime, ownership, generation-token, slot/admission,
  reentrant cancellation and charges fixture.
- `node scripts/check-js-sdk-contract.mjs`, `check-modern-image-safety.mjs`,
  `check-image-storage-safety.mjs`, `check-trollstore-frame-safety.mjs` preserve
  independent protocol/source and existing native portable regressions.
- Apple Q1 adds actual Foundation descriptor, ImageIO metadata/raster, JavaScriptCore
  and native TrollStore adapter fixture with controlled providers. These do not
  constitute iOS/OpenCV or device qualification. `--require-apple` requires
  macOS and fails on Windows; Q2 iOS package and Q3 real device remain separate.
- `Examples-JavaScript-v2/ImageOpen.tl` is identical script+asset for both
  native identities; no captures, input, app launch, storage writes or
  package/device changes.

Next candidate: `frame.matchImage(image, options)` validates both private
resource identities and joins the existing frame store; no recapture, path
reopen, cross-owner use or fallback. Design matching score units, bounded
ROI/scale/work, cancellation and publication before exposing it. Then crop,
screenshot, wait.image, OCR and remaining Rich providers. Storage remove and
overwrite remain deliberately unsupported until their distinct race-safe
mutation contract is established.
