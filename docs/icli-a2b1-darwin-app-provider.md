# A2b1 — bounded Darwin running-app provider candidate

2026-12-26. **IMPLEMENTED_UNREVIEWED — PROVIDER SOURCE ONLY / UNBOUND.**

Base remains `18c69d29d6127b7a5ab4df1007d374b4b066a497` on
`codex/consolidate-legacy-implementations`. The user requested continuation with
A2a still present: three tracked modifications and six untracked A2a files;
index empty. This continues A2, not C1, and does not promote earlier work to a
reviewed/build/device result. No commit/push, CI rerun, install/launch or device
setting action was performed.

## What changed

- `TLinkAppQueriesBackend.h`: shared C++14 registry/process join, registry
  generation/ambiguity checks, bounded lists and checked process-birth conversion.
- `TLinkAppQueriesDarwin.h/.mm`: candidate provider using the same LaunchServices
  selector vocabulary and Darwin process APIs already present in the app/AX
  backends, with bounded fixed metadata reads and fresh identity observations.
- Existing A2a observations/native boundary now support per-query downgrade to
  unsupported/unavailable, without returning stale rows or claiming an empty
  successful inventory. Standalone normalization also refuses downgraded rows.
- Portable backend tests and an Apple Foundation/Darwin fixture are added to
  the existing A2a checker; that checker is already wired into two workflows.

**No production Makefile imports the provider.** Process.xm, Task.xm, current
JS/native bridges, POCSocketServer.mm, license/helper/remote policies, task IDs,
legacy app queries/actions and frozen specs/oracles are unchanged. No JS method,
wire command, public capability or additional privilege has been activated.
The S2 brightness production gate remains false.

## Provider behavior

`TLinkDarwinAppQueryProvider()` constructs a candidate descriptor without
performing discovery or IO. Its running callback is executed only inside the
A2a validated request's explicit native-parent/actor scope. Runtime availability
is determined there; the descriptor's callback presence is not an advertised
device/backend capability.

The callback resolves existing `LSApplicationWorkspace`/`LSApplicationProxy`
classes without loading a framework. It uses only existing `defaultWorkspace`,
`allApplications` (or `allInstalledApplications`), `applicationProxyForIdentifier:`,
`bundleIdentifier` and `bundleURL` selectors. Object return/argument ABI is
checked before dispatch. There is no KVC fallback, speculative URL-handler
selector, global scheme enumeration, app launch, process signal or arbitrary
file/path request.

A missing class/required selector/path symbol is unsupported. A nil workspace,
malformed/over-cap registry array or refused/over-cap kernel PID sample is
unavailable. Empty partial observations do not establish absence. A valid
registry may still omit apps whose metadata/identity cannot be read, and
per-process permission/fault failures do not become false absence assertions.
Rejection counters describe observations passed to normalization, not a complete
count of installed apps or all OS exclusions.

## Registry metadata and filesystem bounds

Only a registry proxy's local file URL for a primary `.app` directory is
accepted. Input strings are bounded before copying; the registered bundle ID
must match its plist. Nested app/extension/PlugIns/XPCServices/Helpers/Frameworks
paths, dot traversal, repeated slashes and control characters are refused.
Relevant embedded-path checks are case-insensitive. There is no path supplied
by the native query request, JS, remote client or a process command line.

The reader opens the registry directory read-only with directory/no-follow/
nonblocking/close-on-exec flags. The only relative file opened is literal
`Info.plist`, also read-only/no-follow/nonblocking/close-on-exec. It requires a
single-link regular file, 1..65,536 bytes, with at most 64 read attempts and stop
checks between chunks. Descriptor and named-entry device/inode/size/mtime/ctime
are compared before/after; named directory identity is also rechecked. RAII
closes descriptors, including cancellation and C++/ObjC unwind. Per-read/recheck
autorelease pools bound retained Foundation temporaries between candidates.

The bounded plist must declare matching CFBundleIdentifier, a bounded executable
basename, and package type APPL. Extension/XPC keys, background-only/UI-element
flags, hidden tags and the existing backend's owned/UI service exclusions are
refused. No data-container metadata or URL scheme registrations are read. Only
bundle/executable identity fields and file generation facts enter the join;
plist contents and private directory paths are never returned or logged.

This is best-effort consistency around a registry-provided path. It is not
adversarial-filesystem attestation or an atomic check of every ancestor. An
update or path alias can conservatively omit an app; no suffix/prefix matching
or speculative symlink resolution is used to manufacture a match.

## Process identity and joining

The provider uses a bounded `KERN_PROC_ALL` snapshot, capped at 1,024 records
before allocation, with exact size/alignment checks and no retry if it grows.
It does not return raw process records, command arguments or unregistered
process paths. PID lists are sorted/deduplicated before observing candidates.

For each candidate PID, `KERN_PROC_PID` supplies PID/start time before and after
`proc_pidpath`. A missing/zero/invalid birth, zombie, PID mismatch or changed
birth refuses that process observation. Start seconds/microseconds are combined
with checked uint64 arithmetic. API layout was cross-checked against Apple's
[proc.h](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/proc.h)
and [sysctl.h](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/sysctl.h);
SDK compilation/runtime behavior remains an Apple qualification gate. No Apple
implementation source was copied into the repository.

