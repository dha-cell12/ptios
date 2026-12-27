# S2a — read-only device settings

2026-12-26. **IMPLEMENTED_UNREVIEWED — APPLE / DEVICE OUTSTANDING.**

Base `deafc7f9ea57c4493cfae86f0a573f01edab748b`, branch
`codex/consolidate-legacy-implementations`. Working tree/index were clean at
start. The user instructed continuation after L2c and build fixes; this does
not establish earlier review/build/device PASS. No commit, push, CI rerun,
device action or configuration change was performed. This batch implements
S2a only. S2b setters and A2 remain outside this candidate.

## Contract and runtime matrix

Additive `device.settings()` returns `{ok:true, settings:{...}}` with inner
schema `device_settings_v1`, version 1. It takes no options and performs no
setting writes. A raw alias uses existing task 25 with exact 16-byte body
`settings_read_v1`; no task ID is allocated.

| Field / API | Root in-process | TrollStore streamd | Helper RPC |
| --- | --- | --- | --- |
| `settings()` / task25 alias | Implemented, existing license/native gate | Implemented, caller run scope | Not exposed; allowlist unchanged |
| brightness | `UIScreen.mainScreen.brightness`, selector/provision dependent | Same getter, provision dependent | Unsupported API |
| Low Power | `NSProcessInfo.isLowPowerModeEnabled`, selector dependent | Same getter | Unsupported API |
| absolute volume | Unsupported; no verified route/category provider | Unsupported | Unsupported |
| rotation lock | Unsupported; no provider | Unsupported | Unsupported |
| auto-brightness | Unsupported; not observed | Unsupported | Unsupported |
| timezone | Unsupported; no use-case requested | Unsupported | Unsupported |
| all setters | Not implemented / `writeSupported:false` | Same | Same |

`runtimeInfo` advertises `settingsAPI`, `settingsSchema` and
`settingsWriteSupported:false`. Root's API capability is false for helper
execution. TrollStore task97 also advertises the schema/task/command.
These indicate API availability, not that a headless UIKit screen provider
can report a useful brightness on a particular device.

```js
var reply = device.settings();
if (reply.ok && reply.settings.brightness.status === "available") {
    var reportedBrightness = reply.settings.brightness.value; // normalized 0..1
}
```

Every field includes `status`, `value`, `readSupported`, `writeSupported`,
`verified`, `deviceQualified`, `source`, `unit`, `reliability` and
`samplesAgree`. States are `available`, `unavailable`, `unsupported`,
`inconsistent`. Non-available values are null. There is no fallback to a
fabricated zero, unlocked state, orientation inference or hardware-key volume.

Brightness is read twice on main; both values must be finite in [0,1].
Agreement uses normalized tolerance 0.000001, exported as
`brightnessSampleTolerance`. Low Power is read twice and requires exact
boolean agreement. Disagreeing valid observations produce `inconsistent`,
null value and `samplesAgree:false`. Getter exceptions or invalid brightness
produce `unavailable`; absent selectors produce `unsupported`. A missing or
throwing screen from a present getter provider is unavailable.

For available fields `value` is the last getter observation, `samplesAgree`
is true and reliability is `reported`. **All field `verified` and
`deviceQualified` flags remain false.** Agreement between two samples does
not prove no external change occurred between/after reads. Results say
`status:partial`, `readOnly:true`, `atomic:false`, `cache:none`, with monotonic
start/completion times and explicit external-change/qualification warnings.
No available result is evidence of a setter or independent device validation.

## Native ownership, budgets and compatibility

The shared C++14 policy validates brightness and classifies agreement; the
ObjC++ sampler uses Foundation and selector-based UIKit access, without adding
an audio/session/private setting backend. No display write, audio activation
or category change, rotation-lock inference/control, Low Power setter,
timezone read/write, entitlement or OS permission change is added.

Root goes through the existing raw task dispatcher/license/native parent
scope. TrollStore TaskResult and raw script aliases bind the explicitly
supplied caller via the existing frame-request owner; no globally active
session is inferred. Settings are not image/frame publications, so stop
after response construction is still rejected before returning success.
Closed/stopped/run-changed owners cannot produce a late success. TLS owner
restoration and native parent restoration follow the existing adapters.

At most four setting observations are active. Each has a 500-ms child
deadline, shortened by an earlier parent, and shares parent cancellation and
output allowance. Main queue residence counts against the deadline; expired
queued native work is skipped. Actor/native stop is checked before sampling,
after sampling, after serialization and before returning the encoded body.
Session stop is checked on the owning caller around the main-queue operation;
it does not copy thread-local frame ownership onto main.

Synchronous dispatch and opaque getter/serializer calls are not hard-preempted.
If the main queue is blocked, the caller can wait beyond 500 ms before expired
work is serviced/skipped. No timeout latency or CPU/RSS guarantee is claimed.
There is no polling collector, observer, notification or cache added.

