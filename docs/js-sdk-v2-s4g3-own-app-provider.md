# Opt-in UI read SDK for an application you build (S4g3)

**What works:** a participating UIKit app may explicitly lend a read-only view of a small set of its own public controls to a trusted, bundled JavaScript consumer, synchronously, inside its process. The ordinary TLinkTestHost integrates this public entry point; it does not have a private copy. The source kit does not need a PTIOS daemon, jailbreak, entitlement, network connection, or global Accessibility activation.

**What does not work:** ordinary PTIOS Native/Helper script bundles still cannot query arbitrary foreground applications. Installing this kit, IPA or DEB does not register an app with SpringBoard, streamd or the JS runner. There is no shipping cross-process registration or implicit fallback. This is not a new available capability in the production `device.ui` / `device.wait` registry. A button can be located as a geometry candidate; no hit test, tap, input synthesis, clipboard or storage mutation is provided.

## Adopt from source

Build the **PTIOS-OwnAppUI-SDK** source ZIP locally (command below) and extract it retaining the directory tree. No source archive is automatically uploaded. See the included repository LICENSE. Add the extracted root to Header Search Paths. In a normal application target, add UIKit, Foundation and JavaScriptCore; compile the consumer as Objective-C++ (.mm) with ARC, Objective-C ARC exception cleanup, C++ exceptions and C++14 or later. The API requires iOS 13+. No library binary or code-signing step is supplied by this source kit.

From a user-initiated action on the main thread, supply the exact foreground owning controller, concrete app-owned views, your fixed bundle ID, an independent native consent source, and a native public-data classifier. Keep real consent and privacy policy in native app code, not JS. A role or a view subclass alone does not make a view public. Never approve arbitrary inputs, all labels, or an entire hierarchy. The list below intentionally allows exactly one previously reviewed public button.

```objc
#include "shared/jsruntime/TLinkJSOwnAppUIKit.h"
// In a .mm view-controller method. self.reviewedPublicButton is a UIButton.
// self.userApprovedThisRead is an app-owned, revocable opt-in for this action.
using namespace TLinkJSSDK::OwnAppUIKit;
UIButton *button = self.reviewedPublicButton;
bool ok = withPublicControls(@"com.example.MyApp", self, @[button], true,
    ^BOOL{ return self.userApprovedThisRead; },
    ^BOOL(UIView *view){ return view == button; },
    monotonicMs() + 1500,
    [](JSContext *js, JSValue *ownApp) -> bool {
        JSValue *inspect = [js evaluateScript:
            @"(function(a){const r=a.ui.find('button'); return r.ok && r.value.state==='candidate';})"];
        JSValue *result = [inspect callWithArguments:@[ownApp]];
        return !js.exception && result.toBool;
    });
// ok is true only if consumer succeeded and final scope recheck passed.
```

Use **bundled, trusted and bounded code**. There is no JS source loader, timer pump, network or watchdog for arbitrary application scripts. An infinite loop in an app's own script would block its main thread. This is not an isolation sandbox for hostile code. For a native controller, only access the result after the top-level function returns true. Do not deliver an intermediate result to another caller before then.

## Exact contract

