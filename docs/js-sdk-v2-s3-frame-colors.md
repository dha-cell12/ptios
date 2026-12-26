# S3f — Owned stored-frame RGB picks

This tranche implements contract operations 31 and 32 on **Rootfull native and TrollStore native**. It retains S3e's opaque FrameHandle, native-issued owner lease and actual stored pixel format. Root helper remains unsupported; no raw task, global release or new RPC. Require `screen.capture` and each queried `frame.pickColor` / `frame.pickColors` in the manifest. Existing script/automation gates still apply (Root task 19, 66 and 69). Authorization is verified again for each operation.

```js
var result = device.screen.capture({format: 'native', ttlMs: 1000});
if (!result.ok) throw new Error(result.code);
var frame = result.value;
try {
    var point = {x: 2, y: 3, space: 'frame-pixels'};
    var one = frame.pickColor(point);
    var many = frame.pickColors([point, {x: 0, y: 0}, point]);
    if (!one.ok || !many.ok) throw new Error('frame query failed');
    console.log(one.value, many.value);
} finally {
    frame.close();
}
```

- Point is an own enumerable data record with integer x/y (0..INT_MAX), optional `space:'frame-pixels'`. No fractional rounding, native-display/UI point conversion, strings, coercion, extra fields, accessor or symbol. Bounds against actual admitted frame dimensions are verified by native code. Batch is dense 1..512 points, no sparse/accessor/extra array entries, validated entirely before reading.
- Single Result value is `{x,y,red,green,blue}`, batch value is an array of the same schema in exact input order, including duplicates. Channels are integer 0..255 in physical buffer channel order normalized to RGB. No alpha, bitmap export, color calibration, screenshot, RAW data, ID, age or timing claim. Returned values never imply physical qualification.
- Sample the exact retained original frame bytes: Root BGRA red index 2/green 1/blue 0; TS RGBA red 0/green 1/blue 2. Reuse native stride/geometry cap of 8M pixels (image capture can admit larger, not queryable here). No second capture, full pixel buffer copy, color conversion/render or lazy preparation. Shared native color reader checks complete stride and byte count before accessing pixels; root retains original immutable snapshot/ledger charge, TS retains the existing NSData and row under frame synchronization. Color vector/reply allocations bounded to 512 rows/64KiB.
- Native lookup verifies exact ID, owner tuple and geometry, actual native monotonic TTL and Root immutable shared_ptr or TS generation/object/NSData/stride identity. Both rejoin live store after sampling, then revalidate the same non-reused native ID and owner before publishing serialized reply. No partial result on failure, stale/foreign/expired/cancelled/invalid/busy/output-limit error; no recapture. Legacy store may still evict a frame; the SDK refuses observed retirement rather than resurrect/read stale bytes.
- TTL remains capture lease's 1..5000ms; query applies remaining lease plus existing C01 task69 **3s** cooperative ceiling, inherited parent cancellation/output and native compute admission (Root color+image; TS vision). Checks are cooperative; cannot promise preemption of an already running native task. Close is unchanged and safe after the query fails.

Native implementation: `TLinkJSFramePixels.h` shared channel reader, `TLinkSDKFrameReadRoot.inc` direct Root store, `TLinkSDKFrameRoot.inc` native authority, `POCSocketServer.mm` typed TS adapter, `TLinkJSFrameCore.h` run-local leases, `TLinkJSFrameBindings.h` strict Foundation decode/output, shared ES5 bootstrap/arguments. Existing RAW task69 behavior is untouched and its old independent protocol/activity remains. Exact S3f historical inverse preserves frozen pre-S3f hashes. No image-open/search/crop/OCR or helper features are implemented here.

Portable tests use distinct padded RGBA/BGRA bytes, order/duplicate/512-point cap, stale/owner/revoke/cancel/partial/invalid cases, and identical checked-in `FrameColors.tl` bytes in simulated native identities. Apple fixtures compile the actual Root store adapter with controlled native snapshot, actual TS typed producer with controlled RGBA/current generation and actual JSC wrapper; Apple and device results are not assumed.

```sh
node scripts/check-js-sdk-runtime.mjs --require-native
node scripts/check-js-sdk-contract.mjs
node scripts/check-modern-image-safety.mjs
node scripts/check-trollstore-frame-safety.mjs
# macOS for real Apple fixture execution
node scripts/check-js-sdk-runtime.mjs --require-apple
node scripts/check-modern-image-safety.mjs
node scripts/check-trollstore-frame-safety.mjs
```

Windows verification: final one-pass full suite **111/111 PASS** in 323 seconds, 110 manifest checkers and one diagnostic runner unit, zero failures/retries. The SDK strict native invocation ran 15 C++ executables and recorded the direct stored RGB adversarial fixture PASS. Both same-example simulated native identities and 61 operation / 103/113/75 retained binding checks passed. Apple actual Q1/Q2/Q3 remain NOT RUN; no CI dispatch, package build, installation or device action performed.

S3g continues the same owned handle with [bounded color search and point matching](js-sdk-v2-s3-frame-scan.md).
