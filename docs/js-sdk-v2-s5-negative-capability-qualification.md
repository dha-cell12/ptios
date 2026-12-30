# S5i — SDK v2 negative capability qualification and retained v1 evidence

Base 00cd1f36 (S5h). This is a component-level readiness and fail-closed
regression checkpoint, not a device lab project, a native provider addition,
a privilege change or an SDK v1 retirement. The current six lab-only
observation projects and production canonical example inventory do not change.
All seven legacy TestHost scripts, their dedicated checkers, native providers,
runtime entrypoints, helper policy, package contents and TCP/RAW/external
controllers remain unchanged.

## Registry is not authorization

The actual stable registry in `shared/jsruntime/TLinkJSContract.def` has 63
operations, 54 implementation-wired after P5d and the following **9 registry-only**
operations. Implementation-wired does not mean a provider is available on
every platform, authorized for this run or physically qualified. The new
test-only JSON fixture pins the exact IDs/symbols/capabilities and the actual
Foundation snapshot must return all false:
`apiAvailable:false`, `backendAvailable:false`, `authorized:false`,
`qualification:'not_run'`, `reason:'provider_not_migrated'`,
`authorizationCode:'permission_denied'`. The public `runtime.require`
returns `ok:false,code:'unsupported',retryable:false`, no value, because
availability precedes authorization. A manifest is intent, never a grant.

| ID | Capability | Concrete prerequisite before any future implementation |
| --- | --- | --- |
| 56 | app.canHandleURL | Existing A2 has no exact trusted URL-handler answer; require independently verified scoped handler observation, no launch/network/inference from installed schemes. |
| 60 | ui.snapshot | Independently established already-authorized read-only AX provider, foreground/scene/identity join, secure-field policy before access, bounded output/time and real TestHost comparison. |
| 61 | ui.find | Same safe bounded provider plus exact typed selectors, uniqueness and partial/unknown semantics. |
| 62 | ui.at | Same provider plus independently qualified coordinate/scene mapping, no inferred capture ownership. |
| 63 | ui.tap | Separate explicit action gate; exact current selector uniqueness, foreground identity/mapping, owner/stop/outcome proof. Read-only partial AX is insufficient. |
| 75 | wait.element | Proven typed safe ui.find provider with exact unknown/partial/refusal, deadline and cancellation; cannot substitute color/text matching or polling an unsupported result. |
| 76 | wait.elementGone | Same, with independently observed disappearance, not absence inferred from partial/unsupported data. |
| 86 | storage.remove | Separate approved create/owned managed-storage deletion transaction, descriptor identity/race/link bounds and destructive action semantics; existing storage remains read-only/create-exclusive. |
| 110 | clipboard.metadata | Trusted authorized foreground metadata context and approved privacy-bounded provider, with no content, no fallback and evidence that authorization cannot invoke a board outside that scope. |

Separate from the registry, `runtime.stop.hard` is a **metadata-only**
unavailable capability with reason `actual_runner_watchdog_not_qualified`;
it must not be counted among the 9 or represented as working simply because
cooperative `runtime.shouldStop()` or stop polling exists. A future hard
watchdog guarantee requires actual runner termination/late-callback/ownership
and device evidence; no test here simulates that claim. An unregistered
syntactically valid name also fails preflight.

## P5a/b/c/d wired effects with unavailable-host refusal

P5d touch.zoom (15) is wired on Root/TrollStore native only with a qualified atomic-pair adapter; unavailable-driver and helper contexts report native_atomic_pair_unavailable. Shared storage.stat and file.stat add two metadata-only operations (88/89) across admitted storage runners. Their presence grants no new data scope or device qualification.

P5c app.open (55) is wired for Root native only with a direct one-attempt launch provider. In the controlled fixture without an endpoint it reports native_app_launcher_unavailable; helper reports native_app_owner_unavailable and TrollStore owner_bound_app_launcher_unavailable. Required capability refusal and optional probe remain side-effect-free; no automatic launch, fallback, or device qualification.

