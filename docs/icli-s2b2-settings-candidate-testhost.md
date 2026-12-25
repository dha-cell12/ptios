# S2b2 — separate, manually operated settings TestHost

2026-12-26. **IMPLEMENTED_UNREVIEWED — HARNESS SOURCE / APPLE AND DEVICE OUTSTANDING.**

Base `68a30615ca622955e03b848c6ad94d923994eea3`, branch
`codex/consolidate-legacy-implementations`, clean working tree/index at start.
The user requested continuation after S2b1. This implements the separate native
qualification harness; it does not establish earlier review PASS, device
qualification or permission to operate an unspecified phone. No CI rerun,
build install/launch, device change, commit or push was performed.

## Scope and isolation

The new `TLinkSettingsCandidate` app is an explicit variant of the existing
TestHost builder, selected only by `--settings-candidate`. It has a different
bundle (`com.tlinkauto.testhost.settingscandidate`), executable, display name
and artifact path. The default TestHost main/plist/runner remain unchanged.
Builder's default source list/flags/manifest/artifact names retain their
previous behavior. No Root/streamd JS/task setter or helper allowlist is added.

The builder generates a **renamed temporary copy** of the current native
candidate. Only its qualification provider is connected to the dedicated UI's
confirmed call scope; C++ backend/fault types, ObjC protocol and public function
symbols are renamed so they cannot override the actual production translation
unit. Both copies are linked into the lab app. Production native source is
read without modification, its literal false qualification gate remains intact,
and the lab verifies a production-denial receipt before invoking the test copy.

The generated copy requires `TH_SETTINGS_CANDIDATE_APP`; the macro is supplied
only by the explicit separate build, and has no effect on the actual production
gate. Neither production Makefile nor default TestHost imports the test bridge.
Manifest hashes identify the canonical native source and generated copy;
unexpected changes to the literal gate cause generation to fail for review.
This is a test harness, not a release-qualification override or a new runtime
configuration switch. No new framework privilege/entitlement, URL scheme,
network endpoint, background collector or remote mutation path is introduced.

## Manual workflow and lifecycle

The initial screen has no automatic snapshot, mutation or restore. Controls
require the correct lab bundle/manifest/SDK variant, an active foreground scene
on the primary screen and an authorization switch. The source validates variant
and permission metadata; this check is not binary attestation.

1. Authorize use of the lab device, then confirm snapshot capture. Two stable,
   finite UIKit observations capture original brightness. Starting a new run
   explicitly warns that the one local report will be replaced.
2. Choose target in [0.1,0.9], at least 0.02 from original, and confirm a single
   change showing expected/target values. This safe UI range does not clamp a
   later restore of an original at 0 or 1.
3. Current value must still match the snapshot. Save the intent journal
   successfully before entering native code; otherwise refuse without a setter.
   Candidate execution uses explicit parent budget and a pinned controller/
   generation actor callback. Only that synchronous call scope enables the
   renamed test provider.
4. Valid matched receipt plus a fresh agreeing UIKit observer can establish
   a pending conditional restore, not independent device verification. Restore
   requires another confirmation, durable intent and a fresh current-value
   check. No retry or automatic cleanup write occurs.
5. Compare OS controls/physical output separately and record at most an operator
   declaration. It is labelled unverified and never changes qualification flags.
   Opening Control Center disarms the run; restore after returning requires
   authorization again and still refuses changed values.
6. Export the report before a new run. Closing the run performs no setting
   write and retains any manual-attention indication. Relaunch does not adopt
   restoration authority from a report file.

Portable coordinator policy is main-thread owned, uses unique instance scope
plus monotonic generation tickets, and refuses cross-controller or stale
confirmations. Missing durable intent, consent or foreground prevents begin.
Generation/owner exhaustion fails closed. A matched mutation moves to owned
state; a matched conditional restore moves to `restored_reported`. Inconsistent,
malformed, missing, revoked or uncertain attempted outcomes lose automatic
restore authority and need manual review. An observed external change is
preserved; a coincidental return to the old value does not resurrect a stale
ticket or restore right. No state transition sets device_verified true.

This uses S2b1's same-object, at-most-once candidate with pre-queue admission,
parent deadline/output and stop checks. Main queue/opaque UIKit calls are not
hard-preempted. Session source here is the foreground TestHost controller, not
a SpringBoard/streamd script run. Actual public routing/receipt integration and
their owner/run/epoch commit semantics have not been implemented by this batch.

## Journal and evidence limitations

Only `Documents/SettingsCandidate/latest.json` in the lab app's sandbox is
written. It is at most 32 KiB, with a fixed path, symlink checks for the report
directory/file, no arbitrary path input, and Foundation atomic replacement.
There is no fsync/power-loss guarantee or general adversarial-filesystem claim.
An intent is saved before each attempt, stale corresponding receipt is removed,
and an epoch is recorded. A killed process can leave pending intent/unknown
outcome; this must not be interpreted as no side effect.

