# P2 — Bounded AppQueries latency and local profiling

RootHide Calculator smoke on iPhone 6s Plus (iOS 15.8.8) observed
AppList timeout (748 ms complete script) and RunningApps timeout
(811 ms complete script). Targeted AppInfo (121 ms) and AppState (446 ms)
completed. Those are old installed-binary script durations, not measured
provider-stage latency. This source change is intended to make bulk work
bounded and practical while collecting the evidence needed for further tuning.

## Contract and budgets

Only SDK v2 native `device.app.list` and `device.app.running` use the
experimental maximum of **2,000 ms**. The common
`observationCeilingMs(Operation)` clips the provider and Foundation binding
to the operation registry bound; the real native budget also clips to the
absolute caller ceiling and inherited parent deadline/output/cancellation.

AppInfo, AppState, AppFrontmost, each WaitApp probe, A2 legacy local query
bindings, and external controllers remain at their preexisting 500 ms
cooperative boundary (where defined). There is no new helper provider or
raw/TCP route, no additional OS permission and no change to the native
admission domains. The full response remains bounded to 32 KiB and the
registry/process observation to 1,024 candidates/64 output rows.

LaunchServices methods, syscall and plist operations are synchronous and not
interruptible inside an opaque call; an overrun must refuse late publication
rather than claim a hard realtime deadline. Timeout, cancellation, lost
authority/endpoint, changed registration, output cap and malformed input
remain explicit failures; no partial app result is published after a failure.

## Optimization

- A per-call directory cross-owner index replaces catalog conflict scanning
  over all valid registrations for every bundle; a corresponding PID
  cross-owner index replaces the running normalizer's quadratic scan.
  Ordered maps yield bounded O(N log N) work. Every accepted row contributes
  to the conflict index, including nonrepresentative, conflicting and
  over-limit rows. Sorting, grouping, conflict counts, truncation and
  representative ordering retain their prior semantics.
- Running backend path map holds immutable registry-row references valid for
  the duration of the synchronous observation. It avoids duplicate row/path
  copies but retains all process birth/path and fresh registration checks in
  the same order; no process-name heuristic or early limit stop.
- Darwin Info.plist uses a single bounded explicitly owned NSMutableData
  buffer for the existing descriptor read and immutable parse rather than
  copying a vector into a second NSData. Existing nofollow, single-link,
  before/after stat, identity, app-type and hidden/service exclusion checks
  remain in place.
- No new cache, asynchronous reader or retained underlying identity across
  calls. Legacy and SDK public observation semantics remain partial and
  unverified; no foreground/absence inference from incomplete inventory.

## Local profiler

Each eligible SDK bulk invocation may append one native local run-log line
using the existing mayLog/log callback. No extra task, JS response/schema,
diagnostic endpoint, filesystem path or permission is introduced. Output is
bounded to 3,072 JSON bytes and at most **32 attempted lines per SDK run**.
The collector is scoped thread-local, fixed-size and aggregate-only; legacy
or targeted calls outside that scope do not collect timing. Logging cannot
change or retry the operation; revoked/unavailable log sinks drop the line.

Search the native script's own `_logs` for the fixed marker:

```text
[PTIOS_APP_QUERY_PROFILE_V1] { "schema":"sdk_app_query_profile_v1", ... }
```

It reports only fixed operation/status labels, elapsed monotonic microseconds,
configured ceiling, stage durations/call counts and counters:

- Control and availability; registry/selector lookup; registration read;
  plist I/O and parsing; index/normalization; PID enumeration; before/after
  process probes, path join and selected registration rechecks; serialization.
- Candidate/accepted/raw registry rows; valid catalog rows; plist bytes;
  PID counts before/after dedup; path matches; actual probe/recheck call counts;
  normalized accepted/rejected rows.

Stage times are **inclusive and may nest**, so do not sum them. Counters
distinguish discovery from validation/normalization; they are not a complete
installed-app count. No bundle ID, PID, executable/directory path, plist
value, preference, raw result or exception message is included. The stock
AppList and RunningApps examples also log only counts/status/timing rather
than the actual identities. Their exported typed SDK values are unchanged.

The log is best effort and remains subject to the original run-log authority,
existing log budget and per-run quota. A query returning timeout can still
emit its measurement if the enclosing run remains authorized to log. A
cancelled/revoked run never gains a new diagnostic path.

## P2b — Live authorization without repeated discovery

On the later exact RootHide observe build `86c62ffd`, functional Calculator
smoke established the following (inclusive native provider profile, not a
portable simulation):

| Operation | Provider elapsed | Control | Availability |
| --- | ---: | ---: | ---: |
| AppList | 1,425.074 ms (PASS) | 641.486 ms / 5,739 calls | 622.112 ms / 1,914 calls |
| RunningApps | 2,004.752 ms (timeout) | 1,268.559 ms / 11,582 calls | 1,229.866 ms / 3,859 calls |

