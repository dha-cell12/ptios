# Apple native checker batch diagnostics

2026-12-26. **Automatic checker diagnostics after StreamControl validation failure; not Apple build/device qualification.**
The ordinary Root/StreamControl validation commands, triggers and build
gates remain intact. The batch separately runs each declared checker,
collects failures instead of stopping at the first one, and returns nonzero
if any checker failed, timed out, or did not run. No production package,
installation, signing, device operation or release is performed.

## Next failing run on the existing feature branch

The current feature branch StreamControl workflow automatically collects
diagnostics **after an actual sanity-check failure**, unless explicitly
disabled. No default-branch merge, new workflow registration or repository
variable setup is required for this particular route.

1. Commit/push the candidate containing this addition on the existing feature
   branch (the user chooses if/when to push).
2. The normal StreamControl validation still runs exactly as before. Only if
   its sanity-check step actually fails does the batch rerun the independent
   checkers. In the failed job, consult the diagnostic summary and the
   `apple-native-diagnostics-<sha>-<attempt>` artifact.
3. To avoid extra macOS time on failures, set repository variable
   `PTIOS_APPLE_NATIVE_DIAGNOSTICS=false` in GitHub **Settings > Secrets and
   variables > Actions > Variables**. Absent or `true` leaves diagnostics enabled.

The step runs on the existing macOS validation job, with a 20-minute overall
diagnostic budget (including preflight) and 25-minute Actions step hard
timeout. The normal per-check limit is six minutes. If the overall budget is
exhausted while a checker is active, that checker times out; queued checks
are reported NOT_RUN, keeping the aggregate nonzero. The remaining time before
the Actions hard timeout allows summary generation and log collection. If
the hard timeout interrupts finalization, the job summary explicitly says
the uploaded logs are partial and unreported checkers are not PASS. No
`continue-on-error` is used. The original sanity failure remains the job's
failure even if diagnostics pass; package build still needs successful
validation. No variable was set by the agent. The additional step is only in
StreamControl, whose batch includes Root checkers too.

The earlier opt-in version was skipped in public runs #457 and #458 despite
failed sanity validation; both had zero artifacts. This default-after-failure
version is a local candidate change addressing that friction; it has not been
dispatched or executed on Apple by the agent.

## Standalone macOS command

From the exact candidate checkout on a macOS machine/runner with Xcode,
Node.js, Python 3 and Git:

```sh
node scripts/run-apple-native-diagnostics.mjs --list
node scripts/run-apple-native-diagnostics.mjs --jobs 2 --timeout-seconds 360
```

`--list` works on any host and does not run checkers. The actual batch
requires Darwin and preflights the Git revision, OS, SDK, Xcode-selected
clang++, Python and a real ARC/Foundation/JavaScriptCore/ASan/UBSan probe
compiled and executed with the SDK. If unavailable, no checks are
reported successful. Non-macOS real execution exits 1 (NOT RUN). Supply
`--out /existing/parent/new-directory` to select a new, not already
existing report directory; otherwise a unique OS temp directory is printed.

Default runner uses two concurrent workers and a separate six-minute
timeout for each checker; `--jobs 1..4` and
`--timeout-seconds 60..1800` can be adjusted for a particular host. Optional
`--total-timeout-seconds 60..21600` bounds the complete diagnostic execution
including preflight. The standalone command remains unlimited overall unless
this option is supplied. The StreamControl failure step supplies 1200 seconds.
On Darwin a timed-out checker process group is terminated, including
compiler/subprocess children, before other checkers continue. All logs
are kept separately; summary JSON and Markdown include the checked SHA,
toolchain, status, duration, code/signal and per-check notes. Failures
also print a log tail. The process exits nonzero if any result is
FAIL, TIMEOUT or NOT_RUN. OK means a checker exited successfully;
portable/static checkers remain portable/static, not independent Apple
or real-device qualification.

The manifest currently discovers 106 unique bare checker commands from
Root/StreamControl `validate` jobs and the TestHost `portable` job,
deduplicating shared checks and using the clipboard strict Apple flag
where supported. Endpoint-argument public-key/package/deploy steps are
not part of this scope. Unsupported non-bare checker declarations are
reported NOT_RUN, not silently treated as success. The known checker
Apple-host-skip output is treated as NOT_RUN for scripts whose Apple path
was detected. The batch cannot guarantee every individual inner assertion
runs after a fatal inner error; it runs each separate top-level checker
and records that checker's failure. An outer runner cancellation or six-hour
Actions job limit may still interrupt a run; missing results are not PASS.

