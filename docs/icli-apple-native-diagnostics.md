# Apple native checker batch diagnostics

2026-12-26. **Opt-in checker diagnostics; not Apple build/device qualification.**
The ordinary Root/StreamControl validation commands, triggers and build
gates remain intact. The batch separately runs each declared checker,
collects failures instead of stopping at the first one, and returns nonzero
if any checker failed, timed out, or did not run. No production package,
installation, signing, device operation or release is performed.

## Next failing run on the existing feature branch

The current feature branch StreamControl workflow has an optional
**after-validation-failure** diagnostic step. No default-branch merge or new
workflow registration is required for this particular route.

1. In the GitHub repository, open **Settings > Secrets and variables >
   Actions > Variables** and create repository variable
   `PTIOS_APPLE_NATIVE_DIAGNOSTICS` with value `true`.
2. Commit/push the candidate containing the opt-in addition on the existing
   feature branch (the user chooses if/when to push).
3. The normal StreamControl validation still runs exactly as before. Only
   if its sanity-check step actually fails does the opt-in batch rerun all
   declared independent checkers. In the failed job, consult the diagnostic
   summary and the `apple-native-diagnostics-<sha>-<attempt>` artifact.
4. Remove the variable or set it to `false` after troubleshooting to avoid
   the extra macOS time on future failures.

The optional step does not execute if the original sanity-check step
succeeds, did not run, or the variable is absent/false. No
`continue-on-error` is used. The original check's failure remains the
job's failure even if the diagnostic batch passes; package build still
depends on successful validation. No variable was set by the agent.
The additional step is only in StreamControl, whose batch includes the
Root checkers too, to avoid redundant diagnostics in two workflows.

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
`--timeout-seconds 60..1800` can be adjusted for a particular host.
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

The existing StreamControl opt-in route above is a separate way to collect
failures on the feature branch without waiting for manual registration.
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
No Apple checkers were executed by this synthetic test. Existing
StreamControl workflow text is identical to its previous version when
removing only the explicit validation step ID and appended opt-in steps;
same triggers, same native checks, same build dependency. No Actions service
parsed/executed the new steps in this batch. Actual Apple batch is NOT RUN.