`feedback.toast` (ID 100), `feedback.alert` (ID 101) and `feedback.dialog`
(ID 102) are no longer registry-only: Root native now has typed implementation
wiring. Alert and dialog use their own modal endpoints, not a toast endpoint
or legacy fallback. The shared API accepts text and optional timeout for
alert, and text, bounded choices and optional timeout for dialog, with no
input field. In this generic fixture, however, no native UI endpoint is
installed. The three tested identities report
`apiAvailable:true`, `backendAvailable:false`, `authorized:false`, and
`qualification:'not_run'` for all three operations, with reasons
`native_ui_presenter_unavailable` (Root native), `native_ui_owner_unavailable`
(Root helper), and `owner_bound_ui_service_unavailable` (TrollStore native).
No declaration, required or optional, can grant an unavailable backend.
The test obtains refusal via `runtime.require` and never invokes any of the three effects. Legacy aliases remain absent.

TrollStore's previous unauthenticated loopback TCP 6017 UIService transport
does not join the caller's run owner, deadline or cancellation, and its
legacy ACK can report queued even if presentation rejects. The clipboardd
fallback can asynchronously retry after the original caller exits. These
paths must not be substituted for a typed provider. Alert and dialog likewise
remain unavailable on TrollStore and Root helper until a verified owner-bound
modal presenter is implemented. A future separate
owner-bound UIService route needs verified peer identity, bounded admission
and commit semantics, stop/deadline before presentation, exact ownership
and expiry, no legacy-window replacement or raw tunnel, and actual Apple
and device qualification without expanding privileges.

## Why AX and clipboard are not migrated

The legacy implementation `shared/TLinkAccessibilityTree.mm:TLinkAXPrepare`
loads private runtime functions and actually calls accessibility/automation
enable and requesting-client override functions; introspection calls can
reach preparation. A typed v2 read-only API cannot call that implementation
and then filter its output: flag/client changes already happened and the
legacy element payload isn't an approved secure-data allowlist. S4g remains
blocked. Do not query AX, mutate settings, elevate accessibility permissions,
infer a foreground app from process scans, add a raw tunnel, or call legacy
code to fabricate a v2 snapshot. The native test links SDK bootstrap plus
manifest/file primitives only, not the legacy AX provider.

C1 legacy `shared/TLinkClipboardMetadataBindings.h:TLinkInvokeClipboardInfo`
uses an empty native access policy via `TLinkRunClipboardMetadata(stop)`;
the existing unqualified foreground context is deliberately unsupported even
though the historical v1 API name exists. Metadata/content/remote/image-
dimension/post-write gates remain false. No pasteboard acquisition, clipboard
daemon/content fallback, type names, counters, data or permission expansion.
Canonical v2 `clipboard.metadata` is even stricter: no callable provider,
not a fabricated successful empty-board response. The dedicated C1
privacy/gate regression remains unchanged.

Legacy `test-host/SmartWait.js` manipulates the authorized TestHost fixture
and verifies true AX appearance/disappearance and reset-generation/revision
truth via unique identifier and foreground app state. V2 wait.until,
wait.app/color/image/text are independent already tested capabilities,
not substitutes for this test. The new regression only probes a pure
`wait.until` predicate returning capability denial: one evaluation, unchanged
unsupported code, no retry/sleep/miss/matched conversion. A single true pure
predicate verifies that the shared wait engine is not globally blocked.
No actual app state, image, OCR, UI or clipboard is touched.

## Actual component test matrix (same source across Node and Apple)

- `test/fixtures/js-sdk-v2-unavailable-capabilities.json` pins registry-only
  operations, the five wired-but-unavailable effect cases, the separate hard-stop metadata name, six shared baseline
  capabilities, unknown valid token and legacy alias denylist.
