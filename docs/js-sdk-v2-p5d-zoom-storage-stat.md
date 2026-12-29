# P5d owned zoom and read-only storage metadata

P5d is batched after the P5c typed app launch checkpoint. No previous native
RAW/TCP operation, legacy Task64 zoom, keyboard notification, clipboard lane,
or helper zoom wire contract is changed.

## Native two-finger zoom (existing operation ID 15)

```js
const result = device.touch.zoom({
  from: [{x:0.375,y:0.5,space:"normalized"}, {x:0.625,y:0.5,space:"normalized"}],
  to: [{x:0.125,y:0.5,space:"normalized"}, {x:0.875,y:0.5,space:"normalized"}],
  durationMs:400
});
```

Explicitly declare `touch.zoom` in the manifest. Both input arrays contain
exactly two own data points and all four points must use the same explicit
`touch-pixels` or `normalized` space. The native raster maps each normalized
endpoint once. Duration is an integer 50–5000ms (default 400). After
conversion to touch indices, the from/to pairs must be distinct, share the
same midpoint, have a collinear axis in the same direction and a changed
separation. Raster rounding can invalidate a proposed midpoint or collapse
a pair; such a plan is rejected, not silently translated/clamped. No
physical-native, frame, render or UI-point mapping is inferred; this is not
P3b coordinate qualification.

The bounded canonical sequence contains 2–120 position frames (roughly
16ms apart when possible, with the larger spacing needed beyond the cap).
Exact rational rounding with mirrored integer center keeps the pair
symmetric; the entire path is independently regenerated/validated before any
admission. One existing process-wide broker lease reserves fixed fingers
0 and 1. Each DOWN, MOVE and UP is a single numeric native parent frame with
both child positions, not two sequential gestures. The original native
Root/TrollStore injectors and existing dispatch gate are retained. Each
move joins the exact owner, native geometry, registration, authorization and
absolute deadline; the local native operation ceiling is 6000ms, clipped by
the existing parent/runner. An attempted DOWN receives at most one owned
paired cleanup UP; uncertain or failed cleanup cannot release a replacement
owner, and no replay or global release is performed. Successful publication
reports injected progress, not physical app zoom:
`{ok:true,code:"ok",value:{completedCommands:1,injectedFrames:N,effect:"injected",cleanupComplete:true,physicalCompletionVerified:false}}`.
Failures preserve nonretryable progress and definite no-effect versus
partial/uncertain semantics of the existing typed touch reply.

Root native (Rootfull/Rootless/RootHide family) and TrollStore native have
the existing broker-guarded atomic numeric frame callback. Helper remains
explicitly unavailable, even if helper owner-side preflight can see a native
driver. No new helper wire operation, raw tunnel, or fallback is added.
The canonical Zoom example is preview-only unless deliberately enabled on
an authorized controlled target. Apple controlled fixture and physical
pinch/cleanup evidence remain independent.

## Managed file metadata (new operation IDs 88 and 89)

```js
const pathInfo = device.storage.stat("fixture.txt");
const opened = device.storage.open("fixture.txt", "rb");
if (opened.ok) {
  try { console.log(opened.value.stat()); }
  finally { opened.value.close(); }
}
```

Declare `storage.stat` for the path query and `file.stat` for the owned
handle query. The handle is obtained only via existing `storage.open` and
retains its exact run/thread/token ownership. Both paths share the admitted
project's descriptor-pinned managed storage scope: no arbitrary paths,
ancestor escape, symlink, hardlink, directory, FIFO or descriptor re-open
for content. Exact named and opened regular single-link inode/stamp joins
before publication reject observed changes. The handle stat independently
rejoins its original descriptor with the same current named path/stamp and
does not change its read offset. Both operations are read-only, do not read
file contents and do not expose pathname, timestamps, inode, device, uid,
permissions, or file bytes.

Value (example of eleven bytes):
```json
{"schema":"storage_stat_v2","kind":"file","sizeBytes":"11","atomic":false,"deviceQualified":false}
```
Size uses canonical unsigned decimal text, not a lossy JS number. Empty file
size is "0"; missing/refused/racing path fails rather than inferring a size.
The metadata-only path is usable for estimating read limits even when the
file exceeds the existing 512KiB content transfer limit; it grants no
additional content access. Both operations use existing bounded storage
admission, stop/output deadlines and the shared in-process descriptor
backend in Root native, Root Helper, and TrollStore native. The example
reads only its own bundled fixture and closes its owned FileHandle.

## Deliberate remaining blockers

- Keyboard text insertion: Root's distributed keyboard notification is
  global, has no trusted target/focus/secure-field ownership or acknowledged
  single effect, and its receiver logs plaintext. TrollStore's legacy
  keyboard path writes/pastes the general clipboard with fallback/retry.
  Neither is a safe typed direct insertText provider.
- `app.canHandleURL`: production A2 Darwin does not install a trusted exact
  scheme association provider. Existing v1 query is unsupported and
  `canHandle:null`; never launch a URL or infer launchability from app
  installation or empty results.
- `storage.remove`: fstatat followed by unlinkat cannot atomically require
  the same inode at removal. RENAME_EXCL protects destination absence,
  not source identity. No deletion of existing/replaced managed data
  or path-removal fallback is introduced.
- AX/clipboard and unproven cross-space mapping preserve existing gates.

The PC qualification manifest includes portable Zoom/pair/stat fixtures and
controlled Apple fixtures in the SDK checker. Windows portable tests are
not Apple execution, package identity, physical input acceptance or Q3.
