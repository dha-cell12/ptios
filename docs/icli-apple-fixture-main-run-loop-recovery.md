# Apple Foundation fixture main-thread lifecycle recovery (S2 / L2)

2026-12-26. **Local regression PASS - APPLE NATIVE NOT RUN.** Candidate based
on `3f746a705c1eaab906c6dec272baca32cafe7302` on branch
`codex/consolidate-legacy-implementations`. G1 and prior C1 Apple Q1 work
are already present in this base; their source/checkers are unchanged here.

## Reported failure and root cause

The user reported S2a portable/qualification companion PASS and then
`+[UIScreen mainScreen]` aborting at device-settings-runtime-test.mm:15
with `[NSThread isMainThread]&&TLinkCurrentNativeBudget()` false. Node on
the macOS runner reports SIGABRT and null exit status, not a JS syntax
or portable brightness failure. The combined assertion alone cannot
distinguish which operand was false.

As with the earlier G1 failure, the command-line fixture submitted work from
a worker and invoked detached `dispatch_main` on its process main thread.
Darwin libdispatch may drain pending callbacks, exit that thread, and clear
the main queue's thread-bound flag; servicing its queue thereafter is not
a guarantee of the original main thread. See [Apple libdispatch source](https://github.com/apple-oss-distributions/libdispatch/blob/main/src/queue.c#L7845-L7911)
and [Apple documentation](https://developer.apple.com/documentation/dispatch/dispatchmain%28%29?language=objc).
This also explains why earlier runs can pass depending on queue timing.

The actual S2a body creates a child budget capped at 0.5 seconds. The actual
getter runs inline only on the main thread or uses the existing
`TLinkNativeDispatchSync` to capture/install the current child TLS budget
before invoking the provider, then restore the receiving thread's prior TLS.
This transfer does not itself guarantee the main queue remains thread-bound
after the CLI fixture retires the main thread. The CI log does not independently
establish a TLS failure. The strengthened fixture asserts the exact child
pointer during the actual getter and after the handoff, rather than inferring
correctness from a non-null budget.

Production Root task25 and TrollStore settings_read_v1 still use this exact
read-only body. Production streamd has a live main CFRunLoop and Root targets
SpringBoard; shared/native dispatch code is unchanged. No extra lock or
synchronous dispatch to an already-current main thread was introduced.

## Targeted fixture changes

Audit of active fixture sources found exactly four remaining detached main
entry points, all in existing Apple CI checker targets:

- S2a `test/device-settings-runtime-test.mm`: preserve the fake SCREEN
  factory's combined main-thread/non-null budget assertion and deadline,
  add exact child identity in factory/getters, actual off-main handoff and
  already-main inline cases, TLS restoration, cancelled/expired parent
  checks with zero provider reads and writes. Root raw routing, bounded
  output, provider fault, admission and legacy decode cases stay intact.
- S2b1 `test/setting-mutation-runtime-test.mm`: retain the original
  fixture-only mutation/real production denial cases and actual worker,
  main-thread fake getter/setter, blocked-main admission, reentry and
  cleanup checks. Production mutation qualification remains false.
- L2a `test/diagnostic-log-query-runtime-test.mm`: retain actual
  notifications, query timers and worker handoffs; assert main thread for
  fake UI assignment/scroll and worker identity for parallel queries.
  Completion follows final zero-pending and TLS/observer cleanup, not an
  early process exit.
- L2b `test/diagnostic-log-stream-runtime-test.mm`: keep the real
  background stream callbacks and stop/expiry/drop/reentry tests,
  explicitly require main-thread orchestration/settlement, and print
  completion only after final zero-active/rows/TLS case.

All four now use test-only `test/apple-fixture-main-run-loop.h`. It creates
an explicit CFRunLoop source and services the process's main thread in
default mode; a release/acquire completion signal wakes it. The worker
driver joins only after completion (30-second bound); asynchronous L2
fixtures use a 60-second run-loop bound. Existing per-case deadlines remain
in force. The Node checker retains its outer process timeout. Assertions
are required and enabled with `-UNDEBUG` and Apple UBSan findings are made
fatal with `-fno-sanitize-recover=all`; ASan/ARC exception tests remain.

`scripts/lib/apple-fixture-main-run-loop.mjs` supplies shared fixture
guards. S2a's checker scans active top-level source files (not frozen
snapshot directories), rejecting direct detached main entry calls.
All four checkers also guard their fixture's use of the driver. Old
fixture sources are rejected, current versions are accepted by this
guard. No build workflow, production source, frozen contract/oracle,
device policy, helper allowlist, Q1 clipboard access or G1 edit was changed.

## Verification and checkpoint

Windows x64, Node 20.20.2, VS2019 `cl`:
- Node syntax for four checkers and shared guard PASS; all four original
  detached sources rejected, current four accepted; **337 active fixture
  source files scanned**, no remaining direct detached main entrypoint.
- Fresh local workflow-derived regression **106/106 PASS**, exit 0,
  no retries; log `%TEMP%/ptios-apple-mainloop-local-106.log`.
- Four affected checker portable paths (S2a, S2b1, L2a, L2b) plus
  native-budget checker, all **PASS with CL=/O2**, exit 0.
- Objective-C assert macro argument scan, diff/whitespace and scope checks
  PASS. This is not Objective-C++ compilation on Apple.

**Apple Foundation/JSCore/native runtime NOT RUN on this Windows host.**
Run these existing entry points on the same committed macOS candidate:

```sh
node scripts/check-device-settings-safety.mjs
node scripts/check-setting-mutation-safety.mjs
node scripts/check-diagnostic-log-query-safety.mjs
node scripts/check-diagnostic-log-stream-safety.mjs
```

Require actual `S2a Foundation passed:`, `S2b1 Foundation passed:`,
`L2a Foundation passed:` and `L2b Foundation passed:` markers plus
successful exit on the candidate SHA, not portable-only PASS. S2a also
runs the existing TrollStore frame checker on Darwin. This recovery is
still unreviewed until these executions; Q2 Apple iOS builds and Q3
real device settings/log/permissions qualification remain outstanding.
No CI dispatch, commit, push, installation, production mutation or
real device access was performed in this batch.