- `test/fixtures/js-sdk-v2-unavailable-probe.js` is an internal test entry,
  never packaged or staged into managed Scripts. Verifies actual runtime
  metadata immutable, explicit optional/undeclared flags false, absent
  unimplemented namespaces/methods/legacy raw/task/content aliases and global bridge names,
  denied direct/mixed/batched runtime.require, duplicate and unknown errors,
  same denial returned by wait.until once and separate cooperative control.
- `test/js-sdk-v2-unavailable-capabilities-test.mjs` uses the actual shared
  ES5 bootstrap, module loader, arguments and wait factory with controlled
  host hooks that throw on any backend or fallback. It verifies actual source
  registry/default-vs-override/native wiring, no AX/clipboard/raw provider
  references in v2, and guards retained legacy call sites and 42-source
  inventory. Required single capability (9 registry-only + five unavailable effect operations + hard), all blocked, unknown and
  mixed shared capabilities refuse before module reader/clock/fallback.
- `test/js-sdk-v2-unavailable-capabilities-runtime-test.mm` creates independent
  scratch fixture manifests, calls actual Foundation capability snapshot and
  manifest preflight, and executes the same test entry through actual
  JavaScriptCore runtime for optional/undeclared. Required refusal occurs
  after descriptor/manifest admission but before bootstrap/user entry
  execution (not a claim that no manifest/entry file bytes were opened).
  Assert exact NSError code/name, no entry canary, device global or log.
  No physical device, privileged provider, service, pasteboard or network.

Matrix: Rootfull native, Rootfull helper, TrollStore native; all 9 stable
registry-only plus five wired-but-unavailable effect operations and separate hard watchdog, mixed/all/unknown required refusal,
optional all and undeclared. 51 required refusals, six successful structural
component-only probe runs, 90 one-evaluation unsupported waits. Every probe
sets device_verified:false, qualification_complete:false. These are
regressions that **pass for refusing unsupported functionality**; no device
function is claimed successful. Node-controlled hook counts are not Apple
execution; Q1 is a separate actual Foundation/JSCore gate.

## Retained legacy consumers and exit blockers

S0 source collector still finds exactly 42 JS files: 23 Root example sources
(21 .tl bundles plus two module files), 12 historical TrollStore examples,
seven native TestHost companions. Exact source binding counts stay 103
Root in-process / 113 TrollStore / 75 Root helper. This is a finite source
inventory, not proof that external/custom/dynamic consumers cannot exist.

| Retained v1 group | Actual need / retirement boundary |
| --- | --- |
| Root packaged 21 bundles, 23 JS files under layout/var/mobile/Library/TLinkauto/scripts/examples | Existing helper CLI regression and device smoke default paths, administrative refusal, failure evidence, JS exception, stop, timeout and legacy storage/clipboard/UI/touch profiles. Preserve until separately audited equivalent and actual Apple/device coverage. |
| TrollStore stream-app/app/CompatibilityExamples 12 source scripts | Already removed from production resource/seed/import in S5d, held solely for explicit old lab qualification/frozen evidence. No automatic source or user file deletion. |
| TestHost AppQueries, DeviceSettings, SystemStatus, ScreenGeometry, DescribeScreen | S5f/g/h have six partial typed observation projects; URL handler, independently measured values, stored-frame/rotation/marker/ground truth and separate legacy report semantics still not replaced. |
| TestHost SmartWait and ClipboardInfo | AX/fixture action/reset oracle and approved metadata provider absent; negative gate regression only, not a v2 success migration. |
| v1 native in-process/helper/TrollStore entrypoints and direct CLI/scheduler | Still independent reachable legacy or qualification paths. Recorder now native RAW for new TS recordings; old selected artifacts/replay and user-managed files are not silently relabeled or removed. |
| External WebTango/Python/controller/browser/RAW/TCP and public/unknown dynamic callers | Separate compatibility/authorization contract. No inference from lack of user-written JS examples; no wire, permission or runtime alias retirement without independent consumer audit. |

