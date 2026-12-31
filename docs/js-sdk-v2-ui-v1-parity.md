# SDK v2 UI parity with V1 - backend reuse checkpoint

Candidate baseline: 3aaf37ae (RootHide + TestHost physical own-app PASS 44/44).
This is a migration checkpoint, not a claim of production cross-app UI support.

## Existing production routes

| V1 JavaScript | Native task | Root entry | TrollStore entry | Shared backend |
|---|---:|---|---|---|
| uiTreeCapability | 77 | TLinkautoJSRuntime.mm / Task.xm | streamd/POCSocketServer.mm | TLinkAXCapabilitySnapshot |
| uiTree | 78 | same | same | TLinkAXCopySnapshot |
| uiFind | 79 | same | same | TLinkAXFindElement |
| uiAt | 80 | same | same | TLinkAXElementAtPoint |
| tapElement | 81 | same | same | find + runtime-specific touch dispatch |
| waitForElement | 79 repeated | TLinkSmartWaitPrelude.h | same shared prelude | selector query |
| waitUntilElementGone | 79 repeated | TLinkSmartWaitPrelude.h | same shared prelude | complete selector query |

Root pccontrol, the Root tlinkautod daemon and TrollStore streamd already compile shared/TLinkAccessibilityTree.mm. The Root remote route also enters tlinkauto-binary/SocketServer.mm; it must stay independent from the native SDK lane. No new AX
traversal engine is needed for parity. The legacy entry points use a JSON/base64
wire round trip. The new v2 adapters must join the typed result at the direct
native boundary, rather than forwarding a raw task.

## What can be reused directly, and what cannot

- Reuse the existing AX symbol table, AX admission, query window, selector plan,
  output budget and completion checks. The legacy selector supports role, text
  (label/value), identifier, contains/exact/prefix, case and index. The v2 query
  plan should not silently coerce or broaden those arguments.
- Native initialization is not a read-only query: TLinkAXPrepare changes AX
  automation and client identity. V1 callability is not evidence of current
  read-only authorization. Do not call it from the v2 capability query or fall
  back through tasks 77â€“81.
- TLinkAXSerializeElement obtains label, value and identifier before any
  public/secure classification. Filtering the results afterwards cannot undo
  that access. A safe typed read requires verified authorization for the
  specific app/scene and classification before protected metadata is read.
- The Root and TrollStore foreground context paths are not interchangeable.
  Use their existing verified owner-bound app observation where appropriate;
  heuristic foreground guesses and stale cache entries are not authority.
- Legacy tap derives a point using the screen scale. Do not reuse that
  conversion blindly: on the tested Plus device native and touch/render
  raster dimensions differ. Reuse the typed v2 touch port only after a live
  hit and mapping are independently established.
- A partial/truncated result never proves absence. A stop, deadline, owner
  change or context change cannot be converted to an empty successful query.

## Implemented in this checkpoint

TLinkAXExistingReadLane.h extracts V1 read symbol resolution into one callable
used by the existing V1 native backend in both builds. Existing V1 activation
and dispatch ordering are unchanged. TLinkAXInspectExistingReadLane reports
only availability of the already-loaded library (RTLD_NOLOAD), current self-signed Boolean entitlement declarations, and required
symbols without loading AX, changing client identity, enabling automation,
querying an app or reading UI data. It deliberately reports authorization and
privacy classification as unverified. Its fixed boolean projection is available under the existing
runtime.capabilities().value.features["ui.snapshot"].readiness.legacyReadLane
contract. Root pccontrol and TrollStore streamd explicitly enable the
same-image strong reference; helper and standalone consumers compile without
any probe symbol reference and report probeAvailable=false. It is diagnostic
evidence only; self-signed claims are not effective access grants.
No production UI gates are opened.

This separates reusable backend code from legacy activation and is the first
direct code change towards reuse. It does not satisfy the missing provider
authority/privacy proofs. The portable existing AX symbol test now checks that
an absent handle performs zero lookups and missing required symbols are not
reported available. Historical V1 source assertions remain exact after applying
the explicitly listed inverse for the new delta.

## Selector compatibility adapter

TLinkJSUISelectorCompatCore.h and TLinkJSUISelectorCompatBindings.h provide
the common strict V2 query path over the existing public snapshot. They reuse
V1's TLinkAXSelectorPlan (Foundation Unicode case folding, contains/exact/prefix)
without any new native AX query. Inputs are bounded canonical role/text/identifier,
visibility/clickability and zero-based index. Named fields must be explicitly
approved native descriptors with the same owner, process, scene, privacy and
authority epochs and exact token from the snapshot. Unknown fields or a partial
snapshot may establish positive existence, never absence or an exact occurrence
ordinal. Output exports only bounded role/geometry and the observation state;
it never echoes text/value/identifier, provider identity or tokens. The native
wait probe derives presence/absence from the same results; pure matching uses
two full owner/scene joins and per-field stop/clock checks (no live discovery
per sanitized row); eventual polling uses
the existing absolute-deadline wait engine, not a new polling implementation.

