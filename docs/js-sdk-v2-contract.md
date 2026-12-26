# JavaScript SDK v2 — S0 contract and migration boundary

Source audited: `697e76bf250a5a4058f78f2cc485fdcd457da0c1`.
Design authority: [clean-break plan](PTIOS-JavaScript-SDK-v2-Rootfull-TrollStore-Clean-Break.md).

**Implementation state: S0 is implemented. S1 bundle/module components are
prepared, with Q0 tests and an Apple component test wired into CI. The three
production runners have not been switched to v2. S1's exit criteria, S2–S5,
Apple builds and device qualification remain outstanding.** Do not distribute
a v2 bundle as runnable against this checkpoint. No claim of Core parity,
new provider availability, hard-stop support or performance improvement is made.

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

The audit records 42 JavaScript files in the packaged Root examples, TrollStore
compatibility examples and TestHost companions. It records direct `device.name()`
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

`device.runtime.apiVersion` is the read-only number `2`.
`device.runtime.shouldStop()` returns a boolean without starting native work.
Other operations use these result envelopes:

```js
{ ok: true, code: 'ok', value: value }
{ ok: false, code: 'unsupported', error: 'Backend not available', retryable: false }
```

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
| `touch.tap({x,y,durationMs?,space?})` | `durationMs=50` if absent; otherwise `1..60000`. |
| `touch.longPress({x,y,durationMs,space?})` | Explicit `durationMs`, `1..60000`; same native operation as a timed tap. |
| `touch.swipe({from,to,durationMs})` | `from` and `to` are pixel points; explicit `durationMs`, `1..60000`. |
| `touch.gesture({points,durationMs,finger?})` | 2..512 pixel points; explicit `durationMs`, `1..60000`; `finger=0` if absent, otherwise integer 0..9. |
| `touch.batch(commands)` | 1..256 objects; each has `type:tap/swipe/longPress/gesture` and the corresponding fields. Total planned duration at most 300000ms. No strings, RAW or arbitrary task commands. |
| Wait timing | `{timeoutMs:5000,intervalMs:100}` defaults; timeout `0..300000`, interval `1..60000`; timeout zero performs at most one observation. |

