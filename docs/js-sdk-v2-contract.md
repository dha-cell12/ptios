# JavaScript SDK v2 — S0 contract and migration boundary

Source audited: `697e76bf250a5a4058f78f2cc485fdcd457da0c1`.
Design authority: [clean-break plan](PTIOS-JavaScript-SDK-v2-Rootfull-TrollStore-Clean-Break.md).

**Implementation state: S0 is implemented. S1 now has staged v2 routes in all
three production runners, shared bootstrap/console/modules, native millisecond
sleep and shared UI project templates. S2c now connects broker-owned native touch
providers in Root and TrollStore after native initialization.** Runtime/module/sleep
remain common to all three routes. S2d adds the source-wired owner-mediated helper
touch provider; physical and Apple qualification are pending.
See [S2d](js-sdk-v2-s2-helper-touch-rpc.md), [S2c](js-sdk-v2-s2-native-dispatch.md) and their S2a/S2b predecessors.
S1's Apple actual-runner exit gate, S2 exit, S3–S5, package
builds and device qualification remain outstanding. No claim of full Core
parity, physical touch qualification, vision/storage availability, hard-stop support or measured
performance improvement is made. Existing v1 callers remain until their
separate migration; this is not the final clean-break release.

S5a wires one canonical example resource into the Root DEB scheme stages and TrollStore TIPA; extracted-artifact verifiers check exact bytes without installing or starting projects, and legacy examples remain separate. The [package/blocked capability matrix](js-sdk-v2-s5-common-examples.md) explains why S4g AX and exact URL handling remain unsupported. No device qualification is claimed.

S5b adds an explicit root-level UI import of the exact generated example inventory in Rootfull and TrollStore, into one new managed SDK v2 Examples folder using descriptor-pinned exclusive publication. No automatic start, overwrite, repair task or new IPC. Rootless/RootHide bootstrap resource import remains unsupported; actual Apple/device execution is separate. See [S5b](js-sdk-v2-s5-example-import.md).

S5c migrates new native TrollStore recordings from generated JavaScript v1 into strict typed native recorded RAW playback (separate artifact, not a JS v2 raw-task operation). It fixes the missing touch-count digit in newly generated recordings without rewriting old bytes and keeps old JS/Root RAW/external routes intact. See [S5c](js-sdk-v2-s5-recorded-replay.md).

S5d removes the live TrollStore v1 example seed/manual compatibility importer and legacy bundle writer; new production TIPA ships only the canonical v2 example resource. Historical v1 JS source remains a separate explicitly staged lab fixture, while Root helper CLI and legacy TestHost consumers still block total runtime retirement. See [S5d audit](js-sdk-v2-s5-legacy-example-retirement.md).

S5e adds a separate strictly correlated Root helper v2 local regression for five common read-only examples, verifying exact canonical input hashes before/after and exact evidence from one retired run (no native RPC/receipt lane). Old CLI, Root legacy examples and TestHost coverage remain. See [S5e](js-sdk-v2-s5-helper-qualification.md).

S5f adds two independently staged native Rich v2 TestHost observation companions for typed device.settings.read and device.system.status, strict partial/failure report validation with create-exclusive storage, and offline structural review only. Seven legacy companions remain because the wider Q3 coverage has not been replaced. See [S5f](js-sdk-v2-s5-testhost-observations.md).

S5g extends that lab-only framework with typed app.running counts/flags (raw app identifiers and PIDs discarded, URL handler not run) and screen.geometry live-display fields (no capture/AX/orientation mapping). Four manually prepared projects; structural reports only, all seven legacy TestHost companions retained. See [S5g](js-sdk-v2-s5-app-geometry-observations.md).

S5h extends the lab-only framework to six projects, including capture-only DescribeScreen and explicit DescribeScreenOCR on fixed 64x32 frame-pixel ROI using the existing typed screen.describe native gate. Metadata-only bounded report, no OCR text/confidence, pixels or identifiers, no AX/foreground, no device claim; all legacy marker coverage retained. See [S5h](js-sdk-v2-s5-describe-observations.md).

S5i pins 14 registry-only unavailable operations plus distinct metadata-only runtime.stop.hard, with three-profile negative preflight/optional/undeclared and pure wait propagation component tests, no AX/client flag or clipboard access, no provider/permission grant or retirement. See [S5i](js-sdk-v2-s5-negative-capability-qualification.md).

S5j consolidates exact-candidate local qualification readiness: independently selected SHA/clean checkout and fixed Git blob binding, canonical and lab/source inventories, explicit offline package/fresh lab/helper-five inputs and strict exported helper summary review. This is not artifact authenticity or device qualification; no runtime or gate changes. See [S5j](js-sdk-v2-s5-qualification-preflight.md).

## Registry and evidence

`shared/jsruntime/TLinkJSContract.def` is the operation registry: stable SDK IDs,
canonical names, capabilities, profiles, permission categories, owner scopes,
maximum operation windows and argument/value schema names. `TLinkJSContract.h`
derives the native enum and descriptors directly. These IDs are **not wire task
IDs**. Registry membership neither installs a binding nor authorizes an effect.

`test/js-sdk-v2-baseline.json` maps all 113 distinct native names, with actual
binding locations and runtime membership: Rootfull 103, TrollStore 113, helper
75. Dispositions are 56 canonical, 10 compositions, 33 deferred extensions and
14 retirement candidates. Each entry has a reason; each has
`retirementAuthorized:false`. Mapping describes the migration destination,
not current API availability or proven native behavior.

The historical audit records 42 JavaScript files: 23 Root example sources,
12 TrollStore compatibility sources (lab-only after S5d), and seven TestHost companions. It records direct `device.name()`
calls with file/line evidence. It does not prove the absence of dynamic access,
aliases or out-of-repository consumers. Zero direct calls is never permission
to remove a provider. Native/UI/service/helper call graphs must be reviewed at
each actual retirement checkpoint.

