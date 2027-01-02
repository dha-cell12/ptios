# SDK v2 real-device smoke and functional QA

Use only the actual PTIOS product DEB or TrollStore TIPA. Do not package or
install a test-only IPA. Fixed baseline apps confirmed installed on the
RootHide iPhone on 2027-01-01:

| App | Bundle ID | Controlled test |
|---|---|---|
| Calculator | `com.apple.calculator` | Known arithmetic, input, frame/RGB/OCR result |
| Settings | `com.apple.Preferences` | Public navigation and list scrolling; no settings mutation |
| Clock | `com.apple.mobiletimer` | Tab navigation, stopwatch/picker, state changes; do not alter alarms |
| Safari | `com.apple.mobilesafari` | Fresh test-only tab, controlled local page/forms, zoom, waits; no account or browsing history access |
| Notes | `com.apple.mobilenotes` | Temporary local note only, Unicode, keyboard/clipboard; no existing note reads |
| Files | `com.apple.DocumentsApp` | Unique local test directory/file only; never inspect or delete personal files |
| Tips | `com.apple.tips` | Excluded on this iPhone: actual screen is TrollStore persistence helper |

Begin with independently verified app-open/foreground and the installed
candidate identity, then use the production SDK entry point. For each case
record exact OS/backend, API result, independent visible ground truth, and
cleanup. Test actions must remain on the approved app and owned temporary
fixtures. Keep content private, do not log protected data or unrelated screen
content; use the low-risk apps first. If app launch or a capability is not
available, record that explicitly rather than switching to another native route
without distinction. Screen OCR/touch results are not a UI-tree result.

`ui.snapshot`, `ui.find`, `ui.at`, `ui.tap` and `wait.element`/`elementGone`
remain production-gated until an actual authorized platform provider exists.
Only count genuine product-origin results on real applications as functional
passes. A local provider/socket fixture or syntax check cannot qualify them.

## Stock-app visual controls (explicit alternative, not accessibility tree)

The product SDK adds a shared JavaScript convenience facade using only existing
native foreground, Tesseract ROI and touch primitives. No standalone IPA or
new native entitlement is necessary. Declare the underlying capabilities
`wait.app`, `app.frontmost`, `wait.text`, `screen.capture`, `ocr.tesseract`;
add `touch.tap` only for the explicit coordinate action. Native execution
and Rich profile are required where those providers require them.

```js
var roi={region:{x:720,y:350,width:460,height:330,space:'frame-pixels'},
  language:'eng',psm:7,scaleUp:1,whitelist:'0123456789'};
var found=device.visual.findText('com.apple.calculator','12',roi);
var waited=device.visual.waitText('com.apple.calculator','12',roi,
  {timeoutMs:4000,intervalMs:200});
```

Only literal match status is returned; raw OCR output, accessibility fields,
and point inference are not returned. The foreground app is positively checked
before and after each native OCR probe. Errors, unknown/mismatched foreground,
cancellation and expired deadlines do not turn into completed misses.

`device.visual.tapText(bundleId,literal,roi,touchPoint)` requires a separately
selected touch-pixels or normalized point and a positive single observation.
It checks foreground again and permits one native tap (preflight 2 seconds,
touch duration at most 500 ms). It never maps frame pixels into touch space
or retries; endpoint samples cannot establish atomic app/pixel ownership or
element hit. The result explicitly reports atomic=false, elementVerified=false,
physicalCompletionVerified=false. A safe script must verify the resulting
screen state independently. No visual miss can prove element absence.

This does not activate or replace ui.snapshot/find/at/tap or wait.element/Gone.
Those remain gated for actual AX semantics. Do not use visual controls for
password fields, private text, app switching races or destructive actions.

January 1 device baseline: Calculator arithmetic and Clock stopwatch/analog
swipe verified visually; Settings, Safari and Notes launch verified, Files
foreground transient, Tips replaced by TrollStore Helper. Use those real
surfaces, not a new TestHost IPA.

## Explicit stock-app AX authorization qualification

On native Root or TrollStore builds containing the existing AX backend, the optional
`device.runtime.probeAccessibility(bundleId)` diagnostic requires explicit
`runtime.capabilities`, `app.state`, and `app.frontmost` declarations. Only the
Calculator and Clock qualification targets are accepted. Invoke it after
opening the intended app; the caller must be bound to a native run.

