# P5e - bounded URL support observation and managed read extensions

This batch is additive to P3b. The API is SDK v2 only: legacy RAW/TCP tasks,
existing controller protocols, managed create-only publication and device
entitlements are unchanged. Registry: 68 stable entries, 60 implementation-
wired, eight registry-only. A wire entry is not evidence of physical support.

## ID56: `device.app.canHandleURL(reference)`

The public signature takes exactly one primitive scheme reference: `http:`,
`https:`, `mailto:`, `tel:`, `sms:`. Other syntactically valid scheme references
(including upper-case aliases) are unsupported. Full URLs, hosts, paths,
queries, fragments, opaque payloads and coercions are invalid_argument. No
custom scheme enumeration, external network request, URL launch, app launch,
handler identity disclosure, Info.plist changes, or raw task/fallback.

Rootfull/Rootless/RootHide share the native Root execution profile when their
actual SpringBoard process and public UIKit selector are available. This typed
provider makes at most one `UIApplication.canOpenURL:` call on the main
queue for the fixed immutable reference. It requires the distinct manifest
capability `app.canHandleURL`, live script Task19 and automation Task25,
exact active owner and provider generation, bounded 500ms observation within
the parent deadline, and before/after authorization and publication joins.
The main queue checks current cached authority without blocking on refresh;
the caller performs full admission and final checks. At most one pending
main-queue dispatch is admitted; an abandoned request keeps the slot until
its exact callback retires. No automatic retry. Negative answers are not
proof that a handler is absent, and the operation does not establish that
launching a URL will succeed. See the [Apple API contract](https://developer.apple.com/documentation/uikit/uiapplication/canopenurl%28_%3A%29).

Example result (positive controlled observation):

```js
var r = device.app.canHandleURL('https:');
// {ok:true, code:'ok', value:{schema:'app_url_support_v2',
//   source:'uiapplication_can_open_url', status:'observed', canHandle:true,
//   launchability:'unknown', effect:'none', deviceQualified:false}}
```

An ambiguous negative is successful **observation**, with `status:'unknown'`
and `canHandle:null` only. Provider failure, revocation, stop, deadline,
busy or lack of support return a nonretryable error without observation.
Root helper and TrollStore streamd have no verified owner-bound UIKit
scheme observer and are unsupported. No fallback to legacy Task or
unauthenticated UIService TCP6017. Physical device behavior is pending.

## ID95: `device.storage.list({path,limit})`

Core, all admitted native/helper profiles, distinct `storage.list`
manifest declaration. Exactly one options record, `path:''` for the
admitted project's storage root only, otherwise strict normalized managed
relative directory path. Integer `limit` is 1..128, total directory entries
cap 512, serialized result maximum 128KiB. No recursion, no arbitrary path,
file contents, external identity, absolute path, timestamps, permission
metadata, deletion, creation or mutation. Entry names are sorted by unsigned
UTF-8 bytes; every accepted entry is inspected irrespective of return limit.

```js
var list = device.storage.list({path:'',limit:16});
// value: {schema:'storage_list_v2', entries:[{name:'data.txt',
// kind:'file',sizeBytes:'3'},{name:'nested',kind:'directory',sizeBytes:null}],
// totalCount:2,truncated:false,atomic:false,deviceQualified:false}
```

The manifest-pinned root and every ancestor use descriptors and an exact
metadata/identity rejoin, including all scanned entries after JSON boxing and
serialized-size checks. Encountered links, hardlinked files, special files,
staging names, malformed entries, over-cap scans, races or deadlines fail the
whole operation with **no partial output**, even if the problematic row would
not appear in the returned prefix. It is a bounded observation, not an atomic
directory snapshot against arbitrary external writers. No new root authority.

## ID96: `file.readAtBase64(offset,count)`

Core, all admitted native/helper profiles; separate `storage.open` and
`file.readAtBase64` declarations. A frozen handle from `device.storage.open`
(`r` or `rb`) is already owned by the current run. Exact nonnegative safe
integer offset 0..9007199254740991 and count 0..524288; their sum must fit
that exact domain. `pread` only, no sequential-read fallback or seek.
Bounded 64KiB chunks and at most 1024 read attempts (including EINTR), exact
pre/post file metadata and named-path joins, deadline and output ledger,
no partial result after drift, expiry, cancellation or failure. No new
write/open path or larger transfer than sequential read.

```js
var f = device.storage.open('data.txt','rb').value;
try {
    var r = f.readAtBase64(1,3);
    // For a six-byte file abcdef: value = {schema:'file_read_at_base64_v2',
    // base64:'YmNk',bytes:3,offset:'1',nextOffset:'4',eof:false}
} finally { f.close(); }
```

The original file cursor never changes. A request beyond EOF succeeds with
empty bytes and eof=true; count zero before EOF is empty with eof=false.
Offsets are decimal strings in the result. A short-at-EOF result reflects
the exact admitted file range, not arbitrary partial publication. No device
qualification is implied by a managed fixture.

## Package, tests and remaining gates

Canonical examples: AppURLSupport.tl (native optional, helper unsupported),
StorageList.tl and FileReadAt.tl (shared auto/Core). StorageList ships two
flat fixtures to preserve the unchanged canonical import depth policy;
nested-directory behavior is tested independently in the controlled native
fixture. Explicit script execution
only. Total 45 bundles/121 files, ten auto and 35 native. The formal five
helper and six lab TestHost observation bundles remain unchanged. Offline
plan contains 450 example and 100 lifecycle rows; hashes 214 Git inputs.
Portable C++ strict unit tests exercise the provider/parse/ownership/cancel
state, bounded list metadata ordering and positional range/chunk arithmetic.
Controlled Node tests execute the actual bootstrap and new examples across
profiles; actual macOS Foundation/JSCore fixtures use the compiled Root
registration with a controlled public selector, managed POSIX descriptors,
and exact run/manifest/handle authority. Those Apple fixtures are wired into
`node scripts/check-js-sdk-runtime.mjs --require-apple`; portable qualification
uses `node scripts/run-sdk-v2-qualification.mjs --phase pc`.

The eight registry-only operations remain AX/UI snapshot/find/at/tap,
wait.element/elementGone, storage.remove, clipboard.metadata. Keyboard is
not yet a registry operation. Typed AX must not enable global accessibility
flags or expose secure/private content; legacy keyboard is not proven
focus/owner-bound; unlink's pathname race is unresolved; clipboard metadata
remains closed. TrollStore feedback/app launch/URL observation remain explicit
unsupported without a trusted scoped provider. P3b does not prove a physical
frame-to-touch or native-to-touch transform. No broad privilege changes or
synthetic physical PASS. Apple Q1, iOS package Q2 and real-device Q3 are
separate gates requiring actual execution for the exact candidate.
