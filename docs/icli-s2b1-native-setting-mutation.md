# S2b1 — native brightness mutation candidate

2026-12-26. **IMPLEMENTED_UNREVIEWED — CANDIDATE ONLY / PRODUCTION GATE CLOSED.**

S2a was staged when this turn began and was committed by the user during
inspection as `7125c82397d067b03d0b0cc57e3db1d94636fdf5`. This batch uses that
commit as its base, on `codex/consolidate-legacy-implementations`, with a clean
working tree/index before its first edit. The agent did not stage, commit,
push, rerun CI or operate a device. S2a review/Apple/device PASS is not implied.

This is the native implementation/checkpoint for S2b, **not completion of the
S2b exit gate**. Roadmap requires read-back and device qualification before a
setter is advertised supported. Those prerequisites are absent. Production
qualification is therefore a literal false, with no caller option, preference,
environment variable or build-flag override. No JS method, raw task, helper
allowlist entry or remote endpoint is added. `device.settings()` continues to
advertise `writeSupported:false`; its existing handler and sampler are intact.

## Native candidate and request

`TLinkSettingMutationCapabilities()` describes the candidate and fixed denial.
`TLinkRunSettingMutation(request, actorStopped)` is an internal ObjC++ entry,
compiled into Root and streamd. It requires a current native parent budget and
an explicit nonempty actor-stop callback. The callback must be thread-safe and
bind a caller identity retained for the entire synchronous call. The module
does not infer or authenticate a session/run from global active state. Public
caller/run binding remains part of future integration, not a claim of S2b1.

Allowed keys are `setting`, `action`, `value`, `expectedValue`, optional
`tolerance` and `timeoutMs`. Action must be explicitly `set` or `restore`.
Brightness/absolute-volume values are finite normalized numbers in [0,1],
with booleans rejected. Rotation/Low Power require actual booleans. Unknown
keys, including `qualified`/force-style overrides, and invalid setting/action
strings are rejected. Names/keys are bounded. Timezone content is not accepted.

Read-back tolerance defaults to 0.01, allowed [0.000001, 0.02]. Timeout is a
strict integer, default 500 ms, allowed [50,1000]; boolean/fractional and
out-of-range values fail, including decimal fractions rounded by double.

| Setting | Native candidate | Production / public activation |
| --- | --- | --- |
| brightness | `UIScreen.mainScreen` getter/setter with conditional guard/read-back | Qualification denied; no UI access or write |
| absolute volume | No backend | Unsupported; hardware keys unchanged |
| rotation lock | No backend | Unsupported; no orientation inference |
| Low Power | Read-only | Mutation refused |
| timezone | No content accepted | Mutation unavailable |

Missing parent/actor context is refused. A valid production brightness request
returns `device_qualification_pending`, without joining main, querying a screen
or invoking a setter. Code support is not a device qualification record.

## Conditional attempt and result semantics

In the fixture-enabled candidate path, a single process-wide lease is acquired
**before** synchronous main dispatch and retained through result preparation.
One pending/active attempt is allowed; contenders return busy without joining
main. Reentry also fails busy. Root/streamd are separate processes; this does
not establish a cross-process or OS-wide setting lock.

The same retained primary screen object is used for the operation. Two valid
pre-read values must agree within fixed normalized guard tolerance 0.000001,
and the last must match the caller's `expectedValue` within that tolerance.
Observed drift or precondition mismatch refuses before invoking a setter.
The setter is called at most once. Two valid post-read values must agree and
the last must match the requested value within the chosen read-back tolerance.

The result distinguishes:

- `attempted`: invocation began; even a throwing setter may already have
  changed state. `mayHaveChanged` remains true after any invocation.
- `accepted`: the setter returned normally; this alone does not establish
  an effective change. Ignored/restricted writes can produce read-back mismatch.
- `readbackMatched`: bounded getter observations matched the target. This
  remains separate from `verified:false` / `deviceQualified:false`.
- provider failure, precondition mismatch, external change before/after the
  attempt, uncertain write, missing/invalid read-back, mismatch, busy, unsupported,
  cancellation/deadline/output limits before or after invocation.

