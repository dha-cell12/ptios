# L2b — cancellable local diagnostic log stream

Status: **IMPLEMENTED_UNREVIEWED — APPLE / DEVICE OUTSTANDING**.

Candidate on HEAD `57c8356c30b4d19ee3be065d2279961bd26c2d83`, branch
`codex/consolidate-legacy-implementations`, with the existing uncommitted S1,
L1 and L2a work. User instruction to continue authorizes this implementation;
it does not establish review PASS for an earlier phase. No commit, push, CI
rerun, deployment or iPhone action was performed. L2c remains planned.

## Scope and native API

`TLinkLogStore` now offers `+diagnosticStreamCapabilities` and
`-streamWithOptions:handler:error:`. The returned `TLinkDiagnosticLogStream`
must be retained while subscribed; explicit `cancel` or dropping the handle
stops the subscription. No extra compiled source is needed: the pump is
included by `TLinkLogStore.mm`.

The only source is this store instance's `ptios_service_ui` entries, with
subsystem `ptios`, category `service_ui`, and severity `unknown`. Delivery
starts with future store ingestions after registration on main. It does not
replay retained entries. A call to `appendLine:` queued before registration
can still be included if its main-queue ingestion occurs after registration.
Other store instances are excluded. Wall-clock timestamps describe ingestion,
not the original producer event time; clocks can move backwards.

The API is local native app functionality. Root, streamd, TestHost, system-wide
collection, remote transport, JS APIs and crash reports are not exposed by
this change. No additional entitlement, path, shell or predicate is accepted.
Query capability and query results now advertise `streamSupported: true`;
the L2a query schema and filtering behavior otherwise remain in place.

Example for an owner with a strong `logStream` property:

```objc
__weak typeof(self) weakSelf = self;
NSDictionary *error = nil;
self.logStream = [[TLinkLogStore sharedStore]
    streamWithOptions:@{@"flushMs": @100, @"maxDurationMs": @10000}
    handler:^(NSDictionary *event) {
        // Private serial queue, off main. Marshal UI updates onto main.
        dispatch_async(dispatch_get_main_queue(), ^{
            [weakSelf consumeDiagnosticEvent:event];
        });
    }
    error:&error];
// Handle a nil result using the fixed error code in error[@"error"].
// Later: [self.logStream cancel]; self.logStream = nil;
```

The owner should avoid a strong owner → handle → callback → owner cycle.
If a consumer dispatches or retains event objects, its own queue and retained
objects are outside the stream's internal queue budget; it must bound them.

## Options

All numeric options require strict, finite integers; booleans and fractions
are rejected. Unknown keys fail. The six L2a filters `source`, `severity`,
`subsystem`, `category`, `sinceMs`, `untilMs` retain their strict parser and
time semantics. A severity filter excluding `unknown` yields no data from
this legacy source. No history cursor or arbitrary start path is accepted.

| Option | Default | Inclusive range |
| --- | ---: | ---: |
| `maxPendingRows` | 32 | 1–64 |
| `maxPendingBytes` | 65,536 | 32,768–131,072 |
| `maxBatchRows` | 8 | 1–16 |
| `maxBatchBytes` | 16,384 | 16,384–32,768 |
| `maxTotalBytes` | 262,144 | 32,768–1,048,576 |
| `flushMs` | 100 | 50–1,000 |
| `maxDurationMs` | 10,000 | 100–60,000 |

At most two active streams are admitted process-wide. Completed retained
handles do not consume active slots; the instance registry prunes finished
pumps before another registration. Invalid options, unsupported sources,
busy admission, a stopped parent, start failure and unexpected exceptions
return nil with a fixed error dictionary. Failed creation does not arm the
handle or invoke its callback.

## Backpressure, scheduling and byte accounting

Each pump has a fixed 64-slot ring. A producer reserves a row and a worst-case
8,192-byte charge before formatting or allocating its stream row. Queued plus
reserved rows/bytes must fit the selected pending limits. When full, the new
matching entry is dropped and the saturating drop counter increments. No
unbounded pending drain tickets are created, and a reservation unwinds on
throw or refusal. Existing store retention and its legacy asynchronous append
queue are separate from this stream quota.