Existing bounded JSON output is reused. JSON is capped at 8 KiB, then base64
and wire envelope are checked against the shared native parent allowance.
Decode bounds raw input at 11,000 UTF-16 units and decoded JSON at 8 KiB;
schema/version are checked, including rejection of boolean version values.
Failure codes include `settings_busy`, `settings_timeout`,
`settings_cancelled`, `settings_response_too_large`, `settings_clock_invalid`,
`settings_failed`, `settings_invalid_response`, plus existing native/license/
caller errors. Failure decoding reuses S1's bounded legacy TaskResult
normalization, including `frame_cancelled`; the shared legacy parser remains
unchanged.

Legacy `device.info`, status/geometry/AX/OCR, hardware keys, play settings,
task IDs, helper allowlist and license policy are retained. A new exact reverse
layer supports historical whole-source guards for the eight affected routing/
bridge files. It verifies the full current hash, reverses only S2a hunks, and
checks the complete base hash. Earlier specs/hashes are untouched. Actual
Apple fixtures compile current source, including the new settings branch.

## Validation and outstanding gates

Windows x64/PowerShell, MSVC 19.29 via `vcvars64.bat`, `CXX=cl`,
`NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-s2a-check.cmd"`: settings checker, S1 checker, TrollStore
  frame checker and helper-child checker PASS. Settings core covers 100,000
  normalized boundary/agreement cases, 0/1, NaN/Inf/out-of-range, unsupported
  and changed observations, four-slot quota, exception unwind and 80,000
  concurrent admissions with zero final admissions.
- `& "$env:TEMP/ptios-s2a-o2.cmd"`: `CL=/O2` settings core/companion/source
  guards PASS, repeated after final policy/fixture refinements.
- `& "$env:TEMP/ptios-s2a-preprocess.cmd"`: JS syntax for six changed/new
  modules and macro/assert preprocessing for four native/fixture files PASS.
  Preprocessing is **not Objective-C++ compilation**.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **102/102 workflow-discovered local
  checkers PASS**, `TOTAL 102; failures: []` in `%TEMP%/ptios-a1-all.log`.
  The temporary runner excludes the public-key validator requiring separate
  arguments. Subsequent native/policy refinements received targeted settings
  and preprocessing checks. Apple-only branches still report NOT RUN.
- Git `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep,
  165 file-existence checks), without workflow dispatch or a YAML-parse claim.
- `git diff --check`, new-text whitespace/EOF and scope/base checks PASS.

**Q1 Apple NOT RUN here.** The new standalone fixture uses the current getter,
actual serializer, extracted current Root task25 branch and native parent
scope across main dispatch. It includes 0/1, invalid values, changing samples,
provider exceptions/missing screen, getter-only/no writes, typed unsupported
fields, injected Low Power inconsistency, admission/actor/parent stop,
deadline/output/exception unwind, Root captured sink, exact-command routing,
malformed/schema/version rejection and legacy cancellation decoding.

The current TrollStore harness includes the actual settings dispatcher and
tests TaskResult/raw alias caller ownership, absent brightness provider,
closed run, final-response stop, parent deadline, response faults, no image
charges and owner/admission restoration. These runtime cases are wired into
both safety workflows, but have not executed on Windows.

**Q2 Apple build/package NOT RUN; Q3 OUTSTANDING.** Getter behavior in
SpringBoard/headless streamd, actual display selection, OS restrictions,
auto-brightness/external changes, native cancellation latency and read-only
behavior still need comparison on authorized devices. No setter is advertised
or qualified. No independent iPhone acceptance is implied by Q0.

`test-host/DeviceSettings.js` is an opt-in observer for supported runtimes;
it writes only `qualification/testhost-device-settings.json` in its project.
The companion checks schema/units/ranges/unknown/unsupported/inconsistent
fields, forbids setter/device-verification claims, and keeps
PARTIAL/device_verified=false/qualification_complete=false. Its Node fault
fixture PASS is not device execution. The script was not run on a device.

## Changed files and handoff

New: shared policy/native sampler+codec, portable/Foundation/TrollStore
fixtures, read-only companion and companion fault test, checker, exact reverse
helper/spec and this handoff. Existing: eight routing/export/capability files,
historical loader hook, current TrollStore fixture extraction/entry, helper
scope probe dependency, two workflow checker commands, TestHost README and
roadmap. No old frozen specification is rewritten.

Final candidate has **16 tracked unstaged and 11 untracked files**, empty
index, unchanged HEAD/branch. Recommend review plus Apple fixtures/build on
the same candidate and authorized read-only device qualification. Keep S2a
IMPLEMENTED_UNREVIEWED; stop before S2b setters and before A2.

### Apple Q1 fixture lifecycle recovery (2026-12-26)

The user-reported native main-thread/budget assertion failure and the related
S2b1/L2 fixture audit are documented in
[Apple fixture main-run-loop recovery](icli-apple-fixture-main-run-loop-recovery.md).
Local 106/106 and focused /O2 regression PASS; Apple native remains NOT RUN.

## SDK v2 manual observation companion (S5f)

A separately prepared v2 DeviceSettings project now observes the typed v2 native payload and creates a versioned PARTIAL/FAIL report using create-exclusive managed storage. The historical v1 script and qualification remain intact; no independent device comparison or production promotion is claimed. See [S5f](js-sdk-v2-s5-testhost-observations.md).
