# S4g/P6 - remaining SDK v2 provider readiness, fail closed

Base `8fc0ef1`, after physical RootHide Observe smoke of the six previous APIs.
The registry remains **68 entries / 60 implementation-wired / 8 registry-only**.
This is a tested admission and typed-contract tranche, not eight product APIs,
not a change to any existing RAW/TCP/controller/task or privilege policy, and
not a device qualification. No canonical example is added for a closed API.

## Actual production gate

`TLinkJSDeferredReadinessCore.h` enumerates the exact eight closed IDs.
`TLinkJSDeferredReadinessBindings.h` builds their immutable `readiness`
metadata, including the specific prerequisite, required proofs and limits of
the controlled model. `TLinkJSSDKCapabilitiesWithTouch` evaluates this gate
before generic discovery; it returns `apiAvailable:false`,
`backendAvailable:false`, `authorized:false`, `qualification:not_run`,
`reason:provider_not_migrated`, `productionGateOpen:false`. No provider is
registered or probed, and no user entry or fallback can call these APIs.
The same behavior holds for Root native/helper and TrollStore native; declared
required capabilities refuse admission before JS, optional/undeclared
capabilities remain unavailable. The readiness dictionary is informational and
frozen; it is not a permission or a production registration mechanism.

## Read-only UI prerequisites (IDs 60–63, 75–76)

`TLinkJSUIReadinessCore.h` models the exact trusted session/run owner, authority/privacy epochs, explicit
foreground target/scene/process birth, provider and geometry/observation
generations, readiness, unlock, read-only/no-activation and privacy-classifier
proof. Provider enumeration is separated from classification and metadata
read. Only independently classified public rows may reach the bounded numeric
geometry/allowlisted-role read; unknown, private and secure rows do not expose
label, value, identifier, PID, input contents or arbitrary text, and are never
read and then redacted. Proof is tied to token and observation generation at
the actual metadata boundary; rejoin the current owner, foreground and geometry
before publication. The controlled model admits at most 128 rows, scans at most
512, and uses a 5s observation ceiling and 1s snapshot lifetime. No private
element ID, process identity, or count of excluded/scanned/rejected hidden
nodes is boxed; only admitted rows/count and partial/truncated flags.

`TLinkJSUIReadinessBindings.h` and the controlled Foundation/JavaScriptCore
fixture exercise the sanitized result and exact rejoin. The provider is a
synthetic ordinary-own-app source only; the fixture neither calls an actual
AX service nor installs an SDK host method. It cannot establish a production
foreground/permission grant.

| ID / operation | Tested prerequisite | Exact blocker for production activation |
|---|---|---|
| 60 `ui.snapshot` | Bounded sanitized immutable observation, classified before allowed attributes; partial/unknown flags | An actual already-authorized foreground/scene read-only provider with definite secure/private exclusion before any metadata and no global setting changes. |
| 61 `ui.find` | Deterministic role-only selector on the same owned observation; no free-form text | Same trusted snapshot, explicit selector contract and current binding. Text/identifier selectors are not admitted by this model. |
| 62 `ui.at` | Strict point/viewport and geometric candidate; multiple candidates are ambiguous | Trusted current snapshot and coordinate contract. Geometry intersection is not an independently verified hit. |
| 63 `ui.tap` | Separate readiness check of unique candidate, independently verified live hit, explicit current input mapping/driver generations joined twice, foreground/geometry and licensed input; no dispatch | Verified native hit and touch-space projection plus one-attempt authorized input adapter. No old AX-point multiplication/raw task fallback. |
| 75 `wait.element` | One bounded observation; affirmative match only, provider error is not miss | Actual trusted per-observation provider with absolute parent deadline/stop and selector semantics. |
| 76 `wait.elementGone` | Absence proof only for explicitly complete selector coverage; partial/unknown/error never becomes absence | Same real provider capable of proving complete safe selector scope, not just missing or redacted elements. |

The existing `shared/TLinkAccessibilityTree.mm` capability and observation
paths reach preparation that actively sets accessibility/automation flags and
overrides client identity. The old serializer accesses free-form label/value/
identifier before dependable secure classification; post-filtering cannot
reverse collection. Root tasks 77–81 and TrollStore legacy routes compare at
most inferred bundle/PID or use fallback process/frame observations; no scene,
birth, secure or independently verified hit proof. Do not reuse these paths,
probe capability by activating them, infer current app from process scans,
or silently fall back. Formal TestHost needs known public/secure/unknown nodes,
foreground/scene transitions, hit and geometry proofs, and independent
true appearance/disappearance, before any separate activation decision.