The diagnostic verifies endpoint samples and the registered primary process
identity before and after one AX root element-list request (exact V1 attribute
3015), with a bounded parent-aware deadline. The provider-owned array is only
type-checked and released; there is no child enumeration, count, label, value,
identifier or coordinate read. Provider-side allocation is not bounded here.
It does not load AXRuntime, enable accessibility, assume an AX client identity,
or perform input. It also refuses to borrow AX after any process-local V1
preparation attempt, and cannot overlap V1 preparation. It returns only an
outcome such as `root_elements_observed`, `legacy_client_prepared`,
`request_rejected`, or `framework_not_loaded`; success of this one request is
not proof of scene ownership, classification, hierarchy access, or authorization
to read arbitrary UI metadata. All six UI/wait registry gates remain closed.
The diagnostic is not called during normal capability discovery. No IPA or
TestHost install is required for this qualification.

The RootHide iPhone8,2 test of fbfc81b8 found both stock-app probes timed
out; independent foreground and AppState reads took 1 and 69ms, while a
second probe took 505ms. The probe's nested provider callbacks previously
reran both full authority/discovery policies at every cooperative stop.
The repaired path leaves each App provider's own operation checks intact
and separates these inner polls from full checks of both policies at
entry, before/within/after the AX request, and publication. A failure is
latched; no cached allow survives an authority denial. Per-operation
500ms ceilings and the parent-aware 2500ms overall ceiling are unchanged.
On a failed diagnostic, the fixed "phase" indicates where it stopped
(before_context, before_read, root_read, after_read, after_context,
publish); no target metadata or UI content is added. Actual AX read
access remains unverified pending retest on the new binary.

Device retest of b4cfa402 (RootHide, iPhone8,2) verified all six binary
identities and 157 file-backed sections: Calculator 169ms and Clock 141ms,
both completed with request_rejected and rootReadObserved false. Neither
result is a demonstrated permission denial. The following diagnostic
version includes nativeEvidence.step, signed numeric timeoutCode/rootCode
(null if not attempted), and read-only tri-state observations of the two
Accessibility switches (null if not already available). It never writes a
switch or calls a client override, and does not continue to the root list
if timeout configuration fails. No retry or child metadata read is added.
The root probe has no proof of semantic elements until the root array is
observed, and even then tree authorization stays false. The native
evidence is discarded if the context or policy changes.