HEAD contains **121 existing `check-*.mjs` checkers**, not the design document's
older estimate of 108. The audit gate checks that all remain present. This is
an inventory assertion, not a claim that all 121 have executed or passed.

The baseline additionally pins 11 independent native/protocol boundaries by
normalized-source SHA-256, including the helper allowlist/admin policy, legacy
touch conversion, RPC protocol, wire parser, remote bridge, RAW playback,
license policy/verifier and frame lifecycle. A later intentional change must
review and update this evidence explicitly; never regenerate it automatically
to silence a failing check.

## Public shape

The only device namespace is `device`, with `runtime`, `touch`, `screen`,
`image`, `app`, `ui`, `wait`, `storage`, `system`, `settings`, `feedback` and
separately gated extensions. There is no public native dispatcher, arbitrary
task ID, global release-all, `TLinkauto` facade or timing alias. The standard
script globals are `device`, a bundle-local `require` and
`console.log/info/warn/error`.

S3p adds native `device.screen.screenshot(options)` creating only a bounded PNG/JPEG under the admitted project's managed `storage/`, with strict contained frame ROI, one private capture/encode/close, descriptor-pinned create-exclusive publication and typed uncertainty. Requires `screen.capture` plus explicit `screen.screenshot` intent; returns file metadata, never image bytes or native IDs. No album or helper route. See [S3p](js-sdk-v2-s3-screenshot.md).

S3o adds native `device.wait.text(expected,options,timing?)`, using an exact owned capture → typed Tesseract OCR → bounded literal matching → exact close probe. It checks `wait.text`, `screen.capture`, `ocr.tesseract` and returns only the standard wait summary. Absolute deadline clips capture, OCR and frame expiry; no raw text, token, location, regex or helper tunnel. See [S3o](js-sdk-v2-s3-wait-text.md).

S3n adds native `frame.ocr(options)` using the existing owned FrameHandle and Tesseract backend; manifest capability `ocr.tesseract` plus `screen.capture`. It takes a strict contained frame-pixel ROI and bounded model/PSM/scale/threshold/whitelist options, returns typed text/confidence only, clips OCR to frame expiry and existing worker budgets, and checks live ownership before publication. No implicit capture, path, helper or raw task; see [S3n](js-sdk-v2-s3-frame-ocr.md). P1 pins the official package-owned tessdata_fast models (eng, vie and their composites) for SDK native OCR, with strict OEM1 and explicit nonretryable model/init errors; see [P1](js-sdk-v2-p1-managed-ocr-models.md). Legacy OCR model semantics remain separate.

S3m adds `device.wait.image(image,scanOptions,timing?)` as a shared bounded wait over an already-owned native ImageHandle. See [S3m](js-sdk-v2-s3-wait-image.md). Each admitted probe acquires one fresh native frame, matches it using the fixed-scale S3k provider, then closes the temporary frame before returning/sleep. The absolute monotonic wait deadline clips both child native budgets, and image provenance/licensing/geometry/work are checked before capture. Only wait success/miss metadata escapes; no asset re-open, frame token or coordinates.

S3l adds native `frame.crop({x,y,width,height,space?})`, returning the same opaque owned ImageHandle with independent native pixels. See [S3l](js-sdk-v2-s3-frame-crop.md). The source ROI is contained in the live stored frame, bounded to 4 Mi pixels, copied exactly once into a charged compact BGRA/RGBA payload, and validated again before publication. Crop-only scripts declare `frame.crop` and `screen.capture`, not `image.open`; native matching checks immutable asset/crop origin against its corresponding intent.

S3k adds native `frame.matchImage(image, options)` over already-opened private ImageHandle and current FrameHandle. See [S3k](js-sdk-v2-s3-frame-match.md): explicit contained frame ROI, integer permille threshold (default 900) and step (default 1), fixed scale 1, a single completed best RGB SAD result, native work/TTL/dual-owner fences, no recapture or reread. Root private templates now use the production BGRA renderer to share the exact stored RGB metric with TrollStore RGBA. Legacy image match routes are unchanged.

S3j adds native Rootfull/TrollStore `device.image.open(assetPath)` and opaque ImageHandle `close()`. See [S3j image assets](js-sdk-v2-s3-image-open.md). The asset is read only from the pinned bundle `assets/`, with explicit manifest intent, single-link descriptor containment, static upright PNG/JPEG, bounded encoded and decoded geometry, and native image compute/memory admission. No path, bytes, native ID, arbitrary task, legacy global store publication, capture, match, crop or OCR is exposed by this tranche. The helper remains unsupported.

`device.runtime.apiVersion` is the read-only number `2`.
`device.runtime.shouldStop()` returns a boolean without starting native work.
Other operations use these result envelopes:

```js
{ ok: true, code: 'ok', value: value }
{ ok: false, code: 'unsupported', error: 'Backend not available', retryable: false }
```

S2e adds `device.system.info()` in the common bootstrap for all three runners.
It takes no arguments (including no explicit `undefined`) and returns a
`system_info_v2` value with `osVersion:{major,minor,patch}`,
`cpu:{logicalCount,activeCount}`, `physicalMemoryBytes`, `source:'NSProcessInfo'`,
`atomic:false`, `startedMonoMs` and `completedMonoMs`. Physical bytes are a
uint64 decimal **string**; the other numeric fields are exact integers.
This is uncached process-local Foundation metadata. It does not include
device/user identifiers, available memory, battery or other service state.
Native validation rejects invalid observations instead of inventing values.
The registry's 5s cooperative ceiling and caller stop are checked around the
read and before return. A retained callback fails `cancelled` after run exit.
Availability does not imply device qualification; that flag stays `not_run`.
App queries and the remaining system/device methods are not completed by S2e.