## ID110 `clipboard.metadata`

`TLinkJSClipboardReadinessCore.h` models an exact native owner/session/run/
generation, independently established active foreground app with an **owned
named board**, explicit user intent/metadata consent, and exact foreground,
permission and board epochs. Unknown, foreign, general-system, denied,
revoked or stale evidence cannot acquire anything; proof lasts at most 250ms.
A controlled Foundation fixture uses the existing C1 normalization and a
synthetic app-owned board, rechecks permission before/after metadata getters
and before/after boxing/serialization, and suppresses the entire result on
any revocation. Limit model is 1024 items and 64 types; only aggregate kinds/
counters can be considered, never raw identifiers, contents, images, paste,
post-write verification or cross-app board discovery. No actual system board
or production adapter is accessed.

Current C1b intentionally supplies no trusted native foreground access policy;
Root SpringBoard/daemon and TrollStore streamd identities do not prove user
consent for cross-app metadata. In particular Apple's public
[UIPasteboard](https://developer.apple.com/documentation/uikit/uipasteboard)
API and [clipboard privacy guidance](https://developer.apple.com/videos/play/wwdc2022/10096/)
do not establish a general daemon permission-preflight token. A future
explicitly authorized own-app named TestHost fixture can qualify that scope,
not the global system clipboard. Keep production gate closed pending an
independently established authorized context and actual device evidence.

## ID86 `storage.remove`

`TLinkJSStorageRemovalCore.h` models native-produced exclusive-create receipts
with exact owner/run/session/generation, object and parent/provider identity,
regular single-link descriptor stamp, mode 0600, bounded 32 opaque receipts
and 60s expiry. Only a trusted backend which independently guarantees an
**atomic expected-object compare-and-delete** may attempt an effect, with
stop/deadline/authority and generation guards. Receipts are one-use; foreign,
stale, expired, revoked, replaced or mismatched targets refuse. A verified
atomic removal is distinct from no-effect refusal and nonretryable uncertain
outcome. No path fallback, replay, quarantine-move or post-unlink validation
substitute. The adversarial C++ fixture's in-memory atomic provider preserves
replacement content and covers mismatch/revocation/uncertainty; it deletes no
filesystem data and is not a Darwin provider.

Managed project storage is mobile-owned, so same-UID replacement between a
final stat and pathname unlink is possible even with pinned FDs and no-follow.
Apple's [Darwin syscall declarations](https://github.com/apple-oss-distributions/xnu/blob/xnu-8020.140.41/bsd/kern/syscalls.master)
show `unlinkat` has no expected-object argument; exclusive destination rename
is not conditional source identity. No documented supported atomic
compare-and-delete route has been verified for the installed platforms.
A trusted exclusive namespace or independently supported expected-object
primitive is a prerequisite; logical record deletion would be a different
contract. Do not expose arbitrary pathname deletion or weaken current
create-only storage while that blocker persists.

## Validation and next activation checkpoints

- Portable strict C++ tests for the readiness table, UI sanitized producer/
  query/wait/tap-proof, clipboard owner receipt, and storage removal model.
- Controlled Apple Foundation/JSCore UI boxing/observation and synthetic C1
  metadata receipt tests run via `check-js-sdk-runtime.mjs --require-apple`.
- The actual shared SDK negative bootstrap fixture independently covers 51
  required refusal cases, six optional/undeclared runs, 90 wait refusals and
  immutable readiness metadata across Root native/helper/TrollStore native.
  Every deferred method remains unavailable with no provider or legacy alias.
- Offline preflight binds 220 candidate Git inputs (six added readiness
  headers, prior 214 unchanged); 224 cap remains unchanged. Suite remains
  45 canonical bundles, 121 files, 10 auto/35 native; 450 example and 100
  lifecycle rows, six lab observations, five formal helper cases unchanged.

Actual macOS Q1, iOS package Q2 and formal physical Q3 require separate
execution for the exact candidate. Controlled readiness fixtures establish
contract behavior, not permission, actual provider installation, foreground
identity, physical input, clipboard access, or destructive namespace safety.


### S4g2 local TestHost provider

The next tranche adds a real, manually invoked own-app UIKit provider to the
standalone TestHost using the same shared readiness query/wait core. It is a
local explicit registered scope only; production UI and all eight gate entries
remain closed. See [S4g2 local provider](js-sdk-v2-s4g2-local-ui-testhost.md).
