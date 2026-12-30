# S4g2 - real, local own-app UIKit provider in standalone TestHost

This tranche adds a concrete **in-process own-app provider** for manual lab
observation. It is not a new SDK v2 public API or cross-app AX service. The
production Root native/helper and TrollStore registry is still 60 wired / 68
entries, with UI IDs 60-63 and 75-76, clipboard metadata and storage deletion
all fail-closed. No production package, legacy AX, transport, input or privilege
policy is changed.

## Runtime path and evidence boundary

The existing standalone com.tlinkauto.testhost app has an explicit
**UI readiness (local lab)** entry after the Controls list. It presents an
isolated full-screen panel. No provider runs on app launch, panel presentation,
or automatically on scene activation. The operator must press **Run local UI
checks**. The panel constructs local session/run identities, generation and
a process-lifetime nonce, binds the exact own active key window and foreground
scene, and requires application foreground-active state and protected-data
availability. These are conservative local observations, not a proof of
system-wide screen unlock, OS process birth, remote peer trust or authorization
to inspect another app.

test-host/THUIReadinessPanel.mm registers only the app's explicitly created
own test views with TLinkJSUILocalHostCore.h. UILocalHost::Registry creates
a non-reused native endpoint/token, seals the bounded registered set, and
provides the actual UIReady::Endpoint callbacks. Current main-thread,
owner/session/run, scene/geometry, authority/privacy/observation epochs are
rejoined before and after each callback. A one-use public classification is
revalidated at the exact metadata boundary. Closure is irreversible; weak
endpoint captures cannot retain a dead provider. Only declared public controls
supply finite numeric own-window UI-point geometry and allowlisted roles.
Secure/private/unknown fixtures never reach the metadata reader; no free-form
text, value, identifier, contents or general tree traversal is performed.
The input field is secure, controlled, noninteractive and never read.

Completeness means **only the registered visible owned fixture scope**. It
never means the entire app/window/scene/AX tree. Local fixture hide/show changes
own views, retires the preceding run and creates a fresh observation generation.
Lifecycle/layout drift revokes rather than silently recycling stale snapshots.
All local phases share one absolute monotonic five-second parent ceiling;
there is no retry and no successful report after expiry.
The actual shared capture, find, at, waitElement and proveTap functions are
exercised, without registering a JS host or shipping provider. ui.at is a
geometric candidate, not a hit. The tap admission lacks trusted independent
input mapping, live licensed input and input broker; no tap is dispatched.

## Manual UI checklist (requires actual standalone TestHost)

1. Build and independently review the matching clean source SHA artifact using
   the existing standalone TestHost workflow or the commands below. Do not
   automatically install or launch.
2. On a controlled lab iPhone or simulator under operator control, open
   TestHost, select Controls and scroll to **UI readiness (local lab)**.
3. Open the panel. It should say Not run. Press **Run local UI checks** once.
   The app's own public button/label and three excluded fixture views are the
   test surface. No other app, clipboard or injected input is accessed.
4. The local report should show PASS only if all checks succeed:
   complete scoped snapshot, one role match, one geometric point candidate,
   present; hidden button absent only in complete scope, old observation
   refused, reappearance observed; partial mixed scope, absence unknown,
   protected metadata reader never invoked, tap refused and no input effect.
   Any unproven context/geometry or exception must remain NOT QUALIFIED.
5. Close. A new run requires explicit invocation. Repeat in another supported
   orientation and after lifecycle loss/reset only as a fresh run. Record
   candidate SHA, device/OS/fixture and local result independently if qualifying.
   No API or full device qualification is inferred from this local screen.

## Verify actual source and package path

Portable official runner:

    node scripts/check-testhost-qualification.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native

Apple actual Foundation/JavaScriptCore runtime fixtures:

    node scripts/check-js-sdk-runtime.mjs --require-apple --require-native

They exercise the real registry seam with a controlled Foundation provider and
the shared production closed-gate binding before/after the positive local
lifecycle. This is not actual UIKit execution. Apple syntax checking of both
standalone UIKit sources/SDK targets is called by the official TestHost
checker and by the normal Root/TrollStore Apple SDK validation, so the
existing production workflows can detect UIKit compilation failures without
building or distributing TestHost. It can also be run separately:

    python3 scripts/build_tlink_testhost.py --sdk iphoneos --syntax-only
    python3 scripts/build_tlink_testhost.py --sdk iphonesimulator --syntax-only

These commands compile-check both app TUs with the exact normal builder compiler
flags. They never link/package/sign/install or run the app. Actual default
standalone device/simulator package construction still uses:

    python3 scripts/build_tlink_testhost.py --sdk iphoneos
    python3 scripts/build_tlink_testhost.py --sdk iphonesimulator

The same panel source is linked into the existing TestHost, not any production
Root/TrollStore/control package and not the separate settings candidate.
Review the generated IPA/ZIP and manifest with scripts/review_tlink_testhost.py;
Q2 package and physical Q3 are separate.

## Production activation gap

A real local self-observation provider is now in app source; local context
cannot authenticate a Root daemon, helper, streamd, TrollStore host, remote
client, external app or arbitrary target. Those paths would need a separately
designed caller-bound app registration/revocation protocol with independent
native target/scene/authorization proofs, not an unauthenticated listener,
global AX setting/proxy, private API fallback or raw task tunnel. Runtime must
still enforce exact manifest, license, owner, parent deadline and complete-scope
semantics for every live operation. Actual touch requires distinct verified
live hit, explicit coordinate projection/driver generation and one-attempt
authorized input effect, with independent physical evidence. Existing typed
frame/render geometry alone cannot supply that proof.

No shipping callable opens here. Clipboard metadata and storage removal retain
their previous specific authority/atomicity blockers. Offline preflight binds
local registry, panel implementation/interface, TestHost entry, scene manifest
and builder to the exact candidate Git tree (226 source blobs overall).