S2f adds `device.app.running(options?)` for Root/TrollStore native execution.
Options accept only an own enumerable data field `limit` (integer `1..64`,
default `64`); unknown fields, accessors, coercions and extra arguments fail
before querying. The native boundary revalidates this schema independently.
The `app_running_v2` value contains `items:[{bundleId,pid,state:'unknown'}]`,
observation times, rejected/ambiguous counts, truncation and warnings.
It always reports `status:'partial'`, `complete:false`, `verified:false`,
`deviceQualified:false`, `atomic:false` and `cache:'none'`. An empty result
does not prove absence, and a corroborated PID does not prove foreground state.
Private executable paths and legacy response fields are not exposed.
The existing legacy A2 route keeps its 500ms cooperative ceiling. P2 SDK
app.running uses a 2000ms cooperative ceiling, bounded by the exact native
parent deadline and the registry ceiling. Bounded registry/process observations
and shared admission limits remain unchanged. Root task-25 and TrollStore
automation license gates are unchanged and rechecked while collecting.
The caller stop and registered endpoint identity are checked throughout;
stale/closed callbacks fail. Helper has no provider/RPC and fails required
preflight before modules. Other app operations remain unavailable.

S2g adds `device.app.info(bundleId)` for native Root/TrollStore execution.
Exactly one ASCII bundle identifier is required (`1..255` characters,
alphanumeric/underscore/hyphen labels separated by single dots), with no
coercion. Native validation independently checks the identifier. The
`app_info_v2` value includes `bundleId`, nullable `name`, `shortVersion` and
`bundleVersion`, `registrationStatus:'corroborated_observation'`, source and
observation times. Names are bounded to 1024 UTF-8 bytes; versions to 256 each.
Unknown values are `null`; empty reported strings stay empty strings.
Identity/metadata are rechecked against the existing bounded primary-app
registration reader. A changed registration/value returns `context_changed`;
a missing/filtered registration is `backend_unavailable`, not proof of absence.
This is an uncached, non-atomic partial observation with `complete:false`,
`verified:false` and `deviceQualified:false`. It supplies no running/foreground
state or private paths. Root uses its existing task-33 gate independently of
the running-app gate; TrollStore retains automation authorization. The shared
500ms cooperative ceiling, admission and 32KiB output caps apply. Helper
remains unsupported, including at required-capability preflight. App
frontmost/list/open and URL handling remain unavailable after S2g.

S2h adds `device.app.state(bundleId)` on Root/TrollStore native execution.
It uses the same strict one-identifier input schema as app.info. The
`app_state_v2` value reports `state:'running_observed', running:true, pid`
only when one process matches the requested primary registration with stable
PID, birth token and executable identity across repeated reads. Otherwise a
successful incomplete observation reports `state:'unknown', running:null,
pid:null`; it never infers `running:false` from a missing process. A changed
registration/process or multiple matching processes fails `context_changed`.
Missing/filtered registration and failed/oversized PID inventory fail
`backend_unavailable`. Results remain partial, non-atomic, uncached and
unverified, with no foreground claim or private path/birth token exposed.
Task-32/automation authorization, caller stop, 500ms cooperative ceiling,
shared admission and output limits apply. Helper remains unsupported.
Known missing native class/selector/process-path support is checked through
read-only metadata at app capability preflight, without app/process queries.

S2i adds `device.app.list(options?)` for native Root/TrollStore execution.
Only own enumerable data field `limit` is accepted (integer `1..64`, default
`64`); unknown options, accessors, coercions and extra arguments are rejected
before querying. Native code independently validates the normalized request.
`app_list_v2` returns sorted unique `items:[{bundleId}]`, rejected/ambiguous
normalization counts, truncation and observation times. Each selected primary
registration is rechecked; changes fail `context_changed`. Conflicting bundle/
directory observations are omitted, with ambiguity counts. Output is always
partial, non-atomic, uncached and unverified; an empty list never proves absence.
Counts describe the returned backend rows, not registry entries filtered before
normalization. No private paths, app state or metadata fields are inferred.
Listing uses registry observations without enumerating processes or requiring
the process-path provider. Root task-53/TrollStore automation gates, shared
admission, P2 SDK bulk-only 2000ms cooperative ceiling (legacy and targeted
queries remain at 500ms), inherited parent deadline and 32KiB output limit remain enforced.
Known missing classes/selectors fail required preflight. Helper is unsupported.

S2j adds native Root/TrollStore `device.system.battery()` with no arguments.
Root task-25 and TrollStore automation gates apply; helper remains unsupported.
Capability discovery reads class/selector metadata, never battery properties.
The observer reads UIDevice on the main queue and never enables monitoring.
Disabled monitoring skips numeric getters; monitoring disabled during a read
discards its numeric values. `battery_v2` has `status:'partial'`,
`source:'UIDevice_read_only'`, `atomic:false`, `cache:'none'`,
`deviceQualified:false`, `monitoringEnabled`, `levelPercent`, `levelStatus`,
`charging`, `chargingStatus`, `batteryState`, `startedMonoMs`, `completedMonoMs`.
`levelPercent` is a number in 0..100 or null. `charging` is true for charging/full,
false for unplugged, or null. Field statuses are `available`, `unknown` or
`unavailable`; disabled monitoring, level -1 and state 0 mean unknown. Invalid/
nonfinite values mean unavailable, with null output. `batteryState` is
`unknown`, `unplugged`, `charging` or `full`. Independent fields are not an
atomic snapshot. Shared S1 admission permits four concurrent observations and
is held through serialization. A cooperative 2000ms ceiling, inherited caller
deadline and 2KiB/caller output limits apply; queue waiting consumes the same
budget but synchronous queue residence/getters cannot be forcibly interrupted.
Stop, revoke, replaced endpoints and terminal closure refuse publication or
later reads. No retries or monitoring writes are performed.

