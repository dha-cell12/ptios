# SDK v2 S4d: direct foreground bundle observation

Operation 50 (Core, local read-only), native Rootfull/TrollStore:

    var result = device.app.frontmost();

No arguments, including an explicit undefined or options object. Require
app.frontmost in requiredCapabilities or optionalCapabilities. An unavailable
required provider fails preflight before the entry/modules run. The native host
checks manifest intent again, binds to the active native run/endpoint and
refuses missing/stale/closed actors, license changes and cancellation. Helper
remains unsupported; no new RPC, raw task, device mutation or admin gate.

Root uses the observed in-process SpringBoard sharedApplication /
_accessibilityFrontMostApplication / bundleIdentifier path; it verifies the
actual SpringBoard process and selector metadata, then reads on the real main
thread with the inherited native deadline. This is the existing Task 34
read-only license gate, not Task 25. No legacy nil-to-com.apple.springboard
fallback or PID lookup. TrollStore uses only a direct SBS retained CF String
Copy symbol already used by its legacy provider. It chooses the alternative
main-display symbol only if the primary symbol is absent, never if a present
call returns nil/empty. Automation licensing remains required. No cached app
result/launch expectation, FBS monitor, process scan, AX, image fingerprint,
notification or app launch. Only the trusted SBS framework handle/selected function pointer are pinned for process lifetime,
not the observed app. Symbol resolution is lazy after admission; on iOS
the registered TrollStore capability is an unqualified installed backend, not
proof the symbols or entitlement work on that OS/device. Actual unsupported
symbols return unsupported. Root preflight checks class/selector metadata only;
no app getter is called during capability discovery.

The shared A2 provider performs exactly two bounded direct observations under
the existing 500ms cooperative parent deadline and query/binding admission.
The first and second native observations must use the same allowlisted source
and exactly equal valid ASCII bundle identifier, or both report absent.
Nonempty malformed/oversized identities fail backend_unavailable, not
normalized/truncated into a new identity. A change in bundle, source or
observed-vs-absent yields context_changed, no value. An absent observation does
not imply Home, SpringBoard or no foreground application. Two matching nil/
empty native observations report unknown; an explicit SpringBoard bundle is
only returned if the direct provider actually reported it. No PID, app name,
path, icon, scene, UI content, coordinates or executable identity is accessed
or returned. No alternate backend is used for a failed observation.

Successful standard SDK reply value:

| Field | Meaning |
|---|---|
| schema | app_frontmost_v2 |
| status | partial |
| bundleId | exact validated ASCII bundle ID or null |
| state | foreground_observed or unknown |
| source | springboard_in_process, sbs_direct_display_identifier, or sbs_direct_main_display_identifier |
| consistency | endpoint_samples_equal_unverified for equal nonempty endpoints, unknown for both absent |
| startedMonoMs, firstObservedMonoMs, observedMonoMs, completedMonoMs | monotonic operation/sample completion timestamps, not UTC or atomic observation |
| complete, atomic, verified, deviceQualified | false in every case |
| cache | none |

Equal endpoint observations do not establish a persistent foreground app,
A-to-B-to-A transitions, activity/visibility, scene/orientation or that
particular pixels belong to that app. No raw UI or capability inference.
Output is a bounded <=1024-byte JSON reply and inherits native caller output
limits. The shared endpoint, stop, license and native budget are rechecked
before/after the reads and final serialization; a stopped or replaced run
does not receive a successful value. Opaque private framework calls/main
queue residence are cooperative, not forcibly interrupted; a late result is
refused. Root main queue work inherits native cancellation and deadline, and
the owner-thread stop/authority check is renewed after synchronous return.

FrontmostApp.tl is one identical example for both native flavors. It queries
when explicitly run, with no console output or application effect. The separate
legacy frontmost/TCP/RAW/controller/UI-tree code and source gates are not
changed. This API is not integrated into screen.describe: that operation has
single-frame provenance, whereas foreground endpoints alone do not prove the
app shown in the pixels. AX/context and UI mapping in screen.describe remain
unsupported until a separately reviewed typed provenance contract.

Validation: portable Node/source/example and C++ adversarial two-sample,
manifest/owner, timeout, stop/revoke, source, malformed/unknown and admission
coverage; current Root/Troll task/automation registration; Apple controlled
Darwin fixture exercises the actual selector/main-run-loop and retained SBS
Copy symbol adapter, and Apple JavaScriptCore/Foundation fixture executes the
actual shared SDK in controlled native identities. Apple/device qualification
is separate from Windows/MSVC. No CI dispatch, package/device action or
privilege expansion was performed.

Final Windows/MSVC: strict SDK 29 C++ executables and Node/source PASS;
full final code regression 111/111 (350 seconds), zero failures/retries.
Manifest 110 independent checks, 0 unsupported. Apple Q1/Q2/Q3 NOT RUN.
Next: optionally extend bounded wait.app with explicit foreground mode, or
review typed AX/context under separately authorized provenance constraints.

Follow-up [S4f](js-sdk-v2-s4-screen-context.md) adds explicitly opted-in direct
foreground endpoint context to the one-frame description; the default remains
unsupported, and no foreground/pixel provenance or AX claim is introduced.