Reference reviewed: [iCLI Accessibility.m at bdc22f3b](https://github.com/owngoal-dev/icli/blob/bdc22f3b6b8c4f2cea9a41d58e89ad9edc1aa53d/Sources/IcliPrivate/Accessibility.m).
It similarly reads the root list, but has a different setup lifecycle,
and observes root-copy errors without requiring a positive timeout setter
receipt. We retain the stricter setter prerequisite and existing limits.


## Existing V1 selector compatibility (RootHide observed)

On iPhone8,2 with RootHide/iOS 15.8.8 and exact commit 85313485,
the first legacy snapshot immediately after preparation failed
(ui_element_query_failed, 164 ms). A later V1 capability query was ready
(24 ms), and the legacy native uiFind selected exactly one Calculator
digit button (7) in 84 ms, with non-partial/non-truncated output and an
unchanged foreground context. Both client-override symbol observations
were false. This does not establish which individual initializer action
caused readiness, nor establish a production accessibility grant.

V2 now has a narrow native compatibility operation:

    // Native Rich script; explicitly declare runtime.capabilities,
    // app.frontmost and app.state in the manifest.
    var result = device.runtime.findPreparedCalculatorButton("7");
    console.log(result.ok ? result.value.found : result.code);

This uses the same in-image V1 TLinkAXFindElement backend, its queue,
selector and complete-snapshot checks. It only runs on an independently
already-prepared V1 lane; it cannot activate the lane or change client
identity. The target must be the current foreground stock Calculator and
the selector one ASCII digit. The adapter binds the existing V2 native
caller/authority and process-birth context before and after the call.
It returns a Boolean and a bounded exact match count, not the legacy
tree, label, value, identifier, activation point or any mutation. No
fallback, retry, app launch or tap is issued by this method. Unprepared,
busy, incomplete, ambiguous, cancelled and changed-context cases never
become an affirmative match. The legacy V1 serializer is unchanged and
may inspect Calculator attributes internally; do not generalize this
scope to arbitrary applications or sensitive UI. The six general
UI and element-wait capability gates remain closed until their
independent authority, privacy and observation prerequisites are proven.

On 2027-01-02 the exact RootHide commit 32fc6876 matched all six installed
Mach-O binaries (157 sections). V1 found Calculator 7 (217.7 ms), but V2
returned output_limit for 7/8/0 (86-93 ms). Cold refusal, invalid selector,
missing capability and Clock context refusal were correct. Root cause:
V1 accounts for at least 32 KiB of snapshot wire estimate before selecting
a row, against V2's 2 KiB reply budget. The adapter now uses a fixed
512 KiB internal-only snapshot budget that inherits the original stop and
absolute deadline, cannot capture a response and never changes the typed
publication quota. Internal overflow is a refusal, not an affirmative match.
The general UI gates and coordinate proof are unchanged.

Device retest: on the exact new package, exercise the explicit operation
once with an unprepared lane (refusal), then after the authorized existing
V1 setup, open Calculator and check 7 and 8; reject other labels and
foreground targets. No additional IPA or App Group is needed. Do not
claim V2 native or production UI pass before the retest.

## Shared foreground Accessibility provider candidate (2027-01-02)

The native Root and TrollStore registrations share a dynamic target provider.
The original raw V1 serializer and legacy tasks remain unchanged. The new
provider uses the existing AXRuntime numeric read ABI, an already-loaded
library, and verifies the runtime trait symbols against the encoding
documented in [idb's extracted AXRuntime traits](https://github.com/meta/idb/blob/main/PrivateHeaders/AXRuntime/AXTraits.h).
It never enables accessibility, overrides the requesting-client identity,
or treats a missing secure trait symbol as authorization. Secure, editable,
keyboard, search/web, mixed-role and unknown traits are excluded before
geometry or text attributes; no native value/selected text is read. Label
and identifier are only compared internally for explicit selectors; snapshot
and query outputs contain public role, bounds and completeness, not raw text,
native object tokens, or hidden-node counts. Missing/partial evidence is
unknown, never an affirmative disappearance.

Native foreground-process scope binds the explicit target and run to the
observed app state/PID birth, live foreground, lock state, display generation
and exact license policy. It does not claim an independently identified scene
or physical coordinate mapping. Required trait/runtime proof may be missing
on an actual device and must cause refusal. No implicit V1 preparation is
performed. Registration and API availability do not establish physical
qualification.

Canonical call shapes (declare each operation and runtime.capabilities,
app.frontmost and app.state in the manifest, and exact approved apps in
uiTargets, e.g. ["com.apple.calculator","com.apple.mobiletimer"]):

- device.ui.snapshot(bundleId)
- device.ui.find(bundleId, {role:"button",text:"7",match:"exact"})
- device.ui.at(bundleId, {x:20,y:20,space:"ui-points"})
- device.wait.element(bundleId, selector, {timeoutMs:3000,intervalMs:100})
- device.wait.elementGone(bundleId, selector, {timeoutMs:3000,intervalMs:100})
- device.ui.tap(bundleId, selector) uses the same service and a guarded
  existing InputBroker driver; requires separately verified scene, native
  hit on the exact element, input mapping, driver generation, and touch.tap
  permission. The foreground-process registrations intentionally do not
  advertise tap until those proofs exist. No ratio conversion/fallback.

The common C++ and JavaScript fixture changes target without changing native
code and covers the six dispatcher paths, including controlled broker
effects and refusal. The real-device acceptance remains Calculator and
Clock on the same DEB, not a test-host IPA. A passing fixture or CI does not
establish device qualification. This source batch does not yet meet that
physical acceptance or make a general tap available.

For a two-target test script, the same manifest can declare the following
scope and optional capabilities, allowing the script to report an unavailable
tap without falling back to a coordinate tap:

    "uiTargets": ["com.apple.calculator", "com.apple.mobiletimer"],
    "uiPublicKeypadTargets": ["com.apple.calculator"],
    "requiredCapabilities": ["runtime.info", "runtime.capabilities", "app.frontmost", "app.state"],
    "optionalCapabilities": ["ui.snapshot", "ui.find", "ui.at", "ui.tap", "wait.element", "wait.elementGone", "touch.tap"]

The same script may switch the target and selector:

    var target = "com.apple.calculator";
    var selector = {role:"button", text:"8", match:"exact"};
    var c = device.runtime.capabilities();
    console.log(JSON.stringify(c.value.features["ui.find"]));
    if (device.ui && device.ui.find) {
        console.log(JSON.stringify(device.ui.snapshot(target)));
        console.log(JSON.stringify(device.ui.find(target, selector)));
        console.log(JSON.stringify(device.wait.element(target, selector, {timeoutMs:3000,intervalMs:100})));
    }

Changing target to com.apple.mobiletimer and the selector to its visible
control (e.g. the current localized Start button) requires no binary change.
App foreground must be separately established. A missing runtime trait
proof, current foreground, or mapping is reported as unavailable; no
unapproved activation or fallback is implemented.

## RootHide live evidence and classifier correction (2027-01-02)

On af315f74, exact 6 binaries / 157 sections matched. Both stock apps returned
native AX root code 0, but the five read/wait methods returned zero public rows
and unknown/timeout. Existing V1 exact selector comparison on the same device
observed Calculator 8 with traits 0x200000031 (button, playsSound, keyboardKey,
scrollable) and point bounds (115,338,85,85); Clock Stopwatch with 0x210000001
(button, tabButton, scrollable) and bounds (209,688,100,48). Both fit 414x736.
The earlier classifier omitted scrollable/tabButton, and rejected keyboardKey.
These are concrete observations, not inferred coordinates or a physical tap proof.

Only individually runtime-verified scrollable/tabButton modifiers are admitted.
Keyboard traits remain private by default. A script can explicitly declare an
exact subset of uiTargets in uiPublicKeypadTargets for public app keypads. The
native provider then requires the verified button+keyboardKey+playsSound+
scrollable profile with no additional traits, plus root and element PID matching
the already verified foreground app. Missing PID/symbol, any extra/secure/editing
trait or lost proof leaves the key private. Keypad labels are compared only for
explicit exact label selectors, with no identifiers, values or raw text returned.
The field is generic (no native app, digit, or label exceptions). It is not
permission to inspect a system keyboard or input fields, and does not authorize
a tap. Applications without this opt-in continue to deny keyboard keys.

No physical coordinate conversion was added. Bounds still must pass exact UI
point checks. The non-atomic foreground-process read uses its existing bounded
5-second call window with live rejoin; the 1-second scene/effect freshness rule
is unchanged. Positive partial find can return observedCandidate with
ordinalVerified:false; exact match count/ordinal and effect remain unverified.
Partial absence remains unknown. The next device acceptance uses the same
manifest and selector API, with the explicit keypad subset and both real apps.


## Foreground AX streaming selector and wait (2027-01-02)

Physical RootHide 2c7cc22e matched 6 binaries and 157 sections. Calculator
reported 19 rows, button 8 at (115,338,85,85) and the same ui.at
candidate; find took 3487 ms. Clock reported 6 rows, Stopwatch at
(209,688,100,48), find 1513 ms, wait 1492 ms. Calculator wait expired
at 3 s and returned context_changed at 5 s; incomplete scope could not
prove disappearance in either app.

The foreground read-only provider now visits verified public geometry
and the corresponding selector descriptor in one traversal. For index
zero, a positive witness stops the suffix scan and publishes incomplete
evidence, no exact count or ordinal. No text or token is returned.
No early positive path exists for an effect or for a nonzero ordinal.
The independent live owner, public classifier before/after metadata, PID,
foreground, geometry and registration/license checks remain. Static ABI
discovery is performed at open; the pinned loaded framework and policy
are not rediscovered twice at every live check. Native stop/deadline
is rechecked before interpreting timed-out platform probes as context
changes. Existing budgets remain 5 s per read and the wait's absolute
deadline; no extra polling retries on context or authority loss.

wait.elementGone can only succeed on a verified complete public scope;
an early positive witness confirms it is still present, not gone.
AX foreground scope still cannot supply a verified scene/hit/input map,
so ui.tap remains unavailable. Production absence and tap require
independent device proof; do not infer from coordinates or private rows.
Retest the same two stock apps and both wait durations on one DEB.

A unique ui.at candidate additionally probes the independent native AX hit,
rechecks exact same public role/bounds and live scope before and after the
hit, and reports hitVerified only if the returned element equals the retained
candidate. Unexpected elements are never read. Native hit uses the inherited
budget. This is read-only AX hit evidence, not physical input pixels, scene
authority or a tap. The same test can now measure hit proof on both stock apps.


## Native absence scope and input readiness (2027-01-02)

On physical RootHide 21870769 (six binaries, 157 sections), Calculator
find fell from 3487 to 1564 ms; Clock from 1513 to 1325 ms. Both returned
verified AX hit and both 3/5 second waits matched on the first probe.
Disappearance still timed out because the public scope was incomplete.

Foreground native enumeration now distinguishes a conclusively classified
secure/private row (outside the public-control selector domain) from an
unknown or stale classification. Only a complete native list with no
uncertain exclusions, invalid public bounds, truncation or unknown selector
metadata can prove absence. Explicit keypad consent with missing PID/trait
proof is uncertainty. Nothing reads or publishes private metadata or
counts. This is the enumerated public-control scope, not the UIKit tree.

The existing Root/TrollStore numeric injectors declare their actual raster
source, fixed UIKit render pixels. A read-only ui.at following verified AX hit
now checks the current registered driver extent, both live UIKit point-space
transforms and exact UIKit scale, plus unchanged native screen and driver
generation. It reports inputRasterObserved and inputPointExact, never a
physical mapping or touch dispatch. The 6s Plus 414x736 points ×3 is
1242x2208 injector pixels, distinct from 1080x1920 physical pixels.

On Root only it can separately inspect the existing foreground app scene
using FrontBoard's scene manager and base scene identifier, exact live
PID, validity, active settings, full main-display frame and orientation.
The checks are ABI-aware and bracketed; a missing getter or disagreement
stays unverified. It publishes only sceneObserved. Reference for the
runtime API shape: https://github.com/xybp888/iOS-Header/blob/master/13.0/PrivateFrameworks/FrontBoard.framework/FBScene.h
and https://github.com/theos/headers/blob/master/SpringBoard/SBApplication.h .
Neither is device evidence.

The tap gate stays closed until the actual scene and input witness are
qualified and bound to the same full public selector proof at dispatch.
No global AX activation, legacy RAW fallback, touch lease, or scene creation
is added. Retest on the existing Calculator and Clock; check the two
input flags and sceneObserved, then use an actual visible transition for
wait.elementGone rather than treating an incomplete observation as absence.
Before asserting complete public scope, the provider reclassifies previously
excluded tokens and compares a second native element-list sample for exact
membership/order without reading any private attribute. Changed or missing
evidence cannot satisfy disappearance.

## AX coverage and pinned scene candidate (2027-01-02)

Physical RootHide 30b870bb, exact six binaries / 157 normalized Mach-O
sections: Calculator 19 public rows, 822 ms find, 1180 ms AX hit, 776 ms
wait; Clock six rows, 1075 ms find, 857 ms hit, 1013 ms wait.
Both reported inputRasterObserved and inputPointExact true, but
sceneObserved false. A real Clock Timer Start -> Pause transition was
independently visible; wait.elementGone still timed out with unknown
public scope. Its Timer was cancelled and restored to the original
15-minute idle selection. This is after-transition absence, not a poll
that observed the transition in flight.

A recognized trait mask with no admitted role is now explicitly outside
the supported public-role domain, without metadata access. Mixed roles,
unknown bits, absent traits or unverified keypad ownership remain
unknown. A public row wholly outside the displayed positive-area region
may be excluded only after a second unchanged public geometry and
classification read; partial overlap and malformed geometry remain
inconclusive. A second exact membership observation is still required.
Explicit AXError.noValue (-25212) with no returned object is known empty
only for the public selector field, bracketed by fresh classification.
Other AX errors, unsupported and unexpected types remain unknown.
Source: https://developer.apple.com/documentation/applicationservices/1462085-axuielementcopyattributevalue
and https://developer.apple.com/documentation/applicationservices/axerror/novalue .
No raw AX value, private metadata, token, count or native trait mask is
published. coverageReasons gives fixed reason codes and
selectorFieldsKnown identifies whether returned public selector fields
were determinate. A positive witness still cannot prove absence.

Root scene observation accepts the existing SBApplication.mainScene route
as well as the existing base ID/manager route, requiring available paths
to agree, exact identifier, client PID, active settings, orientation,
main display and frame. Unsigned Objective-C integers are type checked.
The display may be supplied by scene.display or settings.displayConfiguration,
but any available conflicting value refuses the proof. The fixed
sceneStage code reports which check was reached; it is not a scene ID.
References for the runtime shape:
https://github.com/opa334/theos_headers/blob/master/SpringBoard/SBApplication.h
and https://github.com/xybp888/iOS-Header/blob/master/13.0/PrivateFrameworks/FrontBoard.framework/FBScene.h .
These are not physical qualification.

The Root-only candidate effect adapter now constructs the existing local
touch broker driver with the caller stop, separately pins the actual
foreground scene object and native identity, and recomputes the exact
raster and driver/owner evidence. The process AX snapshot is not relabelled
as a scene. The core permits that process scope only with an independent
pinned-scene binding and a complete public selector result; it rechecks
the selector on the same public token, exact scene, current AX hit and
mapping before lease and DOWN, with the existing 1 s effect freshness
ceiling. An integer point inside a fractional-center bounds is selected
before exact hit and mapping. Exact UP cleanup remains ownership-bound.
Production UITap remains closed until physical qualification of the
scene and complete public observation; TrollStore scene effects remain
unsupported. No new IPA or secondary broker is involved.
