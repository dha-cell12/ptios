# L2c — local, read-only crash report inventory and summary

**IMPLEMENTED_UNREVIEWED — POSIX / APPLE / DEVICE OUTSTANDING.**

Base: `d48c555040402b8583da6d99813c62771483a4bf`, branch
`codex/consolidate-legacy-implementations`. The working tree and index were
clean at start. The user's instruction to continue authorizes L2c; it does
not establish L2a/L2b review PASS or confirm the recent S1 decoder build fix
on Apple. No commit, push, CI rerun, permission change or device action was
performed. Stop at L2c for review; S2 is not part of this candidate.

## Native API and supported source

`TLinkDiagnosticCrashReports` is the local crash companion to `TLinkLogStore`,
not another log collector. `+capabilities`, `-inventoryWithOptions:` and
`-readWithOptions:` are synchronous, bounded, read-only calls. Use them off
main. `+sharedReader` is optional; separate instances have separate catalogs.
Query/stream discovery now advertises `crashReportsSupported: true` and
`crashReportsAPI: TLinkDiagnosticCrashReports`. This means code support,
not that the source directory exists or is readable on a device.

The sole compiled-in source is
`/private/var/mobile/Library/Logs/CrashReporter`. Opening `/private/var`
directly avoids following the usual `/var` alias; every component is opened
with no-follow. There is no alternate root, path input, recursive scan,
directory creation, shell, new entitlement or permission escalation. Access
denied is `crash_permission_denied`; a missing root is an explicit successful
empty inventory with `availability: absent`. Other root failures are errors.

Only ASCII basenames `StreamControl-*.ips`, `streamd-*.ips`,
`TLinkTestHost-*.ips`, up to 180 bytes, can be opened. Each candidate also
requires a JSON body whose `procName` equals that process; an IPS header's
`app_name` and a present bundle identifier must agree. Allowed bundle IDs are
`com.tlinkauto.streamcontrol`, `com.tlinkauto.testhost`, or `streamd` for a
present streamd identifier. These are **metadata claims**, not signature or
crash-origin authentication; output says `identityVerified: false`.

The parser accepts a single JSON object or Apple's one-line JSON header plus
JSON body. Legacy `.crash`, `.ips.synced`, aggregated jetsam formats without
the required process metadata, other processes, subdirectories and other
crash roots are not supported. No SpringBoard-wide crash access or arbitrary
app reports are added. There is no Rootfull/daemon/JS/remote API in this batch.

```objc
// Run on a background queue; keep the same reader for selection and read.
TLinkDiagnosticCrashReports *reader = [TLinkDiagnosticCrashReports sharedReader];
NSDictionary *inventory = [reader inventoryWithOptions:@{@"maxReports": @8}];
if ([inventory[@"ok"] boolValue] && [inventory[@"reports"] count]) {
    NSString *reportId = inventory[@"reports"][0][@"reportId"];
    NSDictionary *summary = [reader readWithOptions:@{@"reportId": reportId}];
    // Inspect ok/error and the partial summary; no raw report text is returned.
    (void)summary;
}
```

## Limits, selection and cancellation

Inventory options are strict integers (booleans/fractions rejected); unknown
keys and path/predicate inputs fail. Read options accept only `reportId`,
`maxBytes` and `timeoutMs`.

| Inventory option | Default | Inclusive range |
| --- | ---: | ---: |
| `maxReports` | 16 | 1–32 |
| `maxScanEntries` | 128 | 1–512 |
| `maxInputBytes` per report | 131,072 | 4,096–262,144 |
| `maxReadBytes` per inventory | 524,288 | 262,144–1,048,576 |
| `maxBytes` output | 16,384 | 4,096–32,768 |
| `timeoutMs` | 500 | 50–2,000 |

There are at most two active requests process-wide. Each reads one file at a
time, at most 256 KiB, and holds no raw report in the catalog. Inventory's
cumulative input budget charges the candidate's entire stat size before
opening it; `admittedInputBytes` is this conservative charge, not a physical
I/O measurement. Scan entries include dot entries and nonmatching entries;
only owned-name candidates contribute to `rejectedCandidates`.

JSON preflight limits nesting to 32, structural tokens to 16,384, and roots
to two. Foundation then validates actual JSON syntax and UTF-8. These bounds
constrain input/parse work; Foundation objects, temporary NSData copies and
caller-retained responses add overhead. No fixed process RSS claim is made.

IDs are opaque UUID selectors, never paths. A successful inventory replaces
that reader's catalog (maximum 32 records); IDs expire after 60 monotonic
seconds, including a final read expiry check. Failed inventory/response does
not replace the old catalog. Cross-reader IDs and IDs from an older inventory
are unknown. A read admitted before another inventory replaces the catalog
can finish from its held record, subject to file/root identity, TTL and parent
budget checks. Catalog metadata is bounded per reader and can remain after
expiry until refresh or reader destruction; no expiry timer/collector runs.

Native parent cancellation, earlier deadline and output allowance are inherited.
Stop is checked before work, between directory entries/4-KiB reads and before
publication/final response. There is no user callback, session/run routing or
global active script inference. Opaque filesystem/Foundation calls are not
hard-preempted; main-thread latency, idle CPU and device soak are unmeasured.