S2k adds native Root/TrollStore `device.screen.size()` with no arguments.
Root task-25/TrollStore automation apply; helper is unsupported. The actual G1
sampler is reused for two live observations with valid fields and equal
generation/fields. Changed observations fail `context_changed`; invalid/missing
data fails `backend_unavailable`. The native pixel validator rejects fractional,
nonfinite, nonpositive, over-32768-edge or over-16Mi-pixel dimensions.
`screen_size_v2` returns `width`, `height`, `scale`, `nativeScale`,
`source:'UIScreen.nativeBounds'`, `coordinateSpace:'native-pixels'`,
`reference:'native-display'`, `status:'partial'`, `atomic:false`, `cache:'none'`,
`consistency:'endpoint_samples_equal'`, `startedMonoMs` and `completedMonoMs`.
`orientation:'unknown'`, `rotationTracked:false`, `capturePixels:null`,
`uiMapping:'unsupported'`, `verified:false` and `deviceQualified:false` are
explicit. Native-display size is not verified frame size or a coordinate
transform. Metadata-only capability discovery never invokes screen getters.
Battery and screen have independent support checks on the same run-bound
Device endpoint, shared S1 admission and 2000ms/2KiB/inherited limits. No capture,
retry, orientation inference or automatic app/input effect occurs.

Stable failure codes: `invalid_argument`, `unsupported`, `permission_denied`,
`license_required`, `busy`, `cancelled`, `timeout`, `outcome_uncertain`,
`not_found`, `expired`, `owner_mismatch`, `context_changed`, `output_limit`,
`backend_unavailable`. Never expose `raw`, `parts`, task payloads, internal
native IDs or native paths as authority. Expected native failures are results;
programming exceptions and startup contract errors may throw. Do not consume
or clear a programming exception to convert it into success.

`value` schemas are typed fields, not arbitrary copies of a legacy response.
An effect result identifies `queued`, `completed` or `outcome_uncertain` with
the backend's actual evidence. A queue acknowledgement does not assert physical
completion. Failure after a potentially delivered effect is not automatically
retryable. The SDK must not replay actions, change runtime privilege, reacquire
a frame, launch an app to probe a capability or retry a helper start after a
lost acknowledgement.

## Timing, arguments and coordinates

Every duration, timeout and interval is an integer number of milliseconds.
No strings, booleans, NaN, infinity, fractions, negative values or overflow are
coerced. Unknown keys, legacy `duration`/seconds keys and accessor properties
are invalid in the touch contract. Arguments use own enumerable data fields.

| Operation/schema | Contract |
|---|---|
| `sleep(ms)` | `0..300000`; monotonic cancellation/deadline; no playback-speed scaling. Value includes requested/elapsed milliseconds. |
| `touch.tap({x,y,space,durationMs?})` | `durationMs=50` if absent; otherwise `1..60000`. |
| `touch.longPress({x,y,durationMs,space})` | Explicit `durationMs`, `1..60000`; same native operation as a timed tap. |
| `touch.swipe({from,to,durationMs})` | `from` and `to` are explicitly space-labeled points; explicit `durationMs`, `1..60000`. |
| `touch.gesture({points,durationMs,finger?})` | 2..512 explicitly space-labeled points; explicit `durationMs`, `1..60000`; `finger=0` if absent, otherwise integer 0..9. |
| `touch.batch(commands)` | 1..256 objects; each has `type:tap/swipe/longPress/gesture` and the corresponding fields. At most 8192 total points and 300000ms planned duration. No strings, RAW or arbitrary task commands. |
| Wait timing | `{timeoutMs:5000,intervalMs:100}` defaults; timeout `0..300000`, interval `1..60000`; timeout zero performs at most one observation. |

P3a replaces the formerly ambiguous touch-space spelling with the
`explicit_touch_coordinates_v2` contract. Every touch source point requires its
own `space`. `touch-pixels` is the actual numeric HID driver's raster (integer
indices, each 0..9999 and below the actual width/height). `normalized` is a
continuous fraction of those same driver axes: [0,1) per axis, converted once
with floor(value × extent) before an entire batch is admitted. It is not a
fraction of an app/UI/frame. `native-pixels`, `ui-points`, `render-pixels` and
`frame-pixels` describe distinct spaces, but **no current provider proves their
mapping to touch**. They fail `geometry_transform_unsupported` with no effect;
missing/malformed/unknown space is invalid_argument. No rounding of submitted
pixel indices, clamping, rotation guessing or hidden captures. Frame ROI edges
retain their separate frame-local contract. See [P3a](js-sdk-v2-p3-coordinate-contract.md).

`TLinkJSArguments.js` implements pure ES5 preparation for these touch, batch,
sleep and wait schemas. It does not dispatch or replace native argument,
authorization and ownership validation. A batch prepares every command before
any native dispatch. A successful preparation is not a transactional guarantee
once native execution starts. Providers must report partial/uncertain outcomes
and clean up only their owned input.

Registry deadlines are **ceilings**, not permission to lengthen existing RPC,
task or caller windows. Native budget, cancellation, license/revoke and helper
policy may stop an operation earlier. Preserve the existing one-RPC-per-batch
boundary; do not expand a batch into N helper RPCs.

## Manifest and bundle component

V2 requires `manifest.json`; all fields below are explicit:

```json
{
  "name": "Demo",
  "runtime": "javascriptcore",
  "apiVersion": 2,
  "entry": "main.js",
  "coordinateSpace": "native-pixels",
  "execution": "native",
  "profile": "core",
  "requiredCapabilities": ["screen.capture", "frame.pickColor", "frame.pickColors", "frame.close"],
  "optionalCapabilities": ["ocr.tesseract", "ui.find"]
}
```

Unknown manifest fields are rejected, including legacy runtime-selection and
permission flags. `name` is 1..128 UTF-16 units without controls; `apiVersion`
is numeric 2, never a boolean/string. Runtime and manifest coordinateSpace must
match the example; the manifest field native-pixels is not an implicit touch
coordinate default under P3a. Execution is `auto/native/helper`; profile is `core/rich`. Capability
lists are required, disjoint, unique arrays of at most 128 names, each at most
128 units, with dot-separated alphanumeric components starting with a lowercase
letter. Unknown optional capabilities can be reported unsupported; unknown
required capabilities fail preflight.