`restore` is another explicit conditional request: caller supplies the saved
original value as `value` and the last accepted observation as `expectedValue`.
It does not grant a cleanup bypass. A changed current value refuses restore;
no retry or automatic rollback is performed. Failure after an attempt does not
silently restore a stale snapshot or claim the setting was unchanged.

This guard is **not an atomic OS compare/exchange**. An external change in the
gap after the final pre-read cannot be excluded by UIScreen's API. Agreement
of two samples does not prove no intermediate change. This limitation, actual
display selection, auto-brightness/OS restrictions and safe restoration need
device qualification before public activation.

## Budget, receipts and lifecycle limits

The child native budget inherits earlier parent deadline/cancellation/output;
actor and native stop are checked before sampling, between reads, immediately
before and after the invocation, and after read-back. An expired queued request
is skipped/reported without invoking a setter. Synchronous queue residence and
opaque getter/setter calls cannot be hard-preempted; a caller can wait beyond
its deadline for main to become available, while holding the single lease.

Four KiB of output allowance is checked before any attempt; it is headroom,
not a transport reservation. Receipt schema is
`device_setting_mutation_candidate_v1`, with fixed status/warning strings,
bounded scalar observations, monotonic observation time, `atomic:false`,
`automaticRestore:false`, `deliveryGuaranteed:false`. No paths, arbitrary
input strings, exception text, identifiers or user content are echoed/logged.

A cancellation/timeout/output limit after invocation reports an after-attempt
status and retains accepted/uncertainty facts. No late success or automatic
second write is generated in that path. Allocation or future transport failure
can still prevent receipt delivery after a side effect. The native candidate
does not promise transactional mutation+ACK. Public routing must solve
caller/run/epoch binding and this receipt/commit boundary before activation;
existing frame publication exceptions are not expanded by this batch.

The backend converts ObjC provider/actor exceptions into contained C++ failures
so request state and admission unwind stay inside the main operation. There
are no timers, polling collectors, audio-session operations, new entitlements,
preference writes, rotation controls or Low Power/timezone setters.

## Evidence and outstanding work

Windows x64/PowerShell, MSVC 19.29 via `vcvars64.bat`, `CXX=cl`,
`NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-s2b-check.cmd"`: new checker, S2a and TrollStore frame
  core/guards PASS. New core covers 100,000 conditional set/restore cycles,
  invalid/unqualified/unsupported denial, observed external changes,
  accepted/read-back mismatch, setter/provider faults before/after effect,
  eight pre/post-invocation cancellation/deadline/output checkpoints and
  80,000 concurrent admissions, with zero final admissions. Simulated backend.
- `& "$env:TEMP/ptios-s2b-o2.cmd"`: `/O2` new core/source guards PASS, repeated
  after pre-queue admission refinement.
- `& "$env:TEMP/ptios-s2b-preprocess.cmd"`: four JS syntax checks and
  macro/assert preprocessing of native header/implementation/fixture PASS.
  This is not Apple compilation or Foundation runtime evidence.
- Full workflow-discovered local run: 103 checkers, 102 process PASS and one
  D1 mutation-refusal assertion failed solely because the new Makefile guard's
  error label omitted `D1 adapter`. The guard still rejected the mutation.
  The label was corrected; `& "$env:TEMP/ptios-s2b-final.cmd"` reran D1, the
  mutation checker and Rootless staging/guards PASS. Combined result is
  **103/103**, not a retry-free full run. Log `%TEMP%/ptios-a1-all.log` retains
  the initial failure. Public-key validation requiring separate arguments is
  excluded by that temporary runner.
