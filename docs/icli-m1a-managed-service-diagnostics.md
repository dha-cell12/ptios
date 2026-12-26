# M1a - Local managed service and own-package diagnostics

Status: **IMPLEMENTED_UNREVIEWED - APPLE / DEVICE OUTSTANDING**. Candidate
on clean base `8bd734246cd3e5a1076f7737f0090721c53e8bed`,
`codex/consolidate-legacy-implementations`. The user reported the previous CI
was stable and authorized continuing implementation. C1c remains closed
without foreground/device permission evidence, I1 remains deferred without an
iPad use case/device, and Q2/Q3 are independent validation gates. This is the
service + own-app package tranche of M1, not the whole M1 exit gate.

## Entry point and contract

In StreamControl **Overview > Read-only service diagnostics** displays one
local historical snapshot from the existing SCStreamSupervisor. Native
callers in this app can use `-[SCStreamSupervisor localManagedServiceDiagnostics]`;
it returns a dictionary with schema `managed_service_diagnostics_v1`,
version 1, scope `streamcontrol_local`, service `streamd`, status `partial`.
The call accepts no arguments, starts no work on the supervisor queue, and
returns nil on contention/admission refusal, stopped budget, invalid snapshot
or encoding/output refusal. It neither logs nor persists the returned data.
No Root/TrollStore script binding, raw task, IPC, remote API, entitlement,
helper capability, package-manager query, shell, process scan or new system
read authority is added.

The producer uses only already existing supervisor observations: admitted
ensure/restart/stop, its existing two-command probe (task 97 and one task 60
hello), same-probe process path comparison, direct spawn success/failure,
identity-fenced child retirement and respawn plan/error. Reading the snapshot
does not perform even a task 97 or task 60 query. Decisions and effects of the
legacy supervisor, including its existing fallback/permission policies, stay
unchanged: the M1 observation-only additions are reversible to the complete
prior source and original header hashes, and all frozen predecessor oracles
remain intact.

- `observedState`: unknown, starting, restarting, stopping, healthy, stale,
  stopped or failed. `reason`, `lastAction` and `actionFailure` use fixed codes
  to distinguish ensure, explicit restart, unexpected child exit, missing
  binary, occupied port, child identity/spawn failures and failed verification.
  Startup failure is scoped to the latest admitted action; no raw errno or
  log text is retained. A stop request is not proof of stop: after the
  existing unverified stop procedure it explicitly reports unknown /
  stop_unverified. A direct owned child reaped by the exact expected PID may
  report stopped observed; respawn later moves to restarting.
- Historical healthy requires the existing supervisor success path plus
  successful task status framing, unique exact service/VPN marker tokens,
  a strict typed hello naming the owned runtime/service, an exact positive
  PID matching the legacy parsed PID, a matching kernel-reported executable
  path and the expected typed service version. A hello-only path is weaker
  evidence: unknown/report-only, no PID/version disclosed. Malformed reply or
  missing identity is unknown; a concrete observed kernel-path or protocol
  version mismatch can be stale. These extra diagnostic requirements do not
  change any legacy supervisor allow/replace decision.
- `observedPid`, `reportedServiceVersion`, `identity`, `observedMonoMs`,
  `ageMs`, and `freshObservation` identify old evidence. Fresh means no more
  than 30,000 ms old in the same monotonic clock (regression/unknown is not
  fresh); `currentlyVerified` and `liveProbePerformed` are always false. Even
  a recent healthy observation is not a live health guarantee. PID reuse,
  process exit, and path identity between samples are not excluded.
- `uptimeAtObservationMs` is only the elapsed time since this supervisor
  observed a direct spawn with the same owned PID and matching subsequent
  kernel-path evidence; a direct spawn observation has zero elapsed time.
  It is not an OS process-start timestamp or current uptime; helper-managed,
  replacement, mismatched or unobserved time remains unknown.
- `package` inspects only the already loaded main bundle identifier, and
  only when exactly `com.tlinkauto.streamcontrol` reads the fixed
  `CFBundleShortVersionString` / `CFBundleVersion` Info.plist keys. Values
  are class-checked, 1-32 characters, ASCII decimal dot components (1-3,
  no empty component). Missing/invalid fields are null; another bundle is
  unavailable with no foreign identifiers/values exposed. It is own executing
  bundle metadata, not proof of another installed package, helper binary
  version, package signing, entitlement, or the installed service's version.
  No raw plist dictionary, filepath, manifest contents or system inventory.
- `remoteSupported`, `mutationsSupported`, `otherServicesSupported`,
  `projectMetadataSupported` are explicitly false. The JSON output has a
  fixed shape, capped at 4096 bytes, with two concurrent snapshot admissions
  and a 250 ms child native budget inherited from any caller. Reads use a
  try-lock over a fixed POD snapshot; the owner write lock contains only
  bounded in-memory updates, no callback, IO or ObjC serialization. Budget
  checks bracket serialization; Foundation calls are not hard-preempted.
  There is no periodic sampler, timer, history list or background collector.

## Implementation and acceptance

