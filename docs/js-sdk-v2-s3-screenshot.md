# S3p - Native scoped screenshot (exclusive managed file)

`device.screen.screenshot(options)` (registry operation 22, Core, capture/run)
creates a bounded PNG or JPEG in the script project's managed storage directory.
Rootfull and TrollStore share the typed API, native encoder and storage
publication fence. Not a screenshot-to-album API, arbitrary path/raw task or
pixel buffer return. No helper route.

```js
var result = device.screen.screenshot({
    path: 'sample.png',
    format: 'png',
    region: {x: 0, y: 0, width: 320, height: 200, space: 'frame-pixels'}
});
if (!result.ok) throw Error(result.code);
console.log(result.value.width, result.value.height, result.value.bytesWritten);
```

### Contract

One data-only options record exactly. Required primitive path is relative to
this admitted project's bundle/storage/ (e.g. sample.png, not /tmp/sample.png,
not an asset, script, system or album path). Existing storage path component,
UTF-8, depth, descriptor/ownership and reserved staging-name checks apply. Parent
folder must already exist and be eligible; no arbitrary directories are created.
Unknown keys, accessors, symbols, coerced types, traversal, symlinks, existing
files and incompatible filename extensions are refused. Explicitly supported:

| Option | Contract |
| --- | --- |
| format | png (default; path ends in lowercase .png), jpeg (path ends in lowercase .jpg or .jpeg) |
| quality | JPEG only, integer 1..100, default 85; PNG is lossless, no caller quality option |
| region | optional/null for whole frame, otherwise contained integer x/y/width/height in frame-pixels; width/height >0, no point/UI mapping or clamping |

Output is opaque RGB (ignore source alpha), original captured-frame row/ROI
orientation, no visual resizing. JPEG is lossy. No guarantee of color-calibration
or rendering/coordinate parity beyond native stored frame pixel orientation.
Output ROI ≤4Mi pixels and encoded file ≤4MiB; original native source frame
uses existing 8Mi-pixel color reader ceiling. A malformed or impossible ROI
is checked before capture; actual frame dimensions and native memory/compute
limits can still reject a valid plan. The shared encoder validates static
ImageIO format/type, upright single frame and exact width/height; the writer
independently checks its format signature/terminator. No file created if the
encoded data cannot satisfy the size/shape/resource bounds.

Success returns only metadata (the caller already knows its relative path):

```js
{ok:true, code:'ok', value:{format:'png',width:320,height:200,bytesWritten:12345,
                           created:true,mode:'createExclusive',atomic:true,crashDurable:false}}
```

No pixels, Base64, arbitrary absolute path, native frame/ID or writable binary
handle exposed. Existing destination yields code context_changed, reason
`destination_exists`, and is not touched. A postpublication uncertainty is
`outcome_uncertain` with effect maybe_created, retryable false; do not retry
blindly or remove any destination to conceal uncertainty. Before publication,
known cancellation/permission/bounds/encoding/busy/path failures are safe typed
errors with no new destination. The same 32 create-attempts-per-run quota and
four-process-operation admission shared with text/JSON writes apply.

### Native capture and exclusive transaction

The manifest explicitly declares both screen.capture and screen.screenshot;
this latter capability authorizes only this managed binary image creation,
not a general binary-write API, text/JSON overwrite, file deletion or album
access. Capability requires both existing native provider and support for the
exclusive rename primitive; no helper fallback. Existing script/capture/image
license gates remain (Root tasks 19/66 and screenshot task 29; TrollStore script
and automation feature plus exact native run/generation). Before capture the
writer validates the destination, proves its absence, admits and pins the
managed project/storage ancestor descriptor walk, and invokes the typed
producer only after these checks and native authorization. The same walk is
retained and rechecked across capture/encode, staging, exact content readback,
authorization renewal and final identity checks/publication. No separate native
file path/temporary file API is called by the encoder.

The producer creates one temporary owned FrameHandle using the existing
capture driver. Root supplies the exact retained BGRA snapshot, TrollStore the
exact retained RGBA snapshot, within the current native compute gate and image
memory ledger. The shared Apple ImageIO encoder uses a pinned in-memory pixel
provider, exact contained native crop, PNG/JPEG destination and a capped byte
consumer; it does not recapture or write an image to an arbitrary native path.
It ignores alpha and verifies encoded metadata. A conservative visible native
charge covers source workspace, ROI workspace, both capped encoded/data buffers
and fixed overhead (not a claim of precise opaque codec memory). The move-only
encoded payload retains the native charge through the immutable file data
consumer's lifetime. Frame owner, token and exact live native store are
rejoined before encoding/publication; the temporary frame is closed before any
file stage can begin. Any capture/encoding/close failure prevents successful
publication. No arbitrary-frame or global release, existing native store
capacity/TTL/eviction policies unchanged.

The operation uses the registry's 5s outer budget, clipped to inherited stop/
deadline. Capture has its existing ≤5s native child; encode is additionally
clipped to the same frame's original TTL (maximum 5000ms, never refreshed) and
outer budget. Capture admission on the native main queue uses only the
thread-safe budget/stop, not owner-thread Run state. The private encoder data
callback only consults the inherited thread-safe native budget; actor/lease and
license checks remain on the owning thread. File staging/readback/sync/verify
own the same outer stop budget. The existing exclusive renameatx_np(RENAME_EXCL)
transaction is shared with text/JSON; authority is renewed before production,
after exact readback immediately before publication, and after publication.
Cancellation or failed postverification after possible rename is uncertain, not
reported as a no-effect failure. Native capture, encode and filesystem/opaque
operations remain cooperative, no hard interrupt or crash-durability claim.

`Examples-JavaScript-v2/Screenshot.tl` contains a storage directory and a
preview-by-default scenario with a small explicit ROI and new filename. Enable
only after configuring an intended owned screenshot destination. Same bundle for
Root/TrollStore native; repeat on same filename proves refusal (no capture or
overwrite). Legacy Screenshot/album task, RAW and external protocol untouched;
new TS inverse removes S3p source changes before the frozen S3n/S3l chain.

### Qualification

Windows Node/source checks cover path/format/quality/ROI, same native example,
manifest/helper gate and error uncertainty. Portable C++ verifies charge
lifetime, bound/format/signature/ROI, scope, cancellation/eviction, exact frame
cleanup, and primary-versus-close failure. Root/TS stored-frame fixtures and
Apple ImageIO + real JSC/Foundation/POSIX exclusive-write composition fixtures
are wired, including actual PNG/JPEG decoding, PNG pixel/ROI, duplicate refusal,
path/authorization race and no publication on failed close; NOT RUN on Windows.
Apple actual Q1, iOS packages Q2 and lab device Q3 remain independent.

S3p final Windows/MSVC regression: **111/111 exit PASS** (359s), one
full run on the final candidate, 110 manifest checkers plus diagnostic runner
unit; zero failures/retries. Strict SDK executed 27 portable C++ executables
plus Node/source/example checks. Root/TS frame/modern image, native-budget/
OCR and historical inverse gates passed. Manifest 110 checks, 0 unsupported.
Actual Apple Q1, iOS package Q2 and physical device Q3 remain NOT RUN locally.

Next: evaluate scoped typed screen.describe and remaining Rich providers before
S5 clean-break migration/qualification.
