# SDK v2 S3i: bounded owned-frame multi-color search

`FrameHandle.findMultiColor({region,points,tolerance?,step?})` is wired for
Rootfull and TrollStore native execution. It reads the exact retained frame,
using the existing `TLinkColorMultiPixels` kernel over immutable padded BGRA/
RGBA storage. It does not capture, convert pixels, transfer a pixel buffer,
parse legacy wire text or add a helper RPC. Helper remains unsupported.

`region` is an explicit contained integer frame-pixel rectangle. It enumerates
anchor positions, starting at its origin, in row-major order with actual stride
`step` (integer 1..1024, default 1). `points` is a dense array of 1..512 own data
records `{dx,dy,red,green,blue}`. The first point must have `(dx,dy)==(0,0)`.
Offsets are signed integers; channels are integers 0..255. Tolerance is absolute
per-channel deviation, integer 0..255 (default 0). Similarity modes, coordinate
conversion, coercions, getters and unknown keys are rejected.

All offsets are checked before any sample. Every sampled anchor plus every
offset must remain inside the frame. Offset samples may lie outside the anchor
rectangle while remaining inside the frame. Validation uses the actual last
stride-aligned anchor, without clipping/rephasing the rectangle or silently
skipping unsafe candidates. Signed calculations use widened integers. The
worst-case number of anchors times pattern points must not exceed 8Mi comparisons;
oversized plans fail before scanning even if early mismatch would be cheap.

The first match returns `{matched:true,point:{x,y,space:'frame-pixels'}}`.
A completed miss returns `{matched:false,point:null}`. The point is the anchor,
not an observed RGB tuple or a verified touch coordinate. No target RGB is
misreported as measured pixel data. Failure/stop never publishes a partial match.

Native JS arguments are validated independently. Every call retains existing
capture/script/automation/task-69 authorization, immutable run ownership, frame
TTL, C01/parent budget and compute gates. Stop/TTL is checked per row and at
most every 1024 comparisons, plus at completion. The live native store is rejoined
before publication for both match and miss. Closed, foreign, replaced, expired
or revoked frames fail explicitly, with no recapture or action retry.

The manifest must declare both `screen.capture` and `frame.findMultiColor`.
Required preflight verifies actual run-bound multi-color callbacks before user
modules; optional snapshots mark missing callbacks unavailable. Capabilities
report 512 pattern points, 8Mi comparisons, stride/tolerance limits and
qualification `not_run`. Existing protocol/task semantics remain unchanged.

`FrameMultiColor.tl` captures once, samples two colors, searches a small explicit
anchor rectangle on that same frame and closes it in `finally`. Identical bytes
run in both simulated native identities. It never sends touch/app effects.

Windows validation: SDK contract/Node/source and all seventeen C++ executables
PASS with VS 2019 x64. The new C++ fixture compares BGRA/RGBA padded scans with
an independent scalar oracle for signed offsets, stride, row-major order and
tolerance; it also covers full prevalidation, exact/over work limits, no partial
output, cancellation, native owner/TTL/eviction, invalid driver results and no
recapture. New ES5 fixtures verify dense own records, rejected accessors,
snapshot isolation, exact dispatch, the common example and manifest/helper
refusals. Modern image/color and TrollStore frame lifecycle/transaction portable
regressions also PASS.

An exact single-insertion S3i inverse restores the complete preceding S3g
TrollStore source before its existing hash checks. Earlier baseline hashes and
the shared legacy kernel are unchanged; unrelated source mutations still fail.
The source generator now stages beside its destination and renames atomically,
avoiding partial generated headers and the observed OneDrive overwrite failure.
Generated ES5 verification and `git diff --check` pass.

Apple fixtures compile current Root/TS adapters with controlled native pixel
stores and actual JSCore wrappers. Added cases cover typed match/miss, signed
bounds, foreign owners and independent native argument validation. These actual
Foundation/JSCore fixtures, full iOS builds and physical devices are NOT RUN on
Windows. Image matching/crop/OCR/screenshot, helper capture, remaining writable
storage, S2 exit and S4–S5 remain outstanding.
