# P5b — Root native typed Alert and Dialog (SDK v2)

Status: source wired; portable tests are not Apple / physical qualification.
The feature uses the existing in-process Root UI owner (Rootfull, Rootless,
RootHide), not a new privileged service. Helper and TrollStore remain explicitly
unavailable; their existing legacy routes are unchanged.

## Public API

Declare the precise optional or required capability in a rich native v2
manifest. Both methods take own data-only options; no coercion, getters,
unknown fields, implicit effects, or fallback.

| Capability | Call | Explicit action |
| --- | --- | --- |
| feedback.alert (101) | device.feedback.alert({text, timeoutMs?}) | Fixed OK or Cancel |
| feedback.dialog (102) | device.feedback.dialog({text, choices, timeoutMs?}) | One to three numbered choices plus fixed Cancel |

- `text`: 1..128 Unicode scalars, at most 512 UTF-8 bytes.
- `choices`: exactly 1..3 unique strings, each 1..32 scalars / at most 128
  UTF-8 bytes, in explicit order. Native displays numbered choices; index is
  zero-based. Cancel is a separate fixed unnumbered action.
- Both reject invalid UTF-8, unpaired UTF-16, C0/C1 controls, and explicit bidi
  direction/isolation controls. Titles are not supplied by script: native
  presents a fixed **PTIOS Script** heading, not an OS/account prompt.
- `timeoutMs`: integer 1000..30000, default 10000, includes dispatch and
  waiting, clipped by parent script/native deadline. Cleanup of an accepted
  presentation has an additional bounded 250ms grace, not extra time for an
  action or a late successful decision.
- Eight admitted attempts per run across Alert + Dialog; one global pending/
  active SDK modal across both kinds. No automatic retries or queues behind
  another modal. Native entry from the main thread is refused before effect;
  the script worker waits cooperatively while main handles the UI.
- No text field, password, secure prompt, autofill, clipboard or data returned
  from other UI. The returned decision is the operator's action on this exact
  owned modal, not arbitrary content. Legacy Task42 (RuntimeUtils.xm) itself
  uses CFUserNotificationDisplayAlert and returns button response flags as a
  numeric string; it has no text entry. A new ordinary text-entry operation
  would require separately designed focus/keyboard/scene ownership and
  restoration plus explicit input bounds, no sensitive fields/logging, and
  physical tests. No such input support is claimed by P5b.

Example success:

```json
{"ok":true,"code":"ok","value":{"schema":"feedback_dialog_v2","status":"closed","effect":"user_response","response":"selected","choiceIndex":0,"renderedVerified":false,"deviceQualified":false}}
```

Alert returns schema feedback_alert_v2 with response confirmed or cancelled.
Dialog returns selected or cancelled. choiceIndex is null for confirmed or
cancelled. No string from text/choices, window handle, native ID or credentials
is echoed. Success requires a legitimate action, exact owner/endpoint/policy
rejoin and confirmation that the owned window has been detached. Result fields
renderedVerified/deviceQualified stay false: UI callback is not independent
visual or physical qualification.

Failure is {ok:false,code,error,retryable:false,effect:"none"|"maybe_shown"}.
A precommit denial has no effect. An expired/cancelled accepted modal may
return timeout/cancelled with maybe_shown when exact cleanup is confirmed;
when presentation or cleanup is uncertain it fails outcome_uncertain, with no
partial decision, repeated presentation or automatic fallback. A user pressing
Cancel is a successful explicit cancellation decision, distinct from a run stop.

## Boundaries

TLinkJSModalCore/Bindings and TLinkJSSDKBootstrap hold a per-run opaque owner,
exact manifest declaration, current endpoint identity, license checks,
cooperative deadline/cancellation, quota, result validation and bounded output.
The two S0 reserved descriptors (101/102) alone are deliberately advanced
from queued/5s placeholders to user_response/30s. The original frozen baseline
is retained and exact old-to-new transformation is independently checked;
the other 59 descriptors are unchanged.

Root TLinkSDKModalRoot.inc requires existing task19 and task12 (Alert) or task42
(Dialog) licensing. ModalPresentation.inc uses a separate owned UIKit window
and UIAlertController at normal+1, not key window, with active main-display
scene and valid geometry rechecked before commit. It does not hide, replace,
clear or otherwise operate on legacy/system windows. It only hides/detaches
the window and controller it created; expiry and dismissal callbacks cannot
operate on a later owner. Stop/deadline before commit aborts the pending
presentation; postcommit cleanup remains bounded. If cleanup cannot be
confirmed, the presenter fails closed instead of admitting another SDK modal.
No physical visibility/interaction, precise iOS-level stacking or keyboard
behavior is asserted by source qualification.

Toast remains its own established bounded presenter; neither P5b method calls
the legacy task, CF notification, clearDialogValues or raw bridge. Legacy
Task12/42/43 and RAW/TCP/controllers are unchanged. Root helper has no owned UI
lane; TrollStore existing unauthenticated loopback UIService/retry path is
not a suitable endpoint. See P5a trusted UIService IPC requirements: explicit
version/owner/request/session/deadline, peer authentication beyond shared UID,
true commit, bounded queue, late/duplicate refusal and exact cleanup.
Unimplemented UI/AX or clipboard permissions remain closed.

## Qualification

- `node scripts/check-js-sdk-runtime.mjs --require-native` portable + native
  C++ runs include JS options, core, two-TU endpoint identity, separate
  authority, per-run quota, cross-kind concurrency, timeout/stop/uncertain,
  malformed result, endpoint replacement, and original Toast regression.
- `node scripts/check-js-sdk-runtime.mjs --require-apple` (macOS): additionally
  runs actual Foundation/JavaScriptCore modal bindings with controlled endpoint
  fixtures (not physical UIKit).
- The official native budget checker imports check-modal-presentation-safety:
  source invariants plus Apple Foundation/controlled UIKit stand-ins executing
  the actual presenter source, own window/choice handling, timeout, races,
  scene drift, invalid bounds, late expiry, presentation and cleanup faults.
  This is not a real iOS display test.
- Canonical Alert.tl and Dialog.tl are disabled-preview examples. On an
  isolated test screen with an operator, explicitly enable exactly one
  scenario; verify exact fresh run, UI label, button result and disappearance.
  Do not treat preview or unsupported as user-response PASS. Verify Stop and
  timeout independently, and test concurrent calls/legacy UI noninterference;
  add a physical Rootfull, Rootless and RootHide run before claiming support.
- Build exact Root candidate and verify package artifact identity, then
  use ordinary native Scripts route only. Helper and TrollStore unsupported
  are genuine negative capability results, not emulation.

Apple Q1, iOS package Q2 and physical Q3 remain separate evidence.