- Git `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep,
  165 file-existence checks), without CI execution or a YAML parse claim.
- Whitespace/EOF, base/index/scope and unchanged predecessor specifications
  are checked at handoff.

**Q1 NOT RUN on Windows.** The Foundation fixture links the exact production
translation unit and tests its denial even when a separate fixture candidate
is enabled. That separate current-source copy renames symbols/types and
injects only its qualification provider, preventing an override of production
code. Fake UIScreen tests getter/setter/main-parent transfer, strict input,
pre/post-effect faults, uncertain/read-back outcomes, reentry, conditional
restore refusal, post-attempt cancellation/output, queued admission bounds
and no admission leaks. These are provider doubles, not actual UIKit changes.

**Q2 Apple build/package NOT RUN. Q3 OUTSTANDING.** No real screen/setting
was changed or qualified. Remaining S2b work includes review, Apple compilation
and fixtures, an explicitly authorized native TestHost/device qualification
target with independent observation/safe restoration, and then public
caller-bound routing/receipt integration if its gates are met. No bypass or
production enablement is provided to simulate those prerequisites. S2b2 and
A2 have not been started by this source checkpoint.

## Files and preservation

New shared core/native declaration+implementation, portable/Foundation tests,
checker, two-Makefile reverse helper/spec and this handoff. Existing edits are
two Makefile source-list additions, exact historical loader hooks, two workflow
checker commands and the roadmap. Reverse helpers verify complete current/base
hashes and remove only the declared new source-list line. No previous
specification/hash/oracle is rewritten, and actual fixtures compile current
native code rather than a restored historical source.

S2a routing/sampler/codec/export/companion files remain unchanged relative to
base. Final candidate: seven tracked unstaged files, nine untracked files,
empty index, unchanged base HEAD/branch. Keep S2b1 IMPLEMENTED_UNREVIEWED and
production write capability closed; do not mark S2b release/device verified.

### Apple Clang timeout parser warning fix - 2026-12-26

User-reported macOS CI failure: `-Werror,-Wmisleading-indentation` in both
`shared/TLinkSettingMutationNative.mm:39-40` and generated
`SettingMutationUnderTest.inc:34-35`. The compiler sees a multiline
unbraced rejecting `if` followed by `return false;request.timeoutMs=...`
on the same line. Generated code is extracted from the current production
source, so it reports the same source issue twice; it is not a separate
implementation or a native main-run-loop failure.

On base `acf87682302298f8e4f60dc33d00cde3e63b5882`, branch
`codex/consolidate-legacy-implementations`:

- Only the original timeout block's braces/whitespace change in production.
  The rejecting branch remains before the assignment; numeric type/non-bool,
  finite, inclusive 50..1000, integral double and exact NSNumber comparison
  predicates, assignment, absent default, `request.valid()`, and all gates
  remain as before. No warning flag has been disabled.
- The checker now asserts the exact braced timeout rejection and subsequent
  assignment in both the production text and its measured extraction before
  generating the include. Old source was verified rejected; current source
  and extraction accepted. No generated include is checked in or edited.
- The Apple fixture adds direct current-parser tests for omission (500),
  accepted 50/1000/50.0/exact decimal, and rejected out-of-range, fractional,
  bool, non-finite, non-number and high-precision non-integral decimal inputs.
  Reject paths leave a sentinel timeout unassigned; no provider calls or
  writes occur in those cases. The production write gate remains false.

A targeted token scan inspected 995 tracked active C/C++/Objective-C/Logos
sources (excluding frozen fixture snapshots and third-party/frameworks) for
multiline unbraced control tails before the next statement and misleadingly
indented next-line statements. The reported block was the only exact
multiline-condition/same-line tail in the initial relevant 804-file scope;
after correction no matching suspect remained in the expanded active scan.
Macro-continuation false positives were not changed. This source heuristic
does not replace Apple Clang or claim all warning classes are eliminated.
78 checker scripts containing Werror and Apple-oriented source/framework
references were identified; existing compiler settings remain intact.

**Local verification:** Windows x64 with VS2019 cl, Node 20.20.2. Node
syntax, old/new source guard, extraction, whitespace and production
brace-only token comparison PASS. Fresh full 106/106 local checker
regression PASS without retries (log
`%TEMP%/ptios-s2b1-timeout-werror-local-106.log`). Standalone S2b1 /O2 PASS,
exit 0. A local clang++ was not present in PATH or the checked LLVM/Visual
Studio locations and no Apple SDK was available, so actual Apple compiler
and new parser-only Foundation test results are **NOT RUN** on this host.
The next verification is the existing macOS entry point:

```sh
node scripts/check-setting-mutation-safety.mjs
```

Require actual S2b1 Foundation completion marker and successful exit on the
fixed candidate, with `-Werror` still active. No Q2/Q3 or production write
qualification is inferred. No CI dispatched, commit, push or device action.

### Timeout decimal parser recovery and batch diagnostics - 2026-12-26

CI now reached the S2b1 runtime fixture after the Clang brace fix, then aborted
on `!TLinkMutationParse(request,parsed)&&parsed.timeoutMs==777` in
`timeoutParseCases`. The combined assertion and unlabeled loop do not establish
which value, return result or post-state differed. On the old source
`2b02a035b39c72a9acd78efc0a4ec9e53b1e2cb7`, 49/1001/50.5, bool, nonfinite
and string have individual guards before timeout assignment. The principal
suspect is the high-precision decimal fraction: Python Decimal independently
confirmed `50.000000000000000000001 != 50` as decimal but double compares equal
at 50.0. Comparable near-boundary level/tolerance values show the same
precision collision. This is evidence of the binary conversion hazard, not a
reproduction of the Apple NSNumber compare implementation or the exact CI case.
The original documented timeout contract explicitly excludes such rounded
fractions; weakening that test is not a valid fix.

Parser now uses canonical decimal bounds and NSDecimalCompare for
NSDecimalNumber. NaN is rejected directly before binary conversion;
normalized level and documented [0.000001,0.02] tolerance bounds are checked
in the decimal domain too; exact tolerance endpoints map to their canonical
binary constants. The normal non-decimal NSNumber comparisons, boolean
rejection, binary finite/range/integer checks and mutation policy are retained.
See [Apple Decimal precision](https://developer.apple.com/documentation/Foundation/NSDecimalNumber)
and [decimal comparison](https://developer.apple.com/documentation/foundation/nsdecimalcompare%28_%3A_%3A%29).

Parse uses a fresh Request candidate (defaults 500 ms / 0.01), then publishes
only after valid. Returning false leaves the caller's entire prior Request
unchanged; successful reuse cannot retain omitted stale timeout/tolerance
values. The previous production caller already started with a fresh Request.
The literal false production write gate and no provider-before-qualification
behavior are unchanged.

The fixture retains the actual extracted parser and existing bad-request receipt
cases, adds 28 labeled parser-only cases (default reuse, exact valid boundaries,
non-NSNumber/bool/NaN/Inf/range/fraction, rounded decimal timeout/level/tolerance
and late invalid request), and counts every mismatch before assertion. Any
failure reports input field/label/class/value, binary and decimal representations
where available, return/exception state, and full pre/post/expected Request.
Fake provider probe/read/write counts must remain zero.

The parser, guard, fixture, runner and manual diagnostic workflow were committed
externally by the user while work was underway in
`a38044e2233bfd2c5446e569078b952e359d1942`, branch
`codex/consolidate-legacy-implementations`. The later opted-in existing
StreamControl workflow addition and handoff are separate working-tree edits.
See [Apple checker batch diagnostics](icli-apple-native-diagnostics.md) for the
direct macOS command, feature-branch troubleshooting and default-branch
registration caveat. The original opt-in was later changed to automatic on
sanity failure with an explicit opt-out and overall time budget; see that
handoff for current behavior. The normal production gate/triggers are retained.

Local Windows validation: S2b1 default and /O2 portable/checker extraction PASS;
fresh full **106/106 local checkers PASS**, exit 0 without retry after the
parser/diagnostic and opt-in changes. Log
`%TEMP%/ptios-s2b1-decimal-diagnostics-local-106.log`. Batch synthetic runner
failure/timeout/skip/launch/continue/report tests and non-macOS strict refusal
PASS. Apple Foundation execution of the new parser cases and the actual macOS
batch remain **NOT RUN**; the exact original failing input is still unverified.
Require the S2b1 Foundation marker, parser case summary with zero failures and
successful exit on the candidate Apple runner. No agent commit, push, CI
dispatch, device operation or qualification occurred.