The manifest maximum is 64KiB. Entry is an explicit, case-sensitive `.js` path.
No fallback `main.js` for an invalid/missing manifest. Optional `info.plist`
is bounded to 64KiB; if it contains `Entry`, it must agree exactly. A runtime
must reject a helper RPC path/manifest that disagrees with this validated
bundle. The manifest is not an authorization grant or a replacement for native
helper allowlists.

`TLinkJSManifest` holds a per-run directory descriptor. It reads children with
`openat`, pins each parent directory, refuses symlink components/leaves, opens
nonblocking before rejecting non-regular files, checks size before allocation,
bounds every read and detects growth/normal concurrent modification. It rejects
invalid UTF-8, BOM, duplicate decoded JSON keys and JSON nesting above 64.
Entry source is snapshotted once and cannot be reopened through the module API.
Relative paths reject traversal, absolute paths, backslashes, colons, empty/dot
components and control characters.

Production v2 admission now uses `openBundle:underRoot:error:`. It pins the
native scripts root and walks every project directory with `openat` and
`O_NOFOLLOW` before opening metadata/modules. Native scope is the existing
`/var/mobile/Library/TLinkauto/scripts` path and its stock `/private/var` alias;
Root also recognizes its existing `/rootfs` data-root equivalents. These roots
are native constants, never supplied by a manifest. The standalone
`openBundle:error:` component factory does not grant arbitrary root authority.
The OS-owned ancestors above the selected native scripts root remain trusted;
project descendants and the scripts-root leaf cannot redirect through symlinks.

Root pins the admitted bundle on the native task context through repeat runs
and closes it before publishing terminal/idle. Helper independently rereads
bounded metadata, verifies the RPC manifest/entry against the actual bundle,
and owns its descriptor through the worker. TrollStore admits the original
selection before resolving project symlinks, retains one bundle snapshot for
the session and drops it on terminal. Each iteration still receives a fresh
JSContext and module cache. Metadata parse failures do not silently fall back
to a JavaScript entry; RAW's independent legacy behavior remains separate.

The shared ES5 module factory consumes this private descriptor reader and the
canonical device object. It loads `.js`/`.json`, supports extension candidates
and `index.js`, preserves module-relative `require` in deferred functions and
circular dependencies, and caches before further I/O. Each factory instance
gets a fresh cache. Invalid reads never fall through to another candidate;
only `not_found` permits candidate resolution. There is no external network,
Node package search or discovery outside the bundle. Source transfers are at
most 512KiB natively; secondary JS budgets are 128 attempted modules and
4194304 UTF-16 source units per run, including failed evaluations. The generated
`TLinkJSSources.h` embeds the exact tested ES5 files; generation drift fails CI.

## Capability and owned-resource requirements for the remaining tranches

`TLinkJSSDKBootstrap` is now invoked by the actual Root core, helper worker and
TrollStore session loop before constructing any legacy bridge in a v2 run.
It captures native readers, log sinks and stop checks lexically; no legacy or
private callbacks become globals. The existing shared console formatter is
reused with each runner's existing quota/retention sink. The v2 public device
tree is frozen and contains `runtime`, `sleep` and five typed `touch` methods.
Touch reports `apiAvailable:true`; Root-native/TrollStore-native select their
registered numeric endpoint and current native policy/geometry determines
backend/authorization flags. Qualification stays `not_run`. Helper negotiates a
read-only provider snapshot with its pinned Root owner before user modules. Missing
owner, endpoint, config or native policy fails closed; unsupported helpers do not
inherit the in-process endpoint. Other omitted
providers report `provider_not_migrated`. Registry presence never grants authority.
The auxiliary `module.require` capability is available. The hard-stop
capability stays unavailable and `not_run` even where a watchdog is installed.

Native v2 sleep revalidates numeric integer milliseconds, uses a steady clock,
checks cancellation/caller stop between chunks of at most 50ms, and ignores
playback speed. Root caller budget deadline/output/cancel reasons propagate;
helper retains its existing caller-managed timeout and stop mechanism. This
does not add a new manifest timeout grant or qualify a watchdog.

`runtime.info()` and `runtime.capabilities()` expose immutable run snapshots.
Capability entries separately record `apiAvailable`, `backendAvailable`,
`authorized`, `qualification` and `reason`. Presence in the registry or method
tree must not set the latter flags. Qualification starts `not_run`; only
reviewed exact-runtime/device evidence can change it. Required capabilities
must pass before entry/module evaluation and before Root's foreground-app
switch or any other effect. At this staged checkpoint Root rejects an explicit
automatic foreground target for v2 and suppresses the empty-target switch;
app effects are not available yet. `runtime.require(names)` returns typed preflight
results; native gates remain authoritative at every operation and revoke.

S3e implements `screen.capture({format:'native',ttlMs?})` on Rootfull native
and TrollStore native only, with explicit manifest intent and existing script +
automation licenses. The default TTL is 1000, explicit integer 1..5000, no silent
clamp. Other planned formats (`bgra`, `gray`, `both`) are not implemented; the
native buffer is BGRA on Root and RGBA on TrollStore, reported as such without
conversion. Native store capacity stays Root 3 / TrollStore 4, SDK cap 3 per run.
The frozen returned handle exposes dimensions, actual pixelFormat, frame-pixels
reference, requested ttlMs, deviceQualified=false and exact `close()`. S3f also
adds the retained color reads described below. Native IDs, tokens, pixel buffers,
geometry/UI orientation and global cleanup are not
exposed. Root helper capture remains unsupported. See [S3e](js-sdk-v2-s3-frame-capture.md).