After receipt handling, state is updated in RAM before saving evidence. A save
failure blocks additional mutations and is visible in UI; retry-save does not
call a setter. Backgrounding/disconnect only revoke consent/tickets and save
metadata. An ambiguous attempt has no automatic restore. The single latest
file can be explicitly replaced by a new run after warning; export earlier
evidence first. Disk state is never trusted as a resumable mutation lease.

The report records original/intent, typed receipts, build source/digest/SDK,
iOS version, declared observation and a separate getter pair. It always says
PARTIAL, device_verified=false, qualification_complete=false,
production_write_supported=false, root_runtime_qualified=false,
streamd_runtime_qualified=false. Same-getter read-back, UI declaration, source
hash or simulator results are not independent physical/device/runtime proof.

The offline validator enforces report/receipt schema, source/OS provenance,
typed booleans, attempted/accepted uncertainty, owned restore and observer
consistency. It rejects over-32-KiB/nonfinite/duplicate-key input and fabricated
qualification claims. A valid report yields only PARTIAL with
eligible_for_production=false, current-source-match and pending/manual-attention
flags. Build/operator metadata are not independently authenticated.

## Build, wiring and local evidence

Explicit commands on a macOS/Xcode host (not executed here):

```sh
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphoneos
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphonesimulator
python3 scripts/validate_settings_candidate_report.py exported-report.json
```

Artifacts are `test-host/build/settings-candidate/<sdk>/TLinkSettingsCandidate.ipa`
or `TLinkSettingsCandidate-simulator.zip`, plus TestHostBuildInfo.json. Builder
refuses an output directory whose existing metadata identifies another or
unknown variant; default and candidate outputs must remain separate. Builder
compiles/signs/packages only, never installs/launches. It adds no entitlement or
provisioning profile. Workflow TestHost gains boolean input `settings_candidate`
(default false) and a separate conditional package job; regular package behavior
is retained. Its portable step and both production safety workflows invoke the
new Q0 checker. No workflow was dispatched.

Windows x64 / MSVC 19.29 with vcvars64.bat, CXX=cl,
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-s2b2-check.cmd"`: new policy/7 Python tests and existing
  TestHost state/25 runner+package/Smart Wait tests PASS. Policy tests include
  100,000 consent/journal/set/restore cycles, 80,000 independent concurrent
  controller lifecycles, unique owner/epoch isolation, stale/revoked tickets,
  no begin without saved intent, no inferred ownership after uncertainty,
  external-change preservation and counter faults. These are models, not UI.
- `& "$env:TEMP/ptios-s2b2-o2.cmd"`: optimized policy and Python package/report
  checks PASS. Compiler-stub packaging tests distinguish default/candidate
  bundle, flags, source lists and archives; generated source is verified while
  production bytes remain unchanged. Cross-variant output collisions are refused
  in both directions. Stub artifacts are not Apple binaries.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **104/104 workflow-discovered local
  checkers PASS**, `TOTAL 104; failures: []` copied to `%TEMP%/ptios-s2b2-all.log`.
  The temporary runner excludes the public-key validator needing arguments.
  Later UI/validator refinements receive targeted new-checker/preprocessing
  validation; Apple-only branches remain NOT RUN.
- Git `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep,
  165 file-existence checks). This does not establish workflow execution.
- `& "$env:TEMP/ptios-s2b2-preprocess.cmd"`: Python syntax and MSVC macro
  preprocessing PASS. Bridge preprocessing refuses missing/zero candidate macro.
  This is not UIKit compilation.
- Final scope: six tracked files modified and nine new source/docs/test files;
  whitespace/EOF checks PASS, index empty, base HEAD unchanged. Production
  source, default TestHost main/plist/runner and frozen specs remain untouched.

**Q1/Q2 NOT RUN:** no UIKit app compilation, simulator launch, native UI/runtime
file-failure/lifecycle exercise or Apple package/signature validation occurred
on Windows. Python compiler/signing stubs do not satisfy those gates. The
optional packaging job is wiring only, not a successful run.

**Q3 OUTSTANDING:** no phone/device authorization target was provided or used.
Physical brightness, auto-brightness/OS restrictions, foreground change,
uncertain effect/restoration, UI layout, process termination/journal behavior
and latency need actual authorized validation. The UIScreen guard is not atomic
OS compare/exchange and cannot exclude an external change in the final read/
write gap. This harness only exercises a foreground app; even successful lab
observations cannot qualify SpringBoard or headless streamd behavior by proxy.

## Checkpoint

New source: dedicated UI/bridge/policy, isolated source generator, offline
validator, policy/Python tests and checker. Existing edits: backward-compatible
builder variant, three workflow files, TestHost README and roadmap. Production
native/settings/task/bridge code, Makefiles, default TestHost main/plist/runner
and frozen specs/oracles are preserved.

Keep S2b2 IMPLEMENTED_UNREVIEWED — HARNESS SOURCE ONLY. S2b still has no release
PASS: Apple/device evidence and reviewed caller-bound public integration remain
required. Production mutation capability stays closed; A2 has not started.