One private serial queue delivers one batch per scheduled drain. At most one
drain ticket is pending/running and one batch is in flight. Batch selection
reserves a 2,048-byte envelope; actual JSON encoding is checked against
`maxBatchBytes` before admission. Pending capacity and the single in-flight
batch are separate bounds: maximum pending encoded/reserved payload is
128 KiB, plus one batch up to 32 KiB, per stream. Bounded row formatting,
Foundation objects and temporary JSON buffers add overhead; these figures
are logical payload limits, not measured process RSS.

Data event encoded sizes accumulate against `maxTotalBytes`, with 2,048 bytes
reserved for the fixed terminal control event. A parent native budget is
retained with the earlier parent/local deadline, cancellation and shared
output sink. Every data callback is checked against that sink's current
output allowance and runs inside the child native budget scope. Callback
JSON is accounted cumulatively by the stream's own total cap; it does not
increment the parent's output sink byte counter. Consumers must not infer
aggregate parent transport accounting from this local callback API.

The per-subscription timer checks parent cancellation/deadlines at
`min(flushMs, 250)` ms, with 10 ms GCD leeway, on the same serial delivery
queue. It exists only for the finite subscription and is cancelled on finish.
Drain delivery can be later than `flushMs` under queue/load pressure. A slow
callback delays expiry observation, terminal delivery and slot release until
it returns. There is no hard callback preemption or measured idle CPU claim.

## Events and cancellation boundary

Events use `diagnostic_log_stream_v1`, version 1, `kind: batch | end`, and
`status: partial`. Batches contain immutable entry arrays with the L2a bounded
1,024-UTF-16-unit text/sensitive-line suppression policy and explicit
source/subsystem/category/unknown severity/ingestion timestamp provenance.
This is the existing scoped suppression policy, not a general secret detector.

Events include `acceptedEntries`, `droppedEntries`,
`admittedBatchesBeforeEvent`, `admittedDataBytesBeforeEvent`, `truncated`,
`reason`, observation monotonic time, history/order, redaction policy and
warnings. Counters are saturating decimal strings. The two `BeforeEvent`
counters exclude the current data event; the terminal event reports final
admitted data totals. Accepted entries count committed rows even if later
discarded on stop. Dropped entries include full-queue refusals and queued
rows discarded on stop, but do not count filtered-out rows or guarantee an
accepted = delivered + dropped identity. In-flight rows can be refused or
fail before callback admission. An open batch carries reason `open`;
terminal reasons are:

`cancelled`, `deadline`, `owner_closed`, `source_cleared`, `parent_cancelled`,
`parent_output_limit`, `output_limit`, `callback_failed`, `failed`.

The first stop reason wins. `cancel` is thread-safe, reentrant and nonblocking.
It discards queued payloads, releasing them outside the core lock. A data
callback admitted before cancellation may start/finish after `cancel`
returns. No further data callback is admitted once stop is latched. After the
in-flight callback returns, exactly one terminal callback is attempted on the
same serial queue. Repeated cancellation does not duplicate it. Consumers
must not synchronously wait for terminal from inside the handler.

Terminal contains no log rows and is attempted even after parent cancellation
or output refusal, outside the cancelled native budget scope. Callback
exceptions are contained: a data callback exception stops with
`callback_failed`; a terminal exception is swallowed and cleanup continues.
Terminal construction/allocation itself can fail, so delivery cannot be
guaranteed under allocation failure. Cleanup releases the handler, timer,
parent budget graph and admission slot even while the finished handle remains
retained. Clearing or deallocating the source store terminates its streams.

## Evidence and remaining gates

Q0 local portable core PASS in normal MSVC and `/O2`: option limits, FIFO and
bounded reservation/drop-new behavior, single drain/in-flight admission,
latched stop and terminal-once, output cap, allocation/throw unwind, payload
destruction/reentry outside the lock, two-slot admission, 100,000 lifecycles
and 80,000 concurrent operations with zero final live payloads. The stream
checker also extracts the current store/pump for its native runtime fixture;
the L2a runtime checker includes the same current pump dependency.

The workflow-discovered local suite passed **100/100 checkers**, and workflow
static checks passed **688/688**. These are Windows-local results; Apple-only
branches of those checkers report NOT RUN. JS syntax and preprocessing checks
do not establish Objective-C++ type correctness or an Apple build PASS.