- `ownApp.ui.snapshot()` returns fresh public rows; `ownApp.ui.find('button')` returns candidates by role; `ownApp.ui.at(x,y)` uses finite local **window points**. Overlap can be ambiguous. These are not screenshot/touch pixels or evidence that an element receives input. Results contain role and bounds only, never labels, text, values or native identifiers.
- The typed selector overload supports role, text, identifier, match mode, case, visibility and index. The optional `publicNames` array supplies fixed app-reviewed label and/or identifier constants, one dictionary per reviewed view. Omitted fields and partial scope cannot establish absence or a precise ordinal. No clickable proof is inferred and no label or identifier is exported.
- `ownApp.observe.element(role)` and `ownApp.observe.elementGone(role)` also accept the same typed selector object and take **one fresh sample each**. They do **not** poll or implement production `wait.element` or `wait.elementGone`. Empty/partial is unknown, not gone. “Absent” applies only to the explicitly complete registered public scope; it does not mean the role is absent from the app or screen.
- The facade recognizes role names element, button, link, image, heading, adjustable, search_field and text; this UIKit adapter registers only reviewed UIButton and UILabel objects (button/text). Supply false for `completeRegisteredScope` if completeness even for this exact registered set cannot be asserted.
- Limit: eight reviewed controls, sixteen attempted reads per scope, 64 KiB per reply and a maximum five-second absolute deadline. Refuses background/key loss, unavailable protected data, undecidable privacy, text-input ancestry, detached, rotated/drifting, transformed or partially clipped layout. Hidden reviewed controls contribute no row. Scope is not a system unlock or occlusion certificate. No view-tree enumeration. Owner/endpoint/identity/authorization/time checks are repeated before publishing the output.
- No authority survives return, consent revocation or observed foreground/key loss; retained JS closures cannot read again. Normal failure is a nonretryable typed error or false at admission. There is no automatic replay.

## Read the registered controls through UIKit Accessibility

For a participating app, pass `nil, ControlSource::Accessibility` after the consumer in the `withPublicControls` example above. An app that declares reviewed names passes its `publicNames` array in place of `nil`. The native `respondPublicControls` broker responder accepts the same two arguments after its `request`. The source is selected by the native app for the whole observation.

In this mode `ui.snapshot()`, `ui.find()`, `ui.at()` and the two one-shot `observe` methods use the exact registered controls' local UIKit Accessibility exposure, traits and frames. Each accepted frame is converted from screen coordinates to window points and must fit the reviewed view. A non-element or a control hidden by an ancestor contributes no row. An exposed control with an unsupported role or unusable frame makes the read fail. A complete result describes only the reviewed set. A point match is a geometry candidate. Text selectors use app-declared constants and an unread AX value remains unknown.

Stock Calculator and Clock do not call these app-side entry points. The ordinary PTIOS script runner still needs an OS-authorized provider bound to the foreground app and run before it can return their AX rows.

## Verify the candidate

`python scripts/package_own_app_ui_sdk.py --output PTIOS-OwnAppUI-SDK.zip --expected-sha FULL_HEAD_SHA` packages exact allowlisted Git blobs, includes a per-file SHA-256 manifest and refuses to overwrite an existing output. For a local **uncommitted preview only**, replace `--expected-sha ...` with `--working-tree`. Neither mode installs the kit. CI validates the JS factory, portable owner/admission fixtures, Apple Foundation/JSCore dispatch fixture and iOS/iOS Simulator SDK syntax of a standalone consumer; observe results for the exact candidate. Apple SDK syntax checks are not device tests.

The manual iPhone retest for a new IPA: use the ordinary TestHost UI readiness panel in portrait and landscape; verify **embedded_js_reads=1** along with all earlier checks in both. The prior 13/13 per orientation observations did not include this new consumer. Do not infer device or cross-app qualification from the package, a simulated runtime, an earlier candidate or an empty screen.

## Native read-only broker adapter

An app integrator can call the new native responder in TLinkJSUIBrokerUIKit.h
from an explicitly authorized main-thread action. It accepts only the typed
wire request object and the exact registered controls under the same native
consent/classifier. It never reads arbitrary UIKit attributes. The Apple
socket adapter in TLinkJSUIBrokerDarwin.h adopts an already-connected Unix
stream and obtains kernel peer evidence; its companion UIBrokerIO implements
one bounded request/reply per approved native lease. Neither component automatically starts a listener or acquires privileges. The caller must establish actual app/peer
identity and policy independently, use the same continuous monotonic clock
for the transport lease, clip local UIKit work to the remaining deadline,
and supply a live approval/scene/privacy observer. Do not block UIKit main
while waiting for transport; dispatch the already authorized typed request
to the app main thread and return only the verified result. The native
mainThreadHandler wrapper provides that worker-to-main handoff without pumping
the run loop. It retires queued work on cancellation/deadline and discards a
result from an already-admitted read if the worker stopped.