## Standalone Actions workflow

`.github/workflows/apple-native-diagnostics.yml` is manual-only,
one macOS job, read-only contents permission, no build matrix and uploads
logs even when the diagnostic command fails. This new workflow must first
be registered on the repo's default branch (`new-codex`) for GitHub
`workflow_dispatch` availability; pushing the feature branch alone is
not guaranteed to expose the Run workflow button. See
[GitHub manual workflow rules](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/manually-run-a-workflow).
No changes to default branch were made.

After intentionally registering the workflow and publishing the intended
candidate branch, use **Actions > Apple Native Diagnostics (collect all) >
Run workflow**, select the candidate branch, or use an authenticated CLI:

```sh
gh workflow run apple-native-diagnostics.yml --ref codex/consolidate-legacy-implementations
```

The automatic StreamControl after-failure route above is a separate way to
collect failures on the feature branch without waiting for manual registration.
The direct macOS command is also independent of Actions. Check report SHA
against the exact candidate and never use a portable-only result as Q1.

## Validation of runner, not Apple runtime

Windows/Node 20.20.2: manifest lists 106 checkers and 0 unsupported
declarations; strict real execution returns NOT RUN/exit 1 before creating
reports. The synthetic unit runner executed successful child, exit 7,
individual timeout, unexpected Apple skip, missing executable, and a
subsequent successful child; verified log capture, summary and nonzero
aggregate. Run it locally with
`node test/apple-native-diagnostics-runner-test.mjs`.
The synthetic follow-up also verifies the overall deadline, active TIMEOUT,
queued NOT_RUN, nonzero summary, the default-on-failure/explicit opt-out
condition and production build dependency. No Apple checkers were executed by
this synthetic test. The existing StreamControl triggers, normal validation
step and build dependency remain identical. No Actions service parsed or
executed the new automatic steps in this batch. Actual Apple batch is NOT RUN.

## SDK-preflight repair after run #459

The user's artifact from public StreamControl run
[#459](https://github.com/dha-cell12/ptios/actions/runs/51869738720)
identified exact candidate c2faab74afde4dc0b777d304606ab87f0b977b46, macOS
(Darwin arm64), Xcode 26.6 / SDK 26.5 and Clang 21.0.0. The automatic
after-failure collection, summary and upload steps executed; the artifact's
preflight failed with Foundation/Foundation.h not found before spawning any
checker. Its counts were 0 OK, 0 FAIL, 0 TIMEOUT, 106 NOT_RUN, exit 1. Thus it
does not establish any further checker failures or successes. The original
sanity step's reported L2a compiler errors are independent of this preflight
failure.

The preflight had found the absolute Xcode clang++ and macOS SDK using xcrun,
but invoked that absolute compiler without a sysroot. The corrected runner
uses the absolute macOS SDK path returned by xcrun (not an ambient iPhone SDK),
pins SDKROOT and CXX in the environment for every child, and removes conflicting
other-platform deployment-target variables from that local environment copy.
It runs the same real ARC/Foundation/JSCore/ASan/UBSan SDK probe twice:
first with explicit -isysroot, then using only SDKROOT, as existing checker
scripts do. Both must compile, link and exit successfully. A missing SDK or
failure of either preflight still marks all declared checkers NOT_RUN and the
aggregate exits nonzero. No check is skipped to claim success.

The synthetic runner regression invokes the actual preflight orchestrator with
a command double, verifies xcrun macOS discovery, both compiler argument
lists and both execution calls, rejects failed compilation before execution,
and launches a real child to check the selected SDKROOT/CXX values were
forwarded and the old iPhone deployment target removed. It also retains
failure/timeout/skip/nonzero-report coverage. Windows synthetic PASS, 106
unique manifest entries and zero unsupported declarations, and real Windows
Apple runner refusal exit 1. Apple execution of the repaired preflight is
NOT RUN here. Existing automatic-after-sanity-failure logic, 20-minute
overall budget and 25-minute hard limit are unchanged.

Clang's Darwin driver derives a default -isysroot from the absolute, existing
SDKROOT path when no explicit sysroot is supplied; see
[LLVM Darwin toolchain source](https://github.com/llvm/llvm-project/blob/main/clang/lib/Driver/ToolChains/Darwin.cpp).
The extra environment-only real probe ensures the selected Apple toolchain
actually honors that configuration before the batch proceeds.