Native session/run/generation and identity bind every handle. Close is
owner-scoped and idempotent for already-closed/expired native entries; cancellation
or license revoke does not block cleanup. Foreign handles and failed cleanup are
explicit errors. Native cleanup on stop/exception/timeout/revoke attempts only
this run's resources, including pending publications; expiry is the backstop.
The shared legacy store's historical eviction policy remains independent.

S3f implements `frame.pickColor(point)` and `frame.pickColors(points)` on Rootfull
and TrollStore native, with manifest intent for capture and each pick. Points have
own integer x/y and optional `space:'frame-pixels'` (omitted means the same frame).
No rounding, native-display mapping or fractional/UI coordinate conversion.
Batch is a dense 1..512 point array, all points checked before pixel read. Single
value `{x,y,red,green,blue}`; multiple value is an ordered array of these records,
including duplicate points. Native channels 0..255, no alpha/color calibration,
8M-pixel read ceiling, 3s cooperative C01/parent budget, 64KiB reply ceiling.
Both reuse the retained original BGRA/RGBA buffer and verify exact owner/live store
and TTL before/after sampling and at reply. No recapture or prefix result on
failure. Expired/evicted/closed handles are refused; helper remains unsupported.
See [S3f](js-sdk-v2-s3-frame-colors.md).

S3g adds `frame.findColor({region,color,tolerance?,step?})` and `frame.isColors(points,tolerance?)` on the same Root/TrollStore native handles. Region is an explicit contained integer `{x,y,width,height,space?:'frame-pixels'}` (positive size, no clamping), RGB is `{red,green,blue}` (integer 0..255). Tolerance is integer absolute deviation per channel, 0..255 (default 0). Step is the actual integer pixel stride 1..1024 (default 1), from the region origin. Find returns `{matched:true,point:{x,y,red,green,blue}}` for the first row-major match, or `{matched:false,point:null}` for a completed miss. isColors takes a dense 1..512 array of own `{x,y,red,green,blue,space?}` records and returns a boolean. Every point is validated before any sample, even if an earlier point mismatches. Search visits at most 8Mi verified samples, checking remaining TTL/stop at every row and at most 1024 comparisons, with 3s C01/inherited deadline and existing compute gates. No partial result or implicit recapture; both require explicit capture and operation manifest declaration and native authority. See [S3g](js-sdk-v2-s3-frame-scan.md).

Future `image.open` takes a contained bundle asset and returns an opaque image
(64-image native capacity). Stored-frame multi-color, template and OCR queries must
retain/revalidate that exact frame, enforce TTL/context/bounds and never recapture
on failure. Those image/remaining vision and screenshot methods are not implemented
in S3g. `crop` remains unavailable until a retained-frame crop provider exists;
old live `captureImage` is not that provider.

S3b installs `storage.readText(path)`, `readJSON(path)` and `exists(path)` in all
three identities. Paths are primitive strings relative to `bundle/storage/`,
1..1016 UTF-16 code units, at most 64 components with each at most 255 UTF-8 bytes. JS and native
validation reject absolute/traversal/dot/empty components, controls, colons,
backslashes, malformed Unicode and the reserved `.ptios-sdk-stage-` prefix. The pinned descriptor walker and reader are
reused with `openat`/`O_NOFOLLOW`, a nonblocking regular-file check and hard-link
refusal. No storage directory is created and no absolute path is published.

Read success is `{ok:true,code:'ok',value:textOrParsedJSON}`. Text preserves exact
UTF-8 content (including BOM/newlines); JSON rejects BOM, duplicate decoded keys
and nesting above 64. Inputs are limited to 512KiB; concurrent shrink/growth and
observed size/mtime/ctime changes fail without a prefix. `exists` is metadata-only,
returns true for an admissible regular file regardless of its size and false only
for a missing path. Refused links/types and permission failures remain errors.
Four process-wide operations are admitted through serialization, with a 5s
cooperative/inherited deadline and caller output limits. The reply ceiling is
`6*512KiB+2048` encoded bytes, accounting for worst-case text escaping.

S3c adds `storage.open(path, mode?)` with read-only `r`/`rb`. The returned
Result contains a frozen run-owned FileHandle exposing readText/readBase64/
readLine/seek/tell/close, no native identifier or path. It reuses the existing
shared engine with pinned descriptor adoption, 32 handles per run, 512KiB/transfer,
identity checks and terminal cleanup. Seek/tell return a decimal offset string.
S3d adds `storage.writeText(path,text)` and `storage.writeJSON(path,value)`
for **exclusive creation only** in an already managed storage directory with
explicit manifest intent. Native owner/device/descriptor checks, private stage,
512KiB UTF-8/JSON input, 32 actual attempts/run and Darwin `RENAME_EXCL` one-time
publication are mandatory. Existing destinations return `context_changed` with
`reason:'destination_exists'`; uncertain postcommit returns `outcome_uncertain`
without retry or deletion. Overwrite, remove, flush and writable FileHandle modes
remain unavailable. See [S3c](js-sdk-v2-s3-file-handle.md) and [S3d](js-sdk-v2-s3-storage-create.md).
S3 remains incomplete until remaining writable storage and visual resources are done.

S3a installs `device.wait.until(predicate, options?)` in all three identities
from one shared ES5 factory. Timing uses the existing Wait timing row and a
private native monotonic clock. A predicate receives a 1-based attempt number
and returns boolean or `Result<boolean>`; other values throw `TypeError`.
Programming exceptions propagate unchanged, and typed failures return immediately.
Success contains `{schema:'wait_v2',kind:'until',matched:true,attempts,elapsedMs,
timeoutMs}` in `value`; deadline exhaustion is nonretryable `code:'timeout'`
with the same schema and `matched:false`. No predicate value is returned.
Positive timeouts reject matches completed at/after deadline. Timeout zero
allows one probe without sleeping. Stop is checked before/after each probe and
sleep; the last sleep is clipped. Unsafe/regressing clocks or no clock progress
after a successful sleep fail `backend_unavailable`. At most four nested waits
share the earliest enclosing deadline; nesting state unwinds on all exits.
Native clock/sleep polling and run completion respect inherited native budgets.
This is cooperative composition: a running predicate can overrun the local wait
deadline, which is not a native watchdog or a new budget around arbitrary JS.