## Filesystem containment and privacy

Files are opened relative to the selected directory descriptor with
`O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC`; only regular, single-link files are
accepted. Symlinks, hardlinks, FIFOs and directories fail. Device/inode,
size, mode, UID and nanosecond mtime/ctime are compared before/after reading;
the directory entry is rechecked. Selection pins the inventory file/root
identity, and the fixed root is reopened to detect directory substitution.
Checks use descriptors and `fstatat`, not path-prefix tests or `realpath`.
Readers do not hold the catalog mutex during filesystem access or parsing.

The result is an observed, double-checked snapshot with `atomic: false`,
not an atomic filesystem snapshot or a guarantee against privileged concurrent
rewrites. Replacement/truncation detected at the checks rejects the request;
it never falls back to another file. RAII closes descriptors and releases
admission on failure, cancellation or exceptions.

Inventory schema is `diagnostic_crash_inventory_v1`; the selected read uses
`diagnostic_crash_report_v1`. Both say `status: partial`. Inventory returns
ID, fixed process/format, byte-size string and ownership provenance; no
filename or path. It uses filesystem scan order, not chronological order,
and conservative `truncated` flags for limits/rejected owned candidates.
Absence of a report in a bounded scan does not prove no crash occurred.

Read returns `contentMode: allowlisted_summary`: fixed process, recognized
exception/signal/termination namespace, checked 32-bit termination code,
thread count and a checked faulting-thread index when present. Unknown string
values are omitted. `rawContentOmitted: true` and
`redaction: allowlisted_crash_summary_v1` describe this intentional projection.
Paths, usernames, report text, userInfo, incident/device IDs, registers,
symbols, used-image paths/UUIDs, tokens and clipboard/user content are not
exported. The API does not offer raw text or claim a complete crash analysis.

Failure schema is `diagnostic_crash_error_v1`, with fixed codes for invalid
options/selection, busy, unknown/expired selection, permission/source failures,
unsafe/unavailable/changed/invalid/oversized report, source change,
read/output budget, cancellation, timeout and unexpected failure. Paths and
exception text are never included in errors or logged.

## Validation and remaining gates

Q0 on Windows/MSVC 19.29, with `vcvars64.bat`, `CXX=cl`, and
`NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-l2c-check.cmd"`: JS syntax and
  `node scripts/check-diagnostic-crash-safety.mjs` PASS. Core covers 100,000
  basename/scope/byte-budget cases, traversal/ID/clock/TTL boundaries, JSON
  structure limits, exception unwind and 80,000 concurrent admissions with
  zero final admissions.
- `& "$env:TEMP/ptios-l2c-focused.cmd"`: `/O2` crash checker plus existing
  diagnostic query and stream checkers PASS. Existing frozen specs/oracles
  are unchanged; capability additions do not rewrite older contracts.
- `& "$env:TEMP/ptios-l2c-preprocess.cmd"`: macro/assert preprocessing of
  four POSIX/native/fixture files PASS. This is **not Apple compilation**.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **101/101 workflow-discovered local
  checkers PASS**, `TOTAL 101; failures: []` in `%TEMP%/ptios-a1-all.log`.
  Its temporary runner excludes the public-key validator requiring separate
  arguments. Later native-fixture refinements were followed by targeted crash
  checker/preprocessing runs; Apple-only branches still report NOT RUN.
- Git's `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS**, 523 grep
  and 165 file-existence checks. This does not claim CI execution/YAML parsing.
- `git diff --check` and new-text whitespace/EOF validation PASS.

Q1 POSIX descriptor tests and actual Foundation reader fixture are wired into
the new checker but **NOT RUN on Windows**. The POSIX branch exercises real
symlink/hardlink/FIFO/directory refusal, no-follow root walking, selection
replacement, replacement/truncation during read and cancellation. The native
fixture compiles the current reader with only root/clock/response-fault seams;
it covers IPS header/body, metadata mismatch, Unicode/private omission,
malformed/oversized files, empty/absent/denied sources, IDs/TTL/instance scope,
catalog refresh/failed-response rollback, parent stop/output, concurrent
admission and root replacement. Permission-denied is SKIP if run as root.

Q2 Apple package/build/CI **NOT RUN**. Q3 device directory availability,
permissions, actual supported report formats, privacy projection, filesystem
race behavior and latency/memory/CPU/soak remain **outstanding**. Prior
core/fixture/build claims for other commits do not qualify this candidate.

## File scope and recommendation

New files: shared policy/descriptor helpers, public crash-reader header and
implementation, portable/native fixtures, checker and this handoff.
Existing edits: app Makefile compiles the reader; two workflows invoke its
checker; query/result/stream capability discovery points to the native API;
roadmap records L2c. Existing log ingestion/query/stream handlers, JS/task
dispatch, license policy, entitlements, frozen specifications and the recent
geometry/S1 decoder fixes are preserved.

Final candidate: seven tracked unstaged files and eight untracked files;
index empty, HEAD/branch unchanged. These files form this L2c batch only.

Review the full tracked/untracked candidate, run Apple fixtures/build on the
same source, then qualify read-only behavior on an authorized device. Keep
IMPLEMENTED_UNREVIEWED and stop before S2; no source-only PASS closes Q1–Q3.