Exact local commands used, from the repository directory, with VS 2019
BuildTools `vcvars64.bat`, `CXX=cl`, and
`NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main`:

```text
node scripts/check-diagnostic-log-stream-safety.mjs       PASS
node scripts/check-diagnostic-log-query-safety.mjs        PASS
set CL=/O2
node scripts/check-diagnostic-log-stream-safety.mjs       PASS
node --check scripts/check-diagnostic-log-stream-safety.mjs   PASS
node --check scripts/check-diagnostic-log-query-safety.mjs    PASS
```

The full local run was `& "$env:TEMP/ptios-a1-all.cmd"` in PowerShell;
its temporary Python runner discovers the unique `scripts/check-*.mjs`
commands referenced in the two workflows and ran all 100 (three concurrent
processes). Log: `%TEMP%/ptios-a1-all.log`, `TOTAL 100; failures: []`.
The separate temporary `ptios-a1-workflow-static.sh` run through Git's `sh.exe`
executed the workflows' 523 grep and 165 file-existence checks with zero
failures. The temporary `ptios-l2b-syntax.py` ran the JS checks and MSVC
`/EP /WX /Zc:preprocessor` macro/assert checks on the store, pump and both
runtime fixtures after removing imports. `git diff --check` passed.

Q1 Foundation/GCD/ARC fixture is wired into both native safety workflows but
**NOT RUN here**. It covers actual current store/pump batch encoding and
callback thread, Unicode/redaction, instance/future scope, filters, slow
consumer/drop counts, reentrant cancel, handle drop, owner clear/deallocation,
idle expiry, parent cancellation/output, total bytes, row/provider/callback
faults and retained-finished-token registry pruning. Seam injection changes
only serialization/row allocation to inject faults and count payloads.

Q2 Apple package/build and CI are **NOT RUN**. Q3 real-device source scope,
permission behavior, idle CPU, flood/main-thread latency and soak remain
**outstanding**. Earlier iPhone Q3 acceptance is not implied by local results.
L2b needs review and Apple/device evidence before its exit gate can PASS;
L2c crash report inventory/read and S2 are not implemented by this batch.

## Preservation and changed files

The eight overlaps with the prior candidate are the two workflow files,
roadmap, `TLinkLogStore.h/.mm`, query capability header, query checker and
query runtime fixture. The other **44 prior candidate files remain
byte-identical** to the L2b start snapshot. Earlier frozen specifications and
legacy oracles were not updated to match the implementation.

Start: 25 tracked unstaged and 27 untracked files. End: 25 tracked unstaged
and 34 untracked files; index empty, HEAD and branch unchanged. These counts
include the previous S1/L1/L2a candidate, not just the L2b additions.

New files are the shared stream core, public native handle header, native
pump include, portable/native runtime fixtures, stream checker and this
handoff. Existing query, store API and coalesced UI remain covered by the
L2a checker. This batch stops at L2b for review.

## Apple runtime timeout follow-up (21d63fa0)

The user-reported L2b native checker passed the portable core, then aborted at
the 60-second Apple main-loop completion assertion. That log did not identify
a case, callback, timer or queue state. The current stream/pump ownership,
timer, admission, drain ticket and terminal paths were reviewed; no specific
production bug is established by this generic fixture timeout. Other native
fixtures (including L2a) share the real-main-thread run-loop helper, which
remains a CoreFoundation pump of the actual process main thread, not
dispatch_main or a substitute queue.

The original asynchronous fixture scheduled its `settled()` polling exclusively
from a successfully received end callback. Missing terminal delivery, or an
unexpected callback exception contained by the production stream contract,
therefore left the fixture without a case-level completion observer. The
fixture now starts an independent main-owned case watcher before activation:
it requires a verified terminal callback, the actual pump finished state,
zero admissions and zero retained internal payload rows before advancing.
It fails if the pump finished without a terminal, a terminal came too late,
or cleanup did not settle. Preserve the original four-second post-terminal
cleanup deadline, add a seven-second pre-terminal deadline (the fixture's
parent budget is five seconds), and retain the original overall 60-second
assertion. A joined independent watchdog also reports progress if the main
queue is blocked; its small diagnostic grace only permits the main timeout
to print a queue snapshot first, not successful acceptance after a deadline.

