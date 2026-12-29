# P5b / P5b3 — Root native typed Alert and Dialog (SDK v2)

Status: source wired; portable and controlled Apple fixtures are not physical
qualification. The feature uses the existing in-process Root UI owner
(Rootfull, Rootless, RootHide), not a new privileged service. Helper and
TrollStore remain explicitly unavailable; their legacy routes are unchanged.

## Public API

Declare the precise optional or required capability in a rich native v2
manifest. Both methods take own data-only options; no coercion, getters,
unknown fields, implicit effects or fallback.

| Capability | Call | Explicit action |
| --- | --- | --- |
| feedback.alert (101) | device.feedback.alert({text, timeoutMs?}) | Fixed OK or Cancel |
| feedback.dialog (102) | device.feedback.dialog({text, choices, timeoutMs?}) | One or two numbered choices plus fixed Cancel |

- `text`: 1..128 Unicode scalars, at most 512 UTF-8 bytes. Ordinary,
  non-secret messages only; the OS owns rendering of the notification.
- `choices`: exactly 1..2 unique strings, each 1..32 scalars / at most 128
  UTF-8 bytes, in explicit order. Native displays numbered choices; index is
  zero-based. Cancel is a separate fixed unnumbered action.
- Presentation contract version 2 (reported as
  `presentationContractVersion: 2` and `maxChoices: 2`) intentionally
  replaces the prior three-choice UIKit candidate: the system notification
  supports only three ordinary controls total. A third choice is rejected
  before dispatch, not truncated or converted into an implicit Cancel.
  Three choices plus explicit Cancel require a separately qualified UI
  provider. The existing canonical Dialog.tl example already uses two
  choices, so its package bytes are unchanged.
- Both reject invalid UTF-8, unpaired UTF-16, C0/C1 controls and explicit bidi
  direction/isolation controls. Titles are not supplied by script: native
  presents a fixed **PTIOS Script** heading, not an OS/account prompt.
- `timeoutMs`: integer 1000..30000, default 10000, includes dispatch and
  waiting, clipped by parent script/native deadline. Cleanup of an accepted
  presentation has an additional bounded 250ms caller grace, not extra time
  for an action or a late successful decision.
- Eight admitted attempts per run across Alert + Dialog; one global pending/
  active SDK modal across both kinds. No automatic retries or queues behind
  another modal. Native entry from the main thread is refused before effect;
  the script caller waits cooperatively while an off-main transport worker
  owns the notification. The system handles the actual display and input.
- No text field, password, secure prompt, autofill, clipboard or data returned
  from other UI. The returned decision is the operator's action on this exact
  owned modal, not arbitrary content. Legacy Task42 (RuntimeUtils.xm) itself
  uses CFUserNotificationDisplayAlert and returns button response flags as a
  numeric string; it has no text entry. A new ordinary text-entry operation
  would require separately designed focus, keyboard, scene ownership and
  restoration plus explicit bounds, no sensitive fields/logging and physical
  tests. No such input support is claimed.

Example success:

```json
{"ok":true,"code":"ok","value":{"schema":"feedback_dialog_v2","status":"closed","effect":"user_response","response":"selected","choiceIndex":0,"renderedVerified":false,"deviceQualified":false}}
```

Alert returns schema feedback_alert_v2 with response confirmed or cancelled.
Dialog returns selected or cancelled. choiceIndex is null for confirmed or
cancelled. No string from text/choices, window handle, native ID or credentials
is echoed. Success requires a legitimate button response, exact owner/
endpoint/policy rejoin and terminal receipt from the owned system notification.
Result fields renderedVerified/deviceQualified stay false: a system response
is not independent visual or physical qualification.

Failure is {ok:false,code,error,retryable:false,effect:"none"|"maybe_shown"}.
A precommit denial has no effect. An expired/cancelled accepted modal may
return timeout/cancelled with maybe_shown when exact terminal receipt confirms
cleanup; when presentation or cleanup is uncertain it fails outcome_uncertain,
with no partial decision, repeated presentation or automatic fallback. A user
pressing Cancel is a successful explicit cancellation decision, distinct from
a run stop, system dismissal or expiry.

## Boundaries and P5b3 repair

TLinkJSModalCore/Bindings and TLinkJSSDKBootstrap hold a per-run opaque owner,
exact manifest declaration, current endpoint identity, license checks,
cooperative deadline/cancellation, quota, result validation and bounded output.
The two S0 reserved descriptors (101/102) alone were deliberately advanced
from queued/5s placeholders to user_response/30s in P5b. The original frozen
baseline is retained and exact old-to-new transformation is independently
checked; the other 59 descriptors remain unchanged.