The provider-independent adapter is compiled by the shared Apple SDK; it does
not install a cross-app provider or open a capability. The existing UI readiness
core and Foundation/JSCore fixture now exercise it, without an extra CI job.

## Opt-in registered-control adapter

The existing own-app entry point now uses the same typed selector parser and
V1 Foundation comparator for actual app-reviewed public button/label constants.
The app explicitly declares names for its approved registered views. Selector
find and one-shot presence/absence queries use the existing sealed capture,
shared query quota, final authority/privacy/context rejoin and bounded output.
No UIKit text/value scraping, no global AX activation and no user data or
identifier is serialized. TestHost runs the typed overload inside its existing
local panel; no additional fixture target is needed. This is an actual
participating-app read route; ordinary Root/TrollStore production bundle gates
remain closed pending a platform-authorized cross-app provider.

The shared production wait composer now supports conditional typed
element/elementGone polling using the same absolute clock, inherited deadline,
stop checks and existing wait result schema. It only installs a callable when
the exact ui.find and wait capability gates are open and the private native
probe exists; it additionally checks explicit manifest declarations and
authorization before the first probe. An unknown sample cannot satisfy either
wait; disappearance requires a native complete-scope absence. No current
shipping host supplies that private probe, so there is no new production
capability claim. The fixture exercises this composer without enabling a gate.

## Native read-only broker transport

The new provider transport is separate from the old helper RPC and RAW task
protocol. Its binary v1 frame is bounded to 8192 bytes; only snapshot, typed
find, geometry-at and presence/absence are accepted. It has no executable
script, raw task number, path, arbitrary metadata read, tap or clipboard
route. Replies carry only public geometry, explicit coverage and observation
state. A partial or unknown result cannot become a definite absence.

A one-shot Lease pins the exact caller-owned context, current app process,
scene and privacy/authority epochs, a separately approved peer, local channel
identity and deadline; all are rejoined before request, before app handling
and before accepting a reply. The Darwin adapter owns a connected Unix stream,
requires the kernel peer audit token plus PID/credentials, and refuses
unsupported or changing evidence. Kernel peer identity is not an app code
signing policy, consent, or a proven effective entitlement. A client also
requires the peer PID to agree with its native target context. The app-side
responder uses the same public-control registry and native selector kernel as
the embedded SDK, not a new traverser. TestHost invokes that responder within
its existing explicit local action, with a same-process peer-token probe
that reports verified/unsupported/unverified independently. No listener, shared socket path, new
entitlement, background activity or shipping provider registration is added.

Apple documents App Groups as one platform-supported IPC option for cooperating
apps: https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.application-groups .
The Darwin peer-token socket option is declared in XNU sys/un.h:
https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/un.h .
The Root and TrollStore runtime images still need a real, separately authorized
connected-app transport and live app identity policy. A UID or bundle string
alone is not sufficient, especially on a modified OS. A local socketpair is
only transport evidence, not cross-process app consent or OS authorization.

The existing Apple runtime checker also exercises the native Unix exchange when
kernel peer tokens are available and explicitly records unsupported otherwise.
The portable broker test proves actual scoped-app dispatch, bounded byte
framing, nonce/caller/peer/scene/stop faults and zero private reads. No new
macOS job is needed. The production capability count stays 60/68.

## Next adapter batch (one build, no additional standalone UI fixture required)

1. Establish authorized, read-only observation on a user-approved controlled
   app without changing system accessibility/client identity. Establish
   independent classification for the exact native element before metadata.
   A supported platform-approved observation route may differ between Root
   and TrollStore; unsupported remains explicit where the proof is missing.
2. Route snapshot/find/at into existing AX read and selector kernels using typed
   owner/scene/budget evidence; expose only approved metadata. Compose bounded
   element waits from the same query rather than another backend.
3. Run V1 and v2 against the same controlled app and selector set when both
   paths are authorized, comparing match identity, no-match completeness,
   latency and portrait/landscape behavior. Use existing TestHost and device;
   do not build another fixture IPA just for this comparison.
4. Keep effectful ui.tap separate until exact live-hit and mapping are proven.

Production open count remains 60/68. Own-app physical evidence remains separate
from cross-app parity. Neither V1 implementation presence nor this refactor
alone qualifies v2 production accessibility.