The local TestHost panel now calls this native responder in addition to the
embedded JavaScript consumer; embedded_js_reads=1 and native_broker_reads=1 report them separately. The
local_peer_token status reports a same-process socketpair diagnostic only;
it may remain unsupported and never grants cross-process permission. The source
kit contains the transport headers for opt-in host integrations. It does not
ship an App Group entitlement, automatically start a listener, register a
daemon, or provide a Root/TrollStore socket path. Ordinary-script capability
gates remain closed.

### Explicit App Group rendezvous

For **two apps you build and provision**, the native integration can resolve its
registered App Group via `GroupAddress::forAppGroup`, supply a unique
`u-` plus sixteen lower-case hexadecimal digits native-generated leaf, then
call `bindGroupListener` on the host. It returns a sealed move-owned listener
only after native AF_UNIX bind/listen succeeds; an arbitrary descriptor cannot
be supplied to the server. The client receives the exact name from
an independently authenticated native pairing/session mechanism, not a script.
The App Group requirement is documented by [Apple](https://developer.apple.com/documentation/BundleResources/Entitlements/com.apple.security.application-groups);
Foundation resolves [the entitled container](https://developer.apple.com/documentation/foundation/filemanager/containerurl%28forsecurityapplicationgroupidentifier%3A%29?language=objc).
The adapter refuses nil/invalid groups, invalid leaf names, inaccessible or
non-directory paths, overflowing Unix addresses, and existing socket names.
It never invents an entitlement, uses a public listener, or substitutes another
path. The endpoint owner supplies a fresh non-reused name and retires the name
in its controlled group directory; transport never unlinks a possibly replaced
path or retries a failed bind. Do not reuse the legacy VPN group.

On worker threads, `connectApproved` and `acceptApproved` require an exact
`Peer` obtained independently from the trusted pairing policy, the same absolute
continuous deadline (at most five seconds), and a monotonic stop callback.
They compare all kernel fields before returning a channel. Acceptance consumes
the listener even on denial; there is no second connection on that approval.
An address or group membership alone is not identity, consent, code-signing
proof, or a live scene. Use `queryGroup` and `serveGroup` as the integrated native entry points; they
perform the preflight, rejoin the live run/context while connecting and accepting,
then call `openChannelLease` and the typed exchange under the same continuous
absolute deadline. The authenticated response is checked while both peers
remain connected. A fixed nonce-bound close receipt and EOF retire the
connection without re-sampling a normally disconnected peer; only the fixed
receipt is accepted after the last live-peer check, never more UI data.
Both sides still enforce their independent native context and deadline.
They refuse UIKit main-thread invocation on iOS.
`mainThreadHandler` schedules only the already-authorized read. No credentials, endpoint names or tokens
are returned to JS or logged.

CI includes a distinct launched-process native Darwin fixture using an owned
temporary directory and a private inherited pipe for independently observed
peer identities; it exercises real connect/accept, correct-peer query, wrong
audit-token refusal without provider reads, cancellation, occupied-path
refusal and exact cleanup. This is macOS transport evidence, not signed iOS
app-group enrollment. On iOS, an actual provisioned pair is still required;
the current TestHost and PTIOS release targets do not share a verified UI
App Group. No production gate is opened by the transport alone.

## Boundary before product scripts can query target apps

A separate caller-bound broker must establish an authenticated OS peer, bind real app/process incarnation and active scene to the approved run, support one-time registration and revocation on background/disconnect/cancel/deadline, bound requests and replies, and recheck consent, scene and privacy at both ends before publishing. An external bundle ID/PID, path, self-asserted proof, legacy TCP ACK or screenshot alone is not authorization. Timed waits need a deadline-aware, nonblocking owner-bound observer outside the UIKit main thread. UI tap additionally needs independent live mapping, target/hit validation and the input broker. Until that implementation has independent denial and device evidence, production routes remain closed.