A pixel point is `{x,y,space:'native-pixels'}`; `space` may be omitted when the
operation already has this provenance. Coordinates are finite numbers in
`0..2147483647`; preserve fractional values during preparation. The native
provider must additionally check actual display/frame bounds and supported
numeric precision before admission. Do not silently round, clamp, rotate or
convert to UIKit points. AX points use explicit UI provenance and current
context verification; they are not accepted as native pixel points.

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
  "execution": "auto",
  "profile": "core",
  "requiredCapabilities": ["screen.capture", "frame.pickColor"],
  "optionalCapabilities": ["ocr.tesseract", "ui.find"]
}
```

Unknown manifest fields are rejected, including legacy runtime-selection and
permission flags. `name` is 1..128 UTF-16 units without controls; `apiVersion`
is numeric 2, never a boolean/string. Runtime and coordinates must match the
example. Execution is `auto/native/helper`; profile is `core/rich`. Capability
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

The adapter must obtain/authorize the bundle root in its trusted scripts-root
scope **before** using this component. Pinning a supplied bundle descriptor does
not by itself authorize arbitrary absolute roots or solve caller path-selection
policy. Ancestor symlinks above the supplied root remain the caller's root
selection responsibility. This is an explicit S1 integration requirement.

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

`runtime.info()` and `runtime.capabilities()` expose immutable run snapshots.
Capability entries separately record `apiAvailable`, `backendAvailable`,
`authorized`, `qualification` and `reason`. Presence in the registry or method
tree must not set the latter flags. Qualification starts `not_run`; only
reviewed exact-runtime/device evidence can change it. Required capabilities
must pass before entry/module evaluation and before Root's foreground-app
switch or any other effect. `runtime.require(names)` returns typed preflight
results; native gates remain authoritative at every operation and revoke.

Capture accepts `{format:'bgra'|'gray'|'both',ttlMs?}`, with TTL default 1000,
explicit TTL integer 1..5000, no silent clamp. Native capacity stays Root 3
frames, TrollStore 4 frames, 64 images. Do not promise the larger limit as a
portable guarantee. `screen.capture` returns a small opaque native-backed frame;
`image.open` takes a contained bundle asset and returns an opaque image. Native
session/run/generation and identity bind every handle; script-visible numeric
IDs are not authority. Metadata is read-only. Stored-frame color, template and
OCR queries retain that exact frame, enforce TTL/context/bounds and never
recapture on failure. `crop` remains unavailable until a retained-frame crop
provider exists; the old live `captureImage` operation is not that provider.

Every handle has owner-scoped idempotent `close()`. Close after a successful
close is successful without another release. Foreign/expired/stale operations
fail explicitly. Native cleanup on stop/exception/timeout/revoke must release
only this run's resources, including pending publications; no global release.

Simple storage is bundle-local under `storage/`, bounded to 512KiB per
transfer, with strict UTF-8/JSON. The future storage adapter must use descriptor
containment for reads **and** writes/removes, with no metadata/source mutation
or symlink/race escape. Reuse the current FileHandle implementation: 32 handles,
512KiB/transfer, existing modes, text/base64/line/seek/tell/flush/close. Do not
write a second native filesystem engine. Storage/FileHandle adapters and
native handle/generation bindings are S3 work, not supplied by the module
reader in this checkpoint.

Waits are bounded synchronous compositions over advertised capabilities.
Every observation owns and closes its temporary frame. Predicate/programming
exceptions propagate. Expected unsupported/permission/expired/context failures
are not swallowed as retryable misses. No action retries.

Geometry, screen description, app running queries, AX, system status and
settings remain the existing read-only/partial contracts. Clipboard metadata
has no new trusted foreground context; settings mutation stays gated closed.
Extensions are not implicitly Core. Helper admin remains false by default and
no raw task tunnel is added. Watchdog availability must be measured on the
actual context; TrollStore hard-stop remains unqualified.

## Independent consumers and retirement blocker

Preserve external task IDs/legacy bytes, TCP/WSS, Rust remote bridge,
Python/TypeScript/WebTango controllers, RAW playback, helper protocol/policy,
native stores/capture/OCR/AX, license gates, UI, scheduler, service ownership
and H264 streaming. The machine-readable retain list links each category to
actual paths and existing regression checkers.

**The TrollStore recorder is a native-owned production JavaScript consumer.**
`TLinkRecordingReplaySource` generates `device.readText`, `device.shouldStop`,
`device.usleep` and `device.task(10,...)`. This is not an example. Changing
strict JS startup or removing those bindings without migrating this path would
break recording replay. S1/S2 must preserve independent RAW semantics through
an audited native replay path or a separately reviewed migration. Do not keep
an arbitrary-task v2 escape hatch to work around it.

## Checks and next gate

```sh
node scripts/check-js-sdk-contract.mjs
node scripts/check-js-sdk-runtime.mjs
node scripts/generate-js-sdk-v2-sources.mjs --check
```

The first gate checks registry/mapping mutations, live declaration/caller
evidence, existing checker inventory, retain-list paths and protected-source
digests. Q0 also executes the actual shared ES5 argument/module code in Node,
including timing boundaries, full invalid batch rejection, deferred require,
cycles, cache isolation, Unicode, traversal and module budgets.

On macOS the runtime gate compiles `TLinkJSManifest.mm` with actual Foundation
and JavaScriptCore, strict Clang warnings and ASan/UBSan, then runs the component
fixture. On other hosts it reports **Q1 SKIP**, never Apple PASS. The Apple
fixture compiles the shared bundle component directly; production Makefile/runner
integration remains part of S1. Both production CI validate jobs run the new
gates. No workflow has been dispatched here.

Next: run the Apple component gate; then wire the shared bootstrap/manifest
into each actual runner, resolve recording replay, implement truthful
capability preflight and safe root selection, add native deadline/owner-bound
providers, migrate/package common examples, and execute existing regression
plus Q1/Q2/Q3 against the exact candidate. Do not mark S1 or Core complete
from these preparatory component checks.