The fixture prints synthetic case name/sequence and elapsed time at
creation, activation, registration, batch/terminal entry and validation,
slow-reader handoff, deliberate callback exceptions and settlement. Terminal
diagnostics include expected/actual reason and byte size; case timeout dumps
queue reason, scheduled/terminal/finished flags, queued/reserved/in-flight
rows and admitted bytes when main can inspect the pump. Unexpected fixture
callback exceptions fail explicitly; the existing intentional ObjC/C++
callback/terminal/provider fault cases still exercise production containment.
All previous terminal-reason, one-terminal, payload/queue/byte, owner/handle
drop, filter, redaction, callback thread and zero-final-resource assertions
remain. The shared run-loop helper now prints its CFRunLoop return counts
on timeout without changing its pumping behavior.

The public CI run [#460](https://github.com/dha-cell12/ptios/actions/runs/51872662722)
for this HEAD completed its auto diagnostic collect step with failure, wrote
a summary and successfully uploaded one artifact
`apple-native-diagnostics-21d63fa05539ff7838b0a7fff4cfeab0a672536a-1`
(107,118 bytes). Public unauthenticated metadata establishes existence only;
the artifact contents/outcome counts were not available to this agent at
this checkpoint. The user-provided L2b error itself does not identify a
specific failing case. Do not claim the new fixture or a production change
has solved that unknown Apple timeout without a real native run.

Windows L2a/L2b checkers, L2b /O2 and native macro/assert preprocessing,
S2a/S2b1 checker regressions and shared attached-main source audit passed.
A Clang 12 frontend minimal Objective-C++ stub additionally compiled the
test-only category's ivar-inspection shape; this is not Foundation/Apple
compilation. No production stream/store/queue code, schema, permissions,
caps, device gates or workflow changes were made. Apple native runtime
verification of this fixture, packages and real-device qualification remain
outstanding.

Full workflow-discovered Windows checker regression passed 106/106 in one run; `%TEMP%/ptios-l2b-watchdog-local-106.log`. The final test-only deadline handoff cleanup keeps the backup watchdog armed through the next main callback; no new production change or Apple qualification.

## Apple first-batch exception follow-up (b69769b2)

A subsequent user CI trace reached the first `future` batch on the private
queue, then the fixture failed with one callback entry, zero validated
callbacks, and the `unexpected C++ exception` diagnostic. The stream's
production wire contract encodes its four saturating counters as decimal
NSStrings. The fixture sent `unsignedLongLongValue` (an NSNumber selector)
to `admittedDataBytesBeforeEvent` and would do the same to `droppedEntries`
during slow-consumer settlement. This mismatches the published string
schema and can raise an Objective-C unrecognized-selector exception, which
the previous inner C++ catch-all could misclassify. It is a fixture defect,
not a reason to change the production wire encoding.

The fixture now decodes canonical ASCII decimal strings in the entire
uint64_t range with checked overflow and no signed/clamping coercion. All
four counters are checked; admitted data bytes and batch counts must match
the independently observed callback events, and the slow-consumer drop
assertion remains. Boundary, overflow and malformed string cases run in the
portable helper tests; additional Foundation cases enforce the exact string
type versus NSNumber/null/missing inputs. The inner Objective-C handler
reports the synthetic callback step, NSException name/reason before the
outer C++ handler, which reports standard exception type/what or a
non-standard/foreign exception. Deliberate provider/callback exceptions
remain outside the fixture's unexpected-error guard. No production stream
behavior or schema, gates, caps, watchdog bounds or qualification is changed.
Apple runtime validation of this correction remains outstanding.

The user later supplied the #460 batch artifact for `21d63fa0`, before the
new per-case diagnostics: 100 OK, 6 FAIL, 0 TIMEOUT, 0 NOT_RUN across all
106 checks; the prior L2b main-loop assertion is listed as FAIL. The newer
first-batch trace locates a fixture callback failure, not a blocked main loop.

Windows L2b/L2a normal checkers, L2b `/O2`, JS syntax and native macro/assert
preprocessing pass after the counter repair. A Clang 12 Objective-C++
frontend probe of the extracted counter helper and nested exception guard
with minimal class/interface stubs also passes strict warning checks; it is
not an Apple SDK build. The actual Foundation/GCD/ARC test and device gates
remain NOT RUN here.
