# S3g — Bounded owned-frame color search

Implements operations 33/34, `frame.findColor` and `frame.isColors`, on the opaque S3e/f frame for Rootfull native and TrollStore native. No helper permission/RPC, no new legacy task route, no image export, no recapture or frame-buffer copy. Both operations require the manifest's explicit `screen.capture` and operation declaration. Root holds existing task 19/66/69, TS script/automation gates.

```js
var captured = device.screen.capture({format: 'native', ttlMs: 1000});
if (!captured.ok) throw new Error(captured.code);
var frame = captured.value;
try {
    var found = frame.findColor({
        region: {x: 0, y: 0, width: 80, height: 60, space: 'frame-pixels'},
        color: {red: 30, green: 50, blue: 70},
        tolerance: 5, step: 2
    });
    var match = frame.isColors([
        {x: 1, y: 2, red: 30, green: 50, blue: 70},
        {x: 3, y: 4, red: 9, green: 8, blue: 7}
    ], 4);
    console.log(found, match);
} finally {
    frame.close();
}
```

Use a region contained in the exact captured frame (example actual dimensions vary by device). All fields are own enumerable data; integer coordinates and RGB 0..255. ROI x/y nonnegative, w/h nonzero positive; no clipping/default full frame. `space` omitted or exactly `frame-pixels` (not inferred native display/UI mapping). Tolerance is a single integer per-channel absolute delta inclusive 0..255, defaults 0, and search's step is integer 1..1024, default 1. The existing shared scanner uses `skip=step-1`. First match is row-major (top-to-bottom, left-to-right) on the lattice anchored at ROI origin; no match is a successful result, value `{matched:false,point:null}`; hit is `{matched:true,point:{x,y,red,green,blue}}`. No RGB/alpha/profile calibration or physical result claim.

`isColors(points,tolerance?)` accepts a dense array of 1..512 point records `{x,y,red,green,blue,space?}`; repeated points allowed. All points and channels are validated before any access; later invalid entries cannot be masked by an early mismatch. Its Result value is boolean all-match true/false. False is a completed observation, not timeout. No partial results for either operation: stop/cancel/expiry/revoke or observed eviction prevents any successful output, including false/no-match.

Maximum 8,388,608 comparison lattice samples; existing color geometry limit 8Mi pixels and valid stride/length; no per-sample ObjC conversion. Root retains its original color and image compute gates, TS native vision compute gate; bounded stop polling at every row and at most 1024 comparisons (per point on isColors), plus terminal stop. Existing C01 3s cooperative child deadline, caller output/stop and native TTL all apply. Output ceiling 512 bytes, exact all-or-nothing typed return. Region/points scan directly from native BGRA or RGBA buffer via the shared `TLinkColorRangePixels`/`TLinkColorPointsPixels` (legacy wire and handlers unchanged). Owner/session/run/generation, exact live frame pointer/NSData/stride and monotonic expiry rejoined after observation; final native validation after serialization uses the S3f last-store admission. Same-ID eviction or expiration is refused, never recaptured. Existing legacy store eviction policy remains independent.

New common example: `Examples-JavaScript-v2/FrameSearch.tl`. Native roots use `TLinkSDKFrameReadRoot.inc` and `TLinkSDKFrameRoot.inc`; TS uses the same snapshot/owner helper and native scan boundary in `POCSocketServer.mm`; `TLinkJSFramePixels.h` reuses existing shared RGB kernels with bounded SDK work; `TLinkJSFrameCore.h` performs run/plan/result checks; `TLinkJSFrameBindings.h` and shared ES5 arguments validate inputs and exact results. Source-only exact S3g inverse preserves earlier hashes.

Portable fixture checks padded BGRA/RGBA, non-origin ROI and step, saturated tolerance, true/false/no-match, invalid later points, no partial result on cancellation, stale owner/TTL/eviction and no recapture. Apple fixtures compile current actual Root/TS adapters against controlled pixel snapshots and use real JSC wrapper; only macOS runner can execute them. Actual iOS build/device Q2/Q3 remain separate.

```sh
node scripts/check-js-sdk-runtime.mjs --require-native
node scripts/check-js-sdk-contract.mjs
node scripts/check-modern-image-safety.mjs
node scripts/check-trollstore-frame-safety.mjs
# macOS
node scripts/check-js-sdk-runtime.mjs --require-apple
node scripts/check-modern-image-safety.mjs
node scripts/check-trollstore-frame-safety.mjs
```

Windows final verification: **111/111 PASS** in 334 seconds, 110 manifest-discovered checkers + diagnostic runner unit, zero failures/retries. SDK runtime strict native executed 16 C++ executables; actual shared S3g scan passed padded BGRA/RGBA, row-major/step, bounded tolerance, true/false/no-match, prevalidation, cancellation, eviction and final owner checks. Same FrameSearch example bytes passed simulated Root/TrollStore native hosts. Registry 61/legacy 103/113/75 retained. Apple actual Q1/Q2/Q3 NOT RUN locally; no CI dispatch, build/install or device action performed.