The executable path must exactly match a valid primary app's registered
directory plus declared executable. The registry proxy/plist is reacquired by
bundle ID and the process is sampled again. PID/birth/path, bundle/executable,
directory generation and plist generation must still agree. Conflicting
registry records for one path or one bundle are omitted. Duplicate identical
records coalesce. This rejects observed helper/prefix matches, PID reuse,
uninstall/update/path changes and source conflicts rather than silently
substituting another process. Stable samples cannot exclude an unobserved change
between reads and are not independent proof of running executable bytes.

The shared join retains at most 1,024 registry records, PIDs and candidate rows.
A2a still caps normalized output at 64 rows and the complete success envelope
at 32 KiB; parent output/deadline/cancellation, latched actor stop and two-query
admission remain enforced. Oversized records are rejected before sink copies;
unavailable observations clear/ignore prior rows. Framework-internal registry
allocation, plist decoding and synchronous kernel/filesystem operations are
opaque; the input/retention caps do not promise hard preemption or a hard heap
limit inside those calls. The existing 0.5-second child deadline is checked
around work, including after callback return.

## Deliberate unknown/unsupported results

There is no trusted foreground provider connected here. Every row from this
provider remains `state:"unknown"` and foregroundStable=false; it does not
reuse cached/global frontmost state or invoke an AX/capture fallback.

The URL handler callback remains unsupported. Existing launch/openURL helpers
do not establish exact-scheme association, so no app is launched to probe it
and no new private selector or entitlement is introduced. A2a returns
`canHandle:null`, `launchability:"unknown"` for this provider's URL query.

All observations retain partial/unsupported/unavailable semantics with
complete=false, verified=false, deviceQualified=false and readOnly=true. The
provider is not a completed listRunningApps/canHandleURL public feature.

## Validation

Windows x64 / Visual Studio 2019 BuildTools `cl`, CXX=cl,
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-a2b1-core.cmd"`: portable backend join PASS.
- `& "$env:TEMP/ptios-a2b1-check.cmd"`: Node syntax and the expanded
  `node scripts/check-app-queries-safety.mjs` normal + `/O2` PASS. Log:
  `%TEMP%/ptios-a2b1-check.log`. Each run tests the original 100k A2a normalization/
  admission and 80k concurrent queries, plus 100k A2b1 registry/process rechecks,
  80k independent concurrent joins and 100k birth-token arithmetic cases/bounds.
  Fault cases cover unsupported/unavailable/throw, over-cap source lists,
  registry ambiguity/generation, PID/birth/path changes, helper/nested-path
  refusal, source downgrade/stale rows and stop at collection stages.
- The checker verifies readonly syscall flags, fixed Info.plist entry, link
  guards, PID cap/birth checks, absence of launch/log/data-container operations,
  and absence of candidate routing/imports from existing production paths.
  It also rejects use of real LaunchServices class names for fixture overrides.

**Q1 NOT RUN on Windows:** the expanded native-boundary fixture and new
`app-queries-darwin-test.mm` are compiled/executed on macOS by the checker with
ARC/Foundation, ASan/UBSan and warnings-as-errors. The new fixture uses a real
self-process birth/path and a synthetic Info.plist beside its own temp
`Fixture.app/Fixture` command-line executable. It exercises exact reader/join/
native response paths, proxy type/ABI guards, helper/package/size/malformed
metadata, hardlink/symlink refusal, generation changes, descriptor cancellation/
exception unwind and controlled registry unsupported/unavailable discovery.
Namespaced fixture classes avoid overriding system LS classes. Live all-PID
sampling can explicitly report unavailable/capped; it is never evidence of a
complete inventory. No installed app's metadata or UI is used by the fixture.

These are fixture sources, not passing Apple results. Q2 production Apple
build/package and Q3 Root/TrollStore installed-app identity, update/PID reuse,
foreground, permissions, latency and device side-effect qualification remain
NOT RUN/outstanding. No previous all-checker/static count is claimed as a new
run for this batch. Final whitespace/scope checks preserve the original HEAD
and empty index.

## Checkpoint and next work

Combined A2a+A2b1 working tree: three tracked edits (two checker invocations and
roadmap), twelve new files. This continuation adds six files: backend header,
Darwin header/implementation, portable/backend Apple tests and this handoff;
it amends A2a's core/native/checker/tests and adds a continuation note.

**A2b2 remains outstanding:** reviewed runtime binding, caller/session/run/
generation scope, capability discovery and validated JS/wire routing using
existing license/helper/remote policy. Do not infer a public capability from a
provider descriptor. Native Apple fixture/build review must address the actual
SDK/OS behavior; a backend lacking trustworthy identity/foreground/association
evidence must stay partial/unknown/unsupported. C1 has not started.

Continuation: [A2b2](icli-a2b2-local-app-query-bindings.md) binds the current
provider to local Root/Troll script APIs on the same uncommitted working tree.
Raw/helper/remote routing remains closed; Apple/device gates are outstanding.
