# P5b / P5b3 / P5b4 - Root native typed Alert and Dialog (SDK v2)

Status: P5b3 on actual RootHide observe 679127bc verified both Alert buttons,
both Dialog choices and Cancel. P5b4 is a source repair and requires its own
Apple/physical test; the new source does not inherit physical qualification.
The feature uses the existing in-process Root UI owner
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
  waiting, clipped by parent script/native deadline. The service TTL is a
  positive whole-second floor of time remaining at commit, never rounded up.
  The 1000ms input is valid syntax but elapsed setup leaves less than a second
  and returns a no-effect timeout; use at least 2000ms for dispatch margin.
  A subsecond remaining budget never creates a zero/infinite service TTL.
  Cleanup of an accepted presentation has an additional bounded 250ms caller
  grace, not extra time for an action or a late successful decision.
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
A precommit denial has no effect. A direct successful owned receive of exact
CF response flag 3 is documented service expiry (no button), and returns
timeout/maybe_shown with confirmed retirement when neither stop nor local
denial already won. Local stop/revoke/deadline takes precedence, never a
successful user decision. Unexpected flags are not a valid button even when
the exact receipt confirms retirement. A missing/uncertain receipt is
outcome_uncertain/maybe_shown with no partial decision, repeated presentation
or automatic fallback. A user pressing Cancel is a successful explicit
cancellation decision, distinct from a run stop or service expiry.

A native failure may additionally include a bounded read-only transport
record (feedback_modal_transport_v1): retirement is no_effect (worker finished
without create), receipt (exact received terminal, independently closed),
pending (caller returned while its exact worker still owns cleanup) or
quarantined (worker finished without provable retirement). closed is never
visual inference. responseFlagClass -1 = no receipt, 0 = ordinary button
(ordinal redacted even on a stop race), 3 = service expiry, 4 = unexpected.
Other fixed numeric fields are serviceTTLSeconds, receivePolls, elapsedMs,
create/receive/first receive-fault/cancel statuses (null if not observed),
cancellation attempt and fixed stopCode. No inputs/identifiers/native refs.
A pending snapshot never reads mutable worker fields. A receipt with
outcome_uncertain still permits later independent admission; pending/
quarantined never authorize a retry. Success envelope unchanged. Failure
diagnostic remains within the existing 512-byte response budget and may be
omitted if unavailable. An admitted own failure may emit one bounded
[PTIOS_MODAL_TRANSPORT_V1] in the existing authorized run log, no new route
or permission. A run cancellation may suppress logs/result, so absence
does not prove closure.

## Boundaries and P5b3 / P5b4 repair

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

On installed RootHide observe 679127bc all five explicit button responses
were physically visible, mapped correctly and restored the Calculator ROI.
The natural 18000ms Alert disappeared at script duration 17160ms but returned
nonretryable outcome_uncertain; the next Stop was not started because the
earlier result lost independent closed state. No accessible device log
established actual flags or slot status.

[Apple's CF client source](https://github.com/apple-oss-distributions/CF/blob/main/CFUserNotification.c#L185-L206)
contains the historical embedded notification service branch and integer TTL
serialization. Positive subsecond TTL becomes zero; slightly below 18s becomes
17s. [Receive/cancel source](https://github.com/apple-oss-distributions/CF/blob/main/CFUserNotification.c#L295-L372)
uses positive integer milliseconds for receive, changes flags only on actual
message, consumes reply port on receipt and sends cancel without proof of
retirement. [Apple response code documentation](https://developer.apple.com/documentation/corefoundation/kcfusernotificationcancelresponse)
defines flag 3 as no-button timeout. The public documentation is macOS and
the CF source historical; the precise installed iOS 15.8.8 service is not
proved. Observed 17.16s disappearance is consistent with truncated TTL plus
flag-3 receipt (P5b3 did not map it), but physical regression is required.

Stop/deadline before commit aborts pending work. After commit the worker may
cancel only its exact CF reference, once, then drain an actual terminal
receipt. Send success alone, null create, success with unchanged flags
sentinel, elapsed TTL or local CF release never prove retirement. After early
Stop the worker can retain the exact reference for receive-only late terminal
until the original clipped deadline plus 200ms cleanup grace, or one 200ms
grace after an already-stalled CF call returns. The caller has the same
250ms grace (not a hard bound on preexisting authority callbacks); no extra
action deadline, cancel repeat or late decision. Subsequent requests may
remain busy while the worker drains, up to that original deadline/grace.
Exact receipt retires the slot before publishing completion; absence remains
fail-closed when the bounded drain concludes. No timer-based reset,
automatic retry, programmatic restart, fallback UI or claim of physical
pixels. Native numeric [PTIOS_MODAL_SERVICE_V2] logs remain available where
already permitted; own-result/run-log diagnostics above avoid broad logs.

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
  denial before effect including clipped subsecond TTL, exclusive ownership,
  service expiry before local deadline, local parent deadline, stop/action
  races, failed create/receive, pending transport with delayed exact receipt,
  safe distinct next request, cancel-send/no receipt, consumed sentinel/no-op
  and quarantined unrelated notification noninterference.
  This is not a real iOS service/display test.
- Canonical Alert.tl and Dialog.tl are disabled-preview examples. Build the
  exact Root candidate and verify package artifact identity, then use ordinary
  native Scripts on an isolated test screen with an operator. Explicitly
  enable exactly one scenario and verify exact fresh run, UI label, button
  result and disappearance. Test Alert OK and explicit Cancel, Dialog first
  and second choice and explicit Cancel, each on a fresh exact request.
  Refuse third choice before effect. On the new binary verify natural service
  timeout with a bounded 18s scenario, retain only its own numeric transport
  (expect flag class 3, retirement receipt, closed true, timeout) plus controlled
  before/during/after UI. Then issue one distinct Stop only if previous exact
  retirement is confirmed. Pending/quarantined/absent trace is not permission
  to repeat or blind tap. Compare controlled UI disappearance and exact run
  terminal; a suppressed run log/stop result is not transport closure proof. Do not treat preview/unsupported as response
  PASS. Test concurrent requests and legacy UI noninterference; add real
  Rootfull, Rootless and RootHide runs before claiming physical support.
- Helper and TrollStore unsupported are genuine negative capability results,
  not emulation.

Apple Q1, iOS package Q2 and physical Q3 remain separate evidence.