AppState and WaitApp running also timed out on that physical candidate.
Control spans include their child availability checks, so these numbers must
not be added. Registry traversal and PID/registration revalidation also
remain measurable work. The previous profile did not distinguish how much
availability time belonged to support discovery versus authorization.

The prior SDK observation control called full provider availability at every
safe point: Darwin metadata/selector and symbol discovery, endpoint rejoin
and full automation feature snapshot. On the old phone this dominated the
bulk observations. P2b explicitly separates the direct reader's boundaries:

1. Before actual native work, discover the real provider and rejoin current
   endpoint. The current Root task must map to automation (25 running,
   33 info, 32 state, 53 list); TrollStore already requires automation.
   Activate the existing license snapshot with the narrow nonblocking cached
   gate. The two SDK-only wrappers live in isolated implementation includes
   within the already-compiled native Root/Troll app-registration units,
   calling existing cached-status and exact policy APIs. The frozen license
   verifier, policy and product Makefiles are unchanged.
   Cold/stale/expired/unlicensed/missing-feature conditions fail closed
   rather than waiting up to three seconds in a 500/2,000 ms query.
2. Bind the existing live automation authorization guard to the actual
   native owner: Root run UUID/token or TrollStore's decimal sessionId:run.
   No arbitrary owner is synthesized; no positive allow decision is cached
   per call/run. This guard checks current license epoch, usable view,
   recent generation probe, verification wall/expiry/offline time and exact
   owner at **every original inner stop callback**, alongside caller stop,
   parent/cooperative deadline and endpoint identity. A denial or drift is
   latched for this observation even if the state later recovers.
3. Rejoin full support + current cached policy + live guard after native
   observation and before/after Foundation JSON serialization. An invalid
   rejoin discards the result. The private WaitApp running probe also uses
   the same AppState guard and its own Boolean publication rejoin; its
   500 ms ceiling, original interval and absolute parent deadline remain.
4. Foreground observation and endpoints without explicit live opt-in retain
   the old full support/authorization at every check. Public capability
   discovery/preflight continues to use existing full authorization.
   A2 legacy, TCP/RAW/controllers, task feature policy, read identities,
   registration/PID/path rechecks, candidate limits, 2,000/500 ms ceilings
   and all no-partial result semantics remain unchanged.

Portable synthetic workload oracle on the direct provider compares the same
results and the exact same caller-stop callback count against legacy full
checks. With 4,096 bulk safe points, full discovery/authorization drops from
4,098 to two support/cached-policy boundary checks; with 512 targeted safe
points it drops from 514 to two. Every safe point still checks the live
guard (4,098 or 514 checks in those direct fixtures). Foundation invocation
adds two serialization rejoin boundaries; WaitApp running additionally
rejoins its private Boolean probe. Actual time speedup remains unmeasured
until a built P2b package is installed and tested on the device.

The fixed existing `PTIOS_APP_QUERY_PROFILE_V1` numeric report now also
includes `support_discovery`, `full_authority`, `cached_authority` and
`live_authority`. It retains the 3,072-byte and 32-line limits and no identity
data. Repeat AppList/RunningApps on the exact installed P2b candidate and
also verify AppState and WaitApp running (same known fixture). Compare
30 serial samples, cold/warm separated, failure counts plus elapsed
P50/P95/max and the new stages before judging device performance. Do not
extend the deadlines or drop identity rechecks if a physical timeout remains.

## Tests and device follow-up

- Run `node scripts/check-app-queries-safety.mjs` and
  `node scripts/check-js-sdk-runtime.mjs --require-native`.
  Differential portable fixtures compare frozen previous algorithms and
  exact callback sequence/outcome for 800 catalog, 900 running-normalization
  and 500 backend cases, each backend case with stop and without. The
  maximum 1,024-row complexity/index, hidden conflicts, duplicate/invalid
  rows, stopped late recheck, and unchanged legacy semantics are checked.
- Portable profiler tests exercise scoped/TLS isolation, quota under
  concurrent claims and saturating counters.
- Apple fixtures cover native parent deadline inheritance and actual
  Darwin plist/profile paths, fixed sanitized local output, log failure
  isolation and 32-line quota. Actual Apple execution is a separate gate.
- On the rebuilt authorized RootHide device, run AppList and RunningApps
  serially with limits 1/16/64, at least 30 cold/warm observations per operation
  (separate runs or batches below the profile quota). Parse only the profile
  lines and compare elapsed P50/P95/max, timeout rate and per-stage time.
  No app bundle/PID list needs to be exported. Verify exact terminal identity,
  status and no partial failure response. Device speed has not yet been
  measured on this candidate; the 2-second bound is experimental, not an SLA.
- Further optimization (e.g. a proven safe registration snapshot cache)
  requires actual measurements and separate invalidation design; no such
  cache is introduced here.

Keep P1 OCR assets/qualification and P3 geometry contracts separate.