Root TLinkSDKModalRoot.inc requires existing task19 and task12 (Alert) or task42
(Dialog) licensing. On the actual 6s Plus RootHide observe build 86c62ffd,
Toast was visible, but the prior non-key UIKit normal+1 Alert/Dialog did not
appear over Calculator; their accepted calls timed out. The legacy script
error using CFUserNotification on the same device was visible and dismissible.
The precise prior stacking/scene mechanism was not proven.

P5b3 replaces the invisible candidate with a separate typed
CFUserNotification owner in ModalPresentation.inc. The service, not an app
window override, controls scene/stacking. Use a fixed heading, plain alert
level, only message and installed ordinary button keys, positive finite
creation TTL clipped by the native deadline and bounded receives off main.
No key focus takeover, arbitrary z-order escalation, text entry, secure
flags or global legacy state. The service supports up to three ordinary
controls (see the vendored pccontrol/headers/CFUserNotification.h and
[Apple's open-source CF implementation](https://github.com/apple-oss-distributions/CF/blob/main/CFUserNotification.c)).
Only an exact explicit button flag can become a user decision. System
cancellation, expiry, unexpected flags or transport failure never become a
successful Cancel button.

Stop/deadline before commit aborts pending work; after commit the worker may
cancel only its exact CF reference and must drain a terminal receipt. A
successful cancel send alone is not confirmation that the service retired
the request. If the create/receive/cancel transport stalls, the caller
returns outcome_uncertain after bounded grace; the reserved slot cannot be
reused until terminal receipt, or remains fail-closed when none is proven.
No blind retry, repeated creation, fallback UI or claim of physical pixels.
Numeric-only lifecycle diagnostics [PTIOS_MODAL_SERVICE_V2] report phase,
kind, status, bounded receive count, terminal state and elapsed milliseconds;
no text, choices, owner identifiers or response data are logged by this code.

Toast remains its own established bounded presenter; neither P5b method calls
the legacy task, clearDialogValues or raw bridge. Legacy Task12/42/43 and
RAW/TCP/controllers are unchanged. Root helper has no owned UI lane;
TrollStore's existing unauthenticated loopback UIService/retry path is not a
suitable endpoint. See P5a trusted UIService IPC requirements: explicit
version/owner/request/session/deadline, peer authentication beyond shared UID,
true commit, bounded queue, late/duplicate refusal and exact cleanup.
Unimplemented UI/AX or clipboard permissions remain closed.

## Qualification

- `node scripts/check-js-sdk-runtime.mjs --require-native` portable + native
  C++ runs include JS options, core, two-TU endpoint identity, separate
  authority, per-run quota, cross-kind concurrency, timeout/stop/uncertain,
  malformed result, endpoint replacement and original Toast regression.
- `node scripts/check-js-sdk-runtime.mjs --require-apple` (macOS): additionally
  runs actual Foundation/JavaScriptCore modal bindings with controlled endpoint
  fixtures (not physical UIKit).
- The official native budget checker imports check-modal-presentation-safety:
  source invariants plus Apple Foundation/controlled CF transport stand-ins
  executing the actual presenter source. Cases cover exact buttons/flags,
  malformed and external cancellation, independent caller/transport workers,
  denial before effect, exclusive ownership, parent deadline, stop/action
  races, failed create/receive, stalled transport, successful cancellation
  without a terminal receipt and unrelated notification noninterference.
  This is not a real iOS service/display test.
- Canonical Alert.tl and Dialog.tl are disabled-preview examples. Build the
  exact Root candidate and verify package artifact identity, then use ordinary
  native Scripts on an isolated test screen with an operator. Explicitly
  enable exactly one scenario and verify exact fresh run, UI label, button
  result and disappearance. Test Alert OK and explicit Cancel, Dialog first
  and second choice and explicit Cancel, each on a fresh exact request.
  Refuse third choice before effect. Verify Stop and timeout separately,
  compare controlled before/during/after UI and never tap unseen buttons
  or retry an uncertain effect. Do not treat preview/unsupported as response
  PASS. Test concurrent requests and legacy UI noninterference; add real
  Rootfull, Rootless and RootHide runs before claiming physical support.
- Helper and TrollStore unsupported are genuine negative capability results,
  not emulation.

Apple Q1, iOS package Q2 and physical Q3 remain separate evidence.