No additional safe equivalent of SmartWait/ClipboardInfo exists at this
checkpoint. The next [S5j](js-sdk-v2-s5-qualification-preflight.md) adds exact **offline qualification readiness**
for the existing six v2 observation projects and independently retained
helper/package/legacy boundaries, or authorized Apple/Q2/Q3 execution in
appropriate environments. Do not create fake migrated tests to get a green
number. Root package-only legacy consumers should be audited before any
possible test-only isolation; active v1 CLI/negative/device coverage and
existing user files must remain intact until replacement evidence exists.

## Running the independent gates

    node test/js-sdk-v2-unavailable-capabilities-test.mjs
    node scripts/check-testhost-qualification.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native
    # Apple computer / macOS CI only:
    node scripts/check-js-sdk-runtime.mjs --require-apple

The first command needs no device, credentials or network. TestHost Q0
includes controlled source/Node checks, not actual app package proof. Existing
strict Apple SDK checker adds the native component executable, with unchanged
compiler/ASan/UBSan gates. All previous native/legacy TestHost checks and all
110 official independent checkers remain in the same manifest. No actual
CI dispatch, install, trigger or device operation performed in this tranche.

For future Q1, run the strict command on actual Apple SDK, capture exact
commit/flavor/results including all 51/6/90 native cases. Q2 requires actual
Root/TrollStore and TestHost artifact build and review tied to exact SHA; Q3
requires a separately authorized controlled device, independent app/ground-
truth evidence and actual provider per-capability qualification. For closed
operations, keep them closed and record unsupported/not-qualified rather
than device PASS. Existing production release/license/automation/provider
gates are unchanged.

## Final local evidence

Historical final local S5i (before P5a) Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official independent manifest checkers + one diagnostic-runner unit = 111/111 PASS, exit 0, 498 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 98.9s; TestHost Q0 PASS in 11.9s. Focused AX snapshot/admission 100k+ lifecycles and 160k concurrent attempts, C1 metadata 100k lifecycles/80k concurrency, unchanged SmartWait v1 and C1 legacy TestHost companions, 25 runner/20 evidence Python tests, six staged S5f/g/h bundles and new S5i controlled Node 51 refusals/6 probes/90 unsupported waits PASS. Actual Apple Foundation/JavaScriptCore preflight/entry fixture source reviewed and wired, NOT RUN here; iOS/TestHost package Q2 and real device/independent qualification Q3 NOT RUN. No native/legacy/production/transport or gate behavior changed, and only narrow S5i fixture paths were added to existing StreamControl workflow path filters. Six lab source bundles/24 files inventory unchanged (SHA-256 d980f579b66d523e48fc63ffb8e9daf40552c3a043ed53c569bb82616eb319e0).

The subsequent expanded batch wires ID56 `app.canHandleURL` on Root native
with the public `UIApplication.canOpenURL:` selector for exactly five fixed
scheme references, true or unknown (never false), no launch and no handler
identity. Helper and TrollStore remain explicit wired-unavailable cases.
The historical registry-only table above describes S5i, not current provider
availability; the current negative fixtures pin eight registry-only and six
wired-unavailable operations for unavailable profiles. See the expanded batch
contract for the new independent managed directory and positional read grants.

The S4g/P6 readiness tranche now gives each of the exact eight registry-only
operations an immutable production closed-gate readiness contract, with
controlled C++ and Apple fixture prerequisites. This does not add a callable
method or activate a provider. See
[js-sdk-v2-s4g-managed-provider-readiness.md](js-sdk-v2-s4g-managed-provider-readiness.md)
for the per-operation evidence and remaining activation blockers.


S4g2 adds a consented own-app TestHost provider with shared registered endpoint
admission. It cannot register a shipping JS capability; the Apple controlled
Foundation/JSC fixture asserts the same production closed gate before and after
local provider execution. The existing 8 negative entries stay unchanged.