`device.wait.app(bundleId, options?)` uses the same engine with `kind:'app'`.
The existing default `state:'running'` observes typed app.state; S4e also accepts
explicit `state:'foreground'` using only S4d direct app.frontmost observations.
Both modes use a private bounded native Boolean probe; positive and nested
wait deadlines clip its 500ms native operation. Unknown is a miss, not proof
of absence/inactivity; context/source drift or denial ends the wait. Foreground
requires explicit wait.app and app.frontmost manifest intent, with independent
per-mode provider gate. Helper unsupported, no app launch/process-scan
foreground fallback or raw payload. Both retain the wait_v2 schema. See
[S4e](js-sdk-v2-s4-wait-app.md).

S3h adds `device.wait.color(scanOptions, timing?)` over the owned native capture
and stored `findColor` providers. Scan arguments exactly reuse `frame.findColor`;
timing reuses the Wait timing row. It returns `wait_v2` with `kind:'color'` and
no point/frame/token. Every observation captures at most one native frame with
TTL 5000ms, scans once, and attempts owned close before sleeping/recapturing.
Stop/local positive deadline after capture prevents a new scan but still closes
the frame. A successful miss can be polled again; any capture/query/cleanup error
ends the wait without recapture. Cleanup errors cannot turn into successful misses.
Original query errors/exceptions take precedence if cleanup also fails, with
unretired resources still tracked by the native run owner for terminal cleanup.
Required/optional manifest intent must separately declare `wait.color`,
`screen.capture` and `frame.findColor`. Required wait also checks the actual
run-bound driver before modules. Helper stays unsupported; existing capture,
scan authorization and native owner/TTL/compute/budget boundaries remain intact.

Image/text/element visual waits remain unavailable until their providers exist.
Every future visual observation must own and close its temporary frame.
Unsupported/permission/expired/context failures must not become retryable
misses. No action retries.

Geometry, screen description, app running queries, AX, system status and
settings remain the existing read-only/partial contracts. Clipboard metadata
has no new trusted foreground context; settings mutation stays gated closed.
Extensions are not implicitly Core. Helper admin remains false by default and
no raw task tunnel is added. Watchdog availability must be measured on the
actual context; TrollStore hard-stop remains unqualified.

S3i adds owned `FrameHandle.findMultiColor({region,points,tolerance?,step?})`.
`region` is the contained integer frame-pixel anchor rectangle; stride is 1..1024
from its origin (default 1). The dense 1..512 point table contains own integer
`{dx,dy,red,green,blue}` records, first at `(0,0)`. Signed offsets range from
-2147483647 to 2147483647; RGB and absolute per-channel tolerance are 0..255,
with tolerance default 0. Every stride-aligned anchor plus every offset must
stay in the frame before any sample; offset samples may leave the anchor ROI.
No anchor clipping/rephasing occurs. Worst-case anchors times points is bounded
to 8Mi comparisons. First row-major match returns
`{matched:true,point:{x,y,space:'frame-pixels'}}`; completed miss returns
`{matched:false,point:null}`. It provides no observed RGB or touch transform.
Native BGRA/RGBA multi-color kernels, compute/3s budget, owner/TTL/live-store
rejoin and output checks are retained. Both capture and operation manifest
declarations are required; helper is unsupported. No recapture or retry occurs.
See [S3i](js-sdk-v2-s3-multi-color.md) for validation and Apple gate limits.

S4a adds native Root/TrollStore `device.system.status()` with no arguments.
It reuses the read-only S1 sampler/formatter directly, with final checked SDK
battery sampling. `system_status_v2` has `version:2`, partial/non-atomic/uncached
observations, `deviceQualified:false`, monotonic times and existing per-field
status/value/unit/source metadata for OS, machine model, CPU, physical memory,
data-volume storage, uptime, battery and low-power state. Bytes stay decimal
strings; uptime uses seconds and battery uses percent. Available RAM is
unsupported. Invalid/missing fields remain explicit null/unavailable/unknown.
`runtime` declares only platform/native execution and registered endpoint source;
all service states remain unknown and unverified, with no peer probes. Existing
per-field verified flags mean S1 reported-value validation, not device qualification.
Root task-25/TrollStore automation, endpoint/run/stop/revoke/clock checks, shared
S1 admission, a 2s cooperative ceiling and 16KiB/inherited output limits apply.
Helper is unsupported. No monitoring/service/settings effects or unique device/user
identifiers are acquired; S1 legacy native contracts remain unchanged. See [S4a](js-sdk-v2-s4-system-status.md).

S4b adds native Root/TrollStore `device.settings.read()` with no arguments.
It directly reuses the read-only S2a sampler/normalizers/formatter, with Root
task-25 and TrollStore automation. `device_settings_v2` is partial, non-atomic,
uncached and explicitly `readOnly:true`/`deviceQualified:false`. Brightness uses
normalized 0..1 units with two finite/in-range observations agreeing within 1e-6;
low-power mode uses two agreeing boolean observations. Inconsistent samples have
null values, not a guessed latest state. Absolute volume, rotation lock,
auto-brightness and timezone stay unsupported; every `writeSupported` is false
and no setter method is installed. Field verified/device flags remain false.
Registered runtime identity, metadata-only capability discovery, native run/
endpoint/stop/revoke checks, the S2a four-slot admission, 500ms cooperative ceiling
and 8KiB/inherited output bounds apply. Helper stays unsupported, and production
mutation policy is unchanged. See [S4b](js-sdk-v2-s4-settings-read.md).

