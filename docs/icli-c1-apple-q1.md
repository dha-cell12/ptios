# C1 Apple Q1 - Foundation / JavaScriptCore qualification

**Status: Apple Q1 fixture PASS reported in user-provided macOS log; exact SHA/run metadata not attached. Q2/Q3 NOT RUN.** Original harness candidate based on
`d082bfad38e9b19abc0014dc13a2c410b67c9bbc`, branch
`codex/consolidate-legacy-implementations`. This is test-harness work, not
C1c: production Root and TrollStore remain closed to clipboard metadata and
content access.

## Run exactly Q1

On macOS with Xcode Command Line Tools and Node.js, from the candidate checkout:

```sh
git rev-parse HEAD
sw_vers
uname -m
xcrun --sdk macosx --show-sdk-version
clang++ --version
node --version
CXX=clang++ node scripts/check-clipboard-metadata-safety.mjs --require-apple
```

The same entry point is wired to the isolated manual workflow
`.github/workflows/clipboard-apple-q1.yml` (one macOS job, no package matrix,
device, signing, deployment or write permission). GitHub requires a
`workflow_dispatch` workflow on its default branch before it can be manually
dispatched against the selected candidate branch. The checked default branch
is `new-codex`; its existing [Build workflow](https://raw.githubusercontent.com/dha-cell12/ptios/new-codex/.github/workflows/build.yml)
has push/PR triggers, not a manual Q1 selector. The feature branch's
StreamControl workflow also auto-triggers on changes under scripts, so pushing
a special feature branch is not a guaranteed Q1-only workaround. No verified
Q1-only dispatch path currently exists from the feature branch alone. Use a
macOS checkout, or deliberately register the dedicated workflow on the default
branch before running it. Do not merge source or rerun full Build/Stream CI
just to obtain Q1 evidence without deciding on that larger scope.

After the standalone workflow is available on GitHub, use **Actions >
Clipboard Apple Q1 > Run workflow**, select the candidate branch containing
this exact patch, or use an authenticated GitHub CLI:

```sh
gh workflow run clipboard-apple-q1.yml --ref codex/consolidate-legacy-implementations
```

Verify the run's SHA against the intended candidate commit. A workflow-only
registration does not itself publish or validate the candidate patch.

A non-macOS host running the strict command must exit 1 and print
`C1 Apple Q1 NOT RUN`, before creating a fixture or reporting a PASS.
The existing checker without the strict switch still runs portable Q0,
source/frozen-baseline checks and TestHost JS tests on Windows/Linux and on
macOS also runs the Apple fixtures. Non-macOS default execution explicitly
tests and reports refusal of strict Q1.

## What the Apple runner actually qualifies

1. C1a: compile and run the current native metadata adapter with fake board
   objects only, Foundation and CoreFoundation; ensure real main-thread
   transfer, no-policy/denial before probe, metadata-only allowlist, ABI,
   faults, concurrency, stop, output bounds and redaction.
2. C1b: compile and run the actual extracted Root/Troll JS bindings and
   owner/dispatcher code with Foundation, JavaScriptCore and production Root
   request/response/context sources. Use a fake default `UIPasteboard`
   factory as a trap; it must receive zero calls. The six closed
   capabilities must remain explicitly false. Exercise invalid request,
   caller identity, licensing, stop, limits and TLS/admission cleanup.
3. Preserve assertions (`-UNDEBUG`), warnings-as-errors, ARC exception cleanup
   and ASan/UBSan for both Apple fixtures. Sanitizer findings must fail, not
   recover silently. Both executables must exit zero and emit their own
   completion markers before the checker emits its aggregate Apple PASS.

For accepted Q1 evidence record the exact candidate SHA plus runner OS,
architecture, SDK and tool versions, both fixture completion markers
(`C1a Foundation passed:` and `C1b Foundation/JSCore passed:`) and the final
`C1 Apple Q1 PASS` marker, with a successful process/CI result. A Q0 PASS,
an Apple compile-only result, skipped job, timed-out/cancelled run or a
different SHA is not Q1 evidence. No actual OS clipboard is accessed by these
fixtures, and Q2 Apple iOS packages and Q3 real-device/foreground/privacy
qualification remain outstanding.

## Preparation applied

- Fixed two single-argument `assert` calls containing unparenthesized
  Objective-C literal/message commas in the C1a test.
- C1a fixture services the main run loop on the process main thread, joins
  its worker and prints completion only after assertions finish.
- C1b fake default board and explicit closed-capability contract assertions.
- Strict entry point and manual-only macOS workflow; existing general CI
  entry points remain unchanged.

## Local verification and remaining evidence

On Windows x64 with VS2019 Build Tools `cl` and Node 20.20.2:

- Node syntax check passed. Explicit strict invocation exited 1 with
  `C1 Apple Q1 NOT RUN` and no Apple PASS marker. Unknown option was rejected.
- Existing checker in default mode and with CL=/O2 passed its portable core,
  frozen/source boundary checks, TestHost JS and strict-host refusal tests.
  On both invocations Apple fixtures were explicitly skipped.
- Fresh 106/106 existing local workflow-derived checker suite passed on this
  candidate without retry. Log: `%TEMP%/ptios-c1-apple-q1-local-106.log`.
- Diff scope, whitespace, single-argument assert scan, manual-workflow shape
  and unchanged normal checker discovery passed. No GitHub runner parsed or
  executed the new workflow in this batch.

No macOS runner or Apple frameworks/Xcode are available through the attached
computer. The already-existing [StreamControl run 51850978751](https://github.com/dha-cell12/ptios/actions/runs/51850978751)
for the committed baseline d082bfad failed its native safety validation job
with exit 1; detailed logs require sign-in. Its failed checker and whether
it reached C1 are unverified. It is not accepted Q1 evidence for this patch.

At the original Windows preparation checkpoint Apple Q1 had not run;
no CI was dispatched, no device accessed, no production source, entitlement
or clipboard path changed, and this preparation was not committed or pushed.

## Subsequent macOS log evidence (user-provided)

The user's later CI log explicitly reports `C1 Apple Q1 PASS`: both macOS
Foundation/JSCore executables completed with sanitizers. The same log states
Q2 iOS builds and Q3 device qualification NOT RUN. This establishes a
reported successful Q1 fixture execution, even though a later history checker
failed the broader CI job. The supplied excerpt does not contain checked-out
SHA, run ID or complete OS/SDK/tool versions. Do not assign this marker to a
specific commit, infer a green overall job, or treat it as Q2/Q3 evidence.
No C1c work or production clipboard metadata/content access is enabled.