| Case | Evidence / intended scope |
|---|---|
| Start/healthy/stopped/restart/stale/unknown and ages | Portable state/identity transitions; Apple fixture validates true typed NSDictionary/task-marker observations. Existing current/frozen supervisor adapter fixtures retain the actual observation calls and check the same legacy results. |
| Startup, helper/owner effects, stale tokens | Fixed diagnostic events inserted only after existing gates. Exact SHA reverse layer guards byte-for-byte prior supervisor/header including all task, permission and service mutation source. Actual current helper/watch/child/respawn fixture compiles with the added POD store; no real service is controlled by new tests. |
| Own package metadata | Typed fixed key fixture covers valid, missing, wrong bundle, invalid types and grammar. No general package absence/install check is claimed; other packages explicitly unsupported. |
| Parent cancellation/output/admission | Portable two-slot concurrency plus 100k actual state publications/readers; Apple adapter fixtures verify cancellation/overflow and TLS/admission recovery, fixed output/no raw path or secret. |
| UI | Local button displays historical observation, uncertainty and package version; no service action/log read/write/probe is called by this button. Actual UIKit package and device UI remain Q2/Q3. |
| Project metadata / arbitrary plist | **NOT IMPLEMENTED in M1a.** M1b requires explicit project-root ownership/permission, descriptor containment, symlink/race and file/directory count/byte/depth bounds. No arbitrary path, read, write or package manager facility is enabled by this tranche. |

## Files

- New `shared/TLinkManagedServiceDiagnostics.h` and
  `shared/TLinkManagedServiceDiagnosticsNative.h`; current owner integration
  in `stream-app/app/StreamSupervisor.h/.mm` and local UI in
  `stream-app/app/DashboardViewController.mm`.
- New `scripts/check-managed-service-diagnostics-safety.mjs`,
  `test/managed-service-diagnostics-safety-test.cpp` and
  `test/managed-service-diagnostics-runtime-test.mm`; native checker added
  to both existing safety workflow lists with no trigger/build-gate changes.
- Exact additive reverse layer in
  `scripts/lib/managed-service-diagnostics-baseline.mjs` and chaining from
  `scripts/lib/supervisor-ensure-admission-baseline.mjs`. No frozen fixture
  file or prior SHA changed. Five existing supervisor Apple adapter
  fixtures supply the same new store field and imports (probe/helper also
  check M1 observation/no-extra-effects); child static guard records the
  new diagnostic-only update between existing identity clear/helper call.
- Diagnostic batch manifest regression now also requires the new checker.
  Roadmap and this handoff record the partial scope, not a review PASS.

## Validation / next checkpoint

Windows/VS2019 Build Tools MSVC C++14, Node and the existing workflow-based
checker runner. The strict macOS native fixture uses Foundation/CoreFoundation,
ARC exception cleanup, assertions, ASan/UBSan and warnings-as-errors; it
cannot execute here. No device, test-host, CI dispatch, package build,
commit, push, service action or external read permission was requested or
performed by this implementation. The full local regression evidence is
recorded below after testing.

Next: review M1a, obtain Apple Q1 fixture and Q2 candidate package build
evidence, and evaluate local device observation while ensuring no new service
action is triggered by the read-only UI. Continue M1b project-root metadata
and allowlisted ptios-owned plist only with explicit owner/source and
descriptor containment; keep other service runtimes and packages unknown
until an authorized bounded observation exists. Do not enable C1c or I1
from this work.

## Executed local evidence

- `& "$env:TEMP/ptios-m1a-check.cmd"`: focused M1a normal, supervisor
  probe/watch/child/respawn/helper/task/ensure, UI refresh, diagnostic
  batch synthetic runner, M1a `/O2` PASS. Apple branches explicitly NOT RUN.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **107/107 PASS, 0 failures** in one
  full workflow-discovered Windows run, 186.59 s. Log
  `%TEMP%/ptios-m1a-full-107-20261226-092525.log`. Official
  `run-apple-native-diagnostics.mjs --list` agreed on every one of the 107
  checker names and zero unsupported declarations. License public network
  key validation is outside that manifest. During the run the new UI alert's
  line-break escaping and its source guard were corrected (no service logic
  changed); they were explicitly rechecked on the final files.
- `& "$env:TEMP/ptios-m1a-final-check.cmd"`: final M1a normal and `/O2`,
  UI source/line-break guard, diagnostic runner unit tests (107 declarations),
  JS syntax and MSVC `/EP /WX /Zc:preprocessor` macro/assert checks PASS.
  A local Clang 12 strict Objective-C++ frontend probe of the actual new
  adapter header and native fixture with minimal Foundation/budget stubs
  also PASS. These stubs/macro checks are not Apple SDK or runtime tests.
- Prior baseline public CI [#462](https://github.com/dha-cell12/ptios/actions/runs/51880134307)
  was checked against exact `8bd734246cd3e5a1076f7737f0090721c53e8bed`:
  TrollStore native validation job and Sanity check completed SUCCESS;
  auto-diagnostics collection skipped as intended on success. At the check
  observe/enforced package jobs were still queued (later observe in progress, enforced queued), so no Q2 pass or artifact
  was attributed. This is prior-base Q1 evidence, not for uncommitted M1a.
- HEAD and branch unchanged, index empty. No CI/device/build was triggered
  by this work. Q1 Apple execution of M1a, Q2 package/build for this
  candidate, and Q3 real-device acceptance remain NOT RUN / outstanding.
