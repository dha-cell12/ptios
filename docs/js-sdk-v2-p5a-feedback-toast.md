# P5a - SDK v2 feedback.toast

Rootfull, Rootless and RootHide share the Root native typed toast provider.
The old Task22/v1 transport and native legacy presenter remain distinct; the
previous physical RootHide legacy toast success does **not** qualify this v2
operation. Helper and TrollStore remain unsupported. Presence in the stable
registry or a manifest does not grant presentation authority.

## Canonical contract and example

`device.feedback.toast({text,style?,placement?,durationMs?,fontSize?})`
accepts a bounded toast message, style message/success/warning/error, placement
top/bottom, integer duration 250–5000 ms, and font size 0 (automatic) or 12–32.
A successful result is typed queued acceptance only:
`{ok:true,code:'ok',value:{schema:'feedback_toast_v2',status:'queued',effect:'queued',renderedVerified:false,deviceQualified:false,durationMs:number}}`.
It neither echoes the message nor proves visible presentation or expiry.
Text is exactly 1–128 Unicode scalars and no more than 512 UTF-8 bytes; C0/C1
controls, NUL, malformed UTF-8, surrogate halves and extra options are refused.
Defaults are message/top/2000 ms/automatic font. Each native run has at most
eight admitted presentation attempts, at most one call in flight, and the
Root presenter has one globally reserved callback slot. It refuses occupied
legacy/other SDK windows with busy, does not replace or hide another owner,
and schedules generation-checked natural expiry. A normal script end does not
hide an already accepted short toast. A late callback that has not crossed
commit is cancelled; a post-commit deadline, cancellation, exception, or
publication failure is outcome_uncertain (effect maybe_queued, retryable:false).
The operation uses a 5 s admission/wait ceiling clipped to its caller's native
budget. The asynchronous UI queue wait is bounded and does not use unbounded
dispatch_sync; UIKit itself cannot be forcefully preempted, so the SDK makes no
hard watchdog or confirmed-rendering claim. The Root provider rechecks existing
Task19 and Task22 authorization, native run identity, and explicit manifest
intent, without exposing toast text to transport or diagnostic logs.

The common `Toast.tl` project declares native execution, Rich profile, required
runtime/module primitives, and **optional** feedback.toast. It checks
`device.runtime.require(['feedback.toast'])` before calling the provider and
returns the actual unsupported result on platforms without a provider. Its
scenario ships disabled: a preview causes no toast. Explicitly enable only
in an isolated test surface you control. The configured message is short and
returns only the structured acceptance result. No raw Task22 or legacy alias
fallback, no automatic execution, no new app permissions.

TrollStore's existing legacy UIService loopback host is not the v2 provider:
its unauthenticated TCP6017 and unconditional queued ACK cannot establish
run ownership, legacy fallback can asynchronously retry after the original run,
and global replacement/style semantics differ. No helper RPC lane is added.
Alert/dialog remain unsupported pending independent ownership/dismissal/privacy
contracts. Vibration is not represented by a v2 capability.

P5a2 prerequisites: a distinct authenticated UIService IPC using existing
package/process identity policy, non-public endpoint admission, strict versioned
owner/run/request/deadline framing, a truthful commit-aware UI reply, one
bounded queue slot, no retry or fallback, and no replacement of another run's
toast. Authenticate both sides and reject stale/replayed/late requests before
any effect; verify actual style/placement/duration mapping and cancel/expiry
on the UI main queue. Existing unauthenticated Task22 compatibility transport
and its status must not change. Qualify transport failures, caller timeout
before/after commit, UI host death, concurrent legacy toast, license revocation,
helper refusal and actual TrollStore display in separate Apple/device tests
before enabling it. Do not add a second unrestricted TCP listener merely to
obtain nominal parity.

## Packaging and qualification

Exactly 34 canonical bundles and 90 files (6 auto, 28 native). All 33 prior
bundle bytes are unchanged. The generated package inventory binds the new files
and the common package staging/import rules continue to forbid overwrite and
automatic execution. The manual matrix has 340 example cases across five
runtime lanes and two license modes: Root native lanes require preview/no-effect
and an explicitly configured controlled scenario, independent display and expiry
evidence beyond an SDK queued ACK. Root helper denies the native manifest before
entry; TrollStore native runs the optional capability refusal with no fallback
and no effects, not a rendered pass. Existing five helper qualification cases,
six lab bundles and legacy RAW/TCP/controller fixtures remain independent.
P5a offline preflight additionally binds the ten actual provider/bootstrap/registration/presentation source blobs (124 candidate inputs total). Source identity is not actual provider execution.
No Apple or iOS device qualification is claimed by Windows source tests.

P5a exact canonical inventory: SHA-256 `2e9bd9fd52db1724dd4732ef1bd17419dc55f34c66991d552f74fbaeb603eec4`, 52,195 bytes.
