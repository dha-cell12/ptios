# C06af — Continuous license retry windows and checked backoff arithmetic

Date: 2026-11-14 (Asia/Bangkok). Baseline: `6121c3fd`; user reported the preceding build passed and requested larger implementation batches. Scope: P2-28, shared application license lifecycle for rootfull/rootless/roothide and production TrollStore. TouchPOC remains excluded.

## Delivered together

1. Anchor a locally calculated retry delay to `mach_continuous_time`, so time spent in diagnostics publication or device sleep consumes the interval and later wall-clock jumps cannot prematurely expire or renew it. No timer, polling worker or persisted monotonic timestamp is added.
2. Read diagnostics freshly on every eligibility check. The persisted `next_attempt_at_ms` identifies the live process-local window. A different epoch imports a new remaining wall interval once; zero/missing state clears it. Keep an expired observation until its identity changes, preventing a backward wall jump from resurrecting an elapsed delay. A new coordinator/process imports the existing wall timestamp, preserving restart compatibility.
3. Use checked failure-count and timestamp arithmetic. The normal exponential delay, jitter, cap, negative/default counter behavior and persisted fields remain the same. An extreme signed counter caps before addition, and a wall-plus-delay overflow saturates instead of wrapping to a past deadline.
4. Cover actual foreground/background decisions, manual force and successful recovery in the existing lifecycle fixture, alongside portable policy and full source-restoration checks. Existing legacy decision/diagnostics/ownership/race coverage stays enabled.

The window is a small scalar value owned by one coordinator. Its state is accessed under the existing coordinator monitor, including local failure mutations. No public header, build target, framework link dependency, license contract or diagnostic schema changes. The new helper is inline C++11; the existing Objective-C++ source uses libSystem's Mach clock API.

## Policy and failure boundaries

The persisted epoch remains necessary on every check: an uncommitted local plan whose epoch is absent from the next fresh file cannot suppress a retry. An identical epoch is the same auxiliary policy identity; there is no new cross-process generation or durable transaction. File replacement/missing-state behavior stays observable through the fresh read. Invalid or regressed continuous-clock samples clear the local anchor and use the preceding wall eligibility rule. Before the first imported observation, or across process restarts, only the persisted wall timestamp is available.

Lease refresh-window decisions and signed authority/expiry continue using their original absolute-time policies. Manual force bypasses retry throttling through the original admission/result gates. A successful refresh still publishes `next_attempt_at_ms=0`; its next eligibility read clears the local anchor. Manager request counts, shared subscriber cancellation, terminal diagnostics batching, daemon reload, UI snapshot and signed persistence bodies remain unchanged.

This prevents clock-induced early/extended retry waits while a valid process-local anchor exists. It does not reduce diagnostics filesystem IO, skip `localStatus`, bound opaque verification/HTTP/file work, cancel HTTP or change restart-time wall behavior. The broader monitor residence can add contention. No measured device CPU/RSS/network/latency improvement is claimed.

## Verification

The production C++ policy passes 100000 local/import/restart wall-jump lifecycles, changed/zero identities, expiry without renewal, invalid/regressed clocks, UINT64 saturation and signed-counter boundaries on Windows. Normal counter results match the preceding rule, including negative/default inputs. The current coordinator reverses through five exact regions to the complete immediate predecessor, then through all existing diagnostics/UI/reload/subscription guards; unrelated edits are rejected.

The existing Foundation/GCD/ARC/ASan/UBSan lifecycle executable gains real-file tests with controlled clocks: local versus imported remaining intervals, forward/backward jumps, expired windows, external deadline changes, missing/zero files, invalid/regressed clocks, INT64/UINT64 boundaries and failed writes. Actual public foreground/background refresh entries suppress requests during a live interval; manual force sends one request and successful completion clears the persisted delay. Platform clocks, HTTP/authority providers and signed persistence are controlled or unqualified; no real server request is made. Existing complete legacy graph/parity and terminal ownership tests remain.

All91 Windows workflow runners pass (37 source/build,54 safety portable subsets), including the new child policy runner and existing lifecycle/UI/reload/background checks. All521 source assertions pass, with16 artifact-only checks requiring build outputs. Five changed native files pass assertion preprocessing, four JavaScript files pass syntax checks, the complete immediate predecessor matches HEAD after reversal and unrelated source edits are rejected. Diff whitespace passes. No production Makefile or package-matrix changes are needed.

Native Apple compilation/execution and device qualification require macOS CI. Windows assertion preprocessing checks macro boundaries only, not Foundation types. Results are also recorded in `STATE.md`.