S4c adds native Root/TrollStore `device.screen.geometry()` with no arguments,
including no options object. It uses the same licensed G1 sampler as screen.size:
two valid live samples must agree in fields and observed generation. UI points,
fixed reference points, native-display pixels and scale/nativeScale are reported
independently in a partial `screen_geometry_v2` value. P3a separately exposes
nominal render pixels (bounds × scale) and, only when the same authorized native
runtime's registered touch endpoint reports consistent dimensions and generation,
actual driver touch pixels. Distinct observation/registration generations do not
establish orientation. Continuous edge coordinates never imply pixel indices
or a capture/touch transform. Capture sizes are null;
orientation is unknown, UI mapping unsupported and all verification/rotation/
capture-context flags remain false. Capabilities declare liveDisplay only, no
frame queries/conversion/capture requirement and qualification not_run. S1
four-slot admission, two-second cooperative ceiling, 4KiB/inherited output bounds,
run/endpoint/stop/revoke checks and metadata-only discovery apply. Helper remains
unsupported and no legacy wire/frame IDs are exposed. See [S4c](js-sdk-v2-s4-screen-geometry.md).

## Independent consumers and retirement blocker

Preserve external task IDs/legacy bytes, TCP/WSS, Rust remote bridge,
Python/TypeScript/WebTango controllers, RAW playback, helper protocol/policy,
native stores/capture/OCR/AX, license gates, UI, scheduler, service ownership
and H264 streaming. The machine-readable retain list links each category to
actual paths and existing regression checkers.

The historical TrollStore native recorder consumer TLinkRecordingReplaySource
generated device.readText, device.shouldStop, device.usleep and device.task.
S5c migrated new recordings to strict native RAW, retaining existing saved
artifact/legacy runner behavior. S5d removes the live TrollStore v1 example
seed/manual importer; these old source files are now explicit lab-only
fixtures, not production package resources or v2 scripts.
Modern manifest markers or a non-v1 explicit version select strict v2
validation and cannot fall through after v2 failure. Unversioned legacy/plain
JS remains a migration boundary with actual Root helper CLI/TestHost callers;
it is not an accepted v2 startup contract. No arbitrary task escape hatch
is exposed by v2.

New project creation in Root and TrollStore shares TLinkJSBundleTemplate.h:
apiVersion 2, explicit auto execution/core profile, required runtime/sleep
capabilities, common source and one entry constant. info.plist and the
written entry derive from the same manifest/template. S5a packages one
canonical 33-bundle source, S5b provides explicit exclusive import, and S5d
removes the remaining TS compatibility producer. The remaining v1 runner
retirement depends on the audited CLI/TestHost migration.

## Checks and next gate

```sh
node scripts/check-js-sdk-contract.mjs
node scripts/check-js-sdk-runtime.mjs
node scripts/generate-js-sdk-v2-sources.mjs --check
# macOS only; fail instead of skipping when Apple dependencies are unavailable:
node scripts/check-js-sdk-runtime.mjs --require-apple
```

The first gate checks registry/mapping mutations, live declaration/caller
evidence, existing checker inventory, retain-list paths and protected-source
digests. Q0 also executes the actual shared ES5 argument/module code in Node,
including timing boundaries, full invalid batch rejection, deferred require,
cycles, cache isolation, Unicode, traversal and module budgets.

On macOS the runtime gate compiles `TLinkJSManifest.mm` with actual Foundation
and JavaScriptCore, strict Clang warnings and ASan/UBSan, then runs the component
fixture. On other hosts it reports **Q1 SKIP**, never Apple PASS. The Apple
fixture compiles the shared bundle/bootstrap components directly and exercises
three context identities; it does not stand in for full iOS runner/device
qualification. Production Makefiles now compile both shared components in
Root, helper and streamd. Helper ARC exception cleanup is enabled for descriptor
owners. Both macOS validate jobs require the Apple component gate explicitly.
No workflow has been dispatched here.

An exact reversible S1 source-delta layer keeps historical whole-source
comparison guards intact: it checks the complete current hash, reverses only
reviewed deltas and verifies the complete predecessor hash. It rejects unrelated
mutations; current production components are compiled for SDK tests/builds.
The original S0 native/protocol boundary hashes and method dispositions remain
unchanged; only live declaration line evidence moves with inserted source.

Next: run Apple component/actual-runner gates, implement S2 direct typed
providers and result/admission semantics, then S3 owned resources/storage,
S4 Rich providers and S5 replay/example retirement/packaging. Execute full
regression plus Q2/Q3 against the exact candidate. Source/Node checks alone
do not complete the S1 device-dependent exit criteria or Core.

S3q adds partial, native-only screen.describe(options?). One private owned capture,
exact stored G1 geometry, optional caller-declared typed OCR, closed before
publication. AX, inline image, raw ID and UI mapping stay unsupported;
without explicit foreground option the context remains unsupported. No atomic/device verification claim; existing v1 D1
external routes unchanged. See [S3q](js-sdk-v2-s3-screen-describe.md).

S4d adds native Core app.frontmost() with explicit manifest capability, no
arguments and two bounded direct Root SpringBoard/TrollStore SBS observations.
Equal nonempty bundle/source is unverified foreground_observed; two absent
results are unknown/null; changes fail context_changed. No PID, process scan,
cache, raw fallback, app launch or pixel/app provenance. See [S4d](js-sdk-v2-s4-frontmost.md).

S4f extends screen.describe with optional foreground:true, separately declaring
app.frontmost and using two direct bounded S4d observations before/after one
private capture (after stored G1, before OCR). Same-source equal bundles are
only foreground endpoints equal unverified; changed or unknown is explicit.
Capture-call timestamps do not establish pixel ownership. AX stays unsupported;
no-context/OCR defaults, owner/TTL/license/stop and legacy routes unchanged.
See [S4f](js-sdk-v2-s4-screen-context.md).
