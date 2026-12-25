# A2a — bounded app-query core and native provider boundary

2026-12-26. **IMPLEMENTED_UNREVIEWED — UNBOUND CANDIDATE; A2 NOT COMPLETE.**

Base `18c69d29d6127b7a5ab4df1007d374b4b066a497`, branch
`codex/consolidate-legacy-implementations`. Working tree/index were clean at
start. The user requested continuation after committing S2b2. This starts A2
with its shared contract/normalization and native orchestration, without
promoting S2 or any previous batch to reviewed/device-verified status.

## Scope

`shared/TLinkAppQueries.h` implements C++14 bounded observations, identity
checks, deterministic normalization, scheme extraction and two-query admission.
`shared/TLinkAppQueriesNative.h` implements the actual candidate Foundation
request/response/parent-budget boundary. A caller must supply an explicit
read-only provider and actor stop callback; there is no implicit global source,
default process scanner, LaunchServices discovery or fallback launch.

**Runtime providers, JS methods and wire routes are not implemented/registered
in A2a.** In particular, this does not make `device.listRunningApps()` or
`device.canHandleURL()` available. No production Makefile imports the candidate.
The API below is an internal native candidate, not a supported public API.

This split permits review of what observations can establish before connecting
the existing Root/TrollStore app backends. Existing Process.xm, Task.xm,
JS/native bridges, POCSocketServer.mm, task IDs, helper/remote allowlists,
license policy, launch/kill/openURL behavior and frozen specs/oracles remain
unchanged. S2 production write gate remains false. No external icli source was
copied or fetched.

## Internal contract

`TLinkRunAppQuery(request, provider, actorStopped)` accepts exactly these forms:

```text
{operation: "running", limit?: integer 1..64}
{operation: "urlHandler", url: ASCII absolute scheme-bearing URI, limit?: 1..64}
```

Unknown keys, wrong types, boolean/fractional/nonfinite/out-of-range limits,
missing URL, non-ASCII/control/space input, malformed percent escapes, invalid
or oversized schemes/URIs are rejected before provider invocation. URI input
is at most 2,048 bytes; scheme is 1..63 ASCII characters with alpha first and
then alphanumeric/`+.-`. This validates the scheme-bearing input/character and
escape bounds; it is not a protocol-specific URL, authority or universal-link
validator. Only the lower-case scheme is passed to the provider. The original
URL, host, path, query and fragment are never put in the result/error.

Providers default to `unsupported`. They declare `unsupported`, `unavailable`
or `reported` separately for running apps and handler lookup. A reported
provider must supply its callback. Support metadata is not permission to scan
or independent proof of provider correctness. An explicit native caller parent
budget and actor callback are mandatory, including unsupported responses.

Native errors are bounded fixed strings under `app_query_*`: invalid_request,
context_missing, provider_invalid, busy, cancelled, timeout, response_too_large,
clock_invalid or failed. C++/ObjC exception details are omitted. Success is a
typed `{ok:true, query:{schema:"app_query_v1", version:1, ...}}` envelope.
`ok` means the candidate produced its observation envelope, not that any app
is running or that a URL will launch.

All envelopes retain `complete:false`, `verified:false`,
`deviceQualified:false`, `atomic:false`, `cache:"none"`, `readOnly:true`.
Status is `partial`, `unsupported` or `unavailable`; empty partial inventory
cannot establish absence. Source is explicitly a caller-backend observation,
with monotonic start/finish timestamps, rejected/ambiguous counts and truncation.
There is no fabricated Root/TrollStore provenance or private path output.

## Running identity and foreground

Providers must corroborate registry identity and primary-application kind using
their existing app backend. A row needs the same valid bundle, positive int32
PID and nonzero opaque process-birth token before/after. PID alone is never
accepted. Registered executable identity before/after must equal both process
executable observations, whose final component matches the bounded executable
name. An installed record with no process observation produces no running row.
No file/container lookup or raw process inventory is performed by this core.

Unknown/helper/extension/service kinds, missing birth identity, source mismatch,
observed PID reuse and update/path changes are rejected. Conflicting otherwise
valid records for one bundle or one PID are omitted as ambiguous. Identical
duplicates coalesce. Results sort by bundle ID, independent of enumeration
order, and contain only bundle ID, PID, executable **basename**, identity status,
reported state and false verification flag. Private identity strings stay internal.

Stable foreground bundle/PID/birth observations matching a corroborated,
non-conflicting primary app in the candidate set permit
`foreground_reported`/`background_reported`. Missing/changing foreground or
conflicting foreground identity yields `unknown`. These are two-sample reported
observations; they cannot exclude an unobserved switch/PID reuse between reads.
Executable-string equality and a supplied birth token are not independent OS
attestation. Backends unable to corroborate them must omit/report unknown rather
than invent identities. This limitation is part of A2b's backend review gate.

## URL association

Handler rows require a primary-application kind, matching valid bundle IDs,
installed state before/after and association to the **exact requested lower-case
scheme** before/after. Mismatches, helpers/extensions or disappeared associations
are rejected. Bundle IDs sort and deduplicate, with no installed app metadata or
list of registered schemes returned.

A retained association gives `canHandle:true` as **reported scheme association**.
No retained row gives `canHandle:null` (unknown), including unavailable/unsupported
providers. There is no authoritative false result from incomplete inventory.
`lookupScope:"scheme_only"`, `launchability:"unknown"`; OS defaults, universal
links, host/path routing, entitlements and runtime launch success are not inferred.
No query calls `openURL`, launches/kills an app or probes a network resource.

## Bounds, stop and failure

- At most 1,024 candidate submissions per query, including oversized rejected
  rows, and at most 64 normalized output rows. Overflow is visible as truncation.
- Bundle IDs cap at 255 bytes, executable names at 128, each private identity
  string at 4,096. Oversized records are rejected before copying into the sink.
  Accepted-row sorting uses pointers rather than copying private identity strings.
- The sink bounds retained candidate memory. Providers must also bound their own
  transient allocations, enumeration, strings and foreground samples; this seam
  cannot constrain arbitrary work/memory inside a future callback.
  Callbacks are synchronous and cannot retain the observation, scheme or stop
  references beyond the call; caller budget transfer for any synchronous helper
  dispatch remains the runtime provider's responsibility.
- Native budget is at most 0.5 seconds and inherits the explicit parent deadline,
  cancellation and output allowance. Actor cancellation is latched, including a
  provider observing a transient stop. Checks surround provider/normalization/
  serialization; two synchronous queries may be admitted, with RAII release.
- The complete success envelope JSON is refused above 32 KiB or the parent's remaining output allowance.
  Normalization is bounded work (at most 1,024² PID-conflict comparisons), not
  an interruptible OS operation. Opaque provider calls are not hard-preempted.
  Providers must check stop and halt when the sink refuses further submissions.

No device, filesystem, setting or process mutation is a cleanup action here.

## Validation and remaining gates

Windows x64, Visual Studio 2019 BuildTools `cl`, CXX=cl,
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-a2a-check.cmd"`: new checker/core PASS.
- `& "$env:TEMP/ptios-a2a-regression.cmd"`: new checker normal and `/O2` PASS;
  existing `node scripts/check-native-budget-safety.mjs` PASS. Log:
  `%TEMP%/ptios-a2a-regression.log`. Each core run covers 100,000 normalized
  running/handler/admission lifecycles, 80,000 concurrent independent queries,
  PID/birth/update/source conflicts, helper/extension/service filtering,
  foreground unknown, ordering/deduplication, URI/candidate/item bounds and
  balanced admission. The existing checker preserves its legacy source guards;
  Apple legacy app runtime fixtures remain NOT RUN on Windows.
- `& "$env:TEMP/ptios-a2a-final-check.cmd"`: after the final foreground
  corroboration/envelope/latch refinements, Node syntax and the new checker
  normal + `/O2` PASS; `%TEMP%/ptios-a2a-final-check.log`. Final whitespace/EOF,
  exact workflow-only checker insertion and production-source preservation
  checks PASS; index empty and base HEAD unchanged.
- New `test/app-queries-runtime-test.mm` compiles the exact current candidate
  native header on macOS with ARC/Foundation, injected observation providers,
  ASan/UBSan and warnings-as-errors through the new checker. Its source covers
  request validation, parent/TLS restoration, transient actor cancellation,
  provider/actor faults, deadlines, output/admission refusal and non-disclosure.
  **NOT RUN here**; a source fixture is not a passing Apple test.
- The checker also confirms absence of candidate routing/imports from existing
  production app paths/Makefiles. Two existing production safety workflows gain
  only its invocation; no CI workflow was dispatched.

Q0 candidate checks passed; Q1 Foundation fixture and Q2 Apple build are NOT RUN.
Q3 device qualification remains outstanding. A2 is not complete or reviewed.
No previous 104/688 result is claimed as this batch's new regression execution.

Next **A2b** must bind existing app/process backends with trustworthy bounded
source/identity observations, implement caller/session/run/generation ownership
and validated public/wire routing, preserve existing license/helper policy, and
exercise actual production adapters. A backend without the necessary birth/
registry/foreground/association evidence must report unsupported/unknown. It
must not add a speculative private backend or expose raw processes/paths/scheme
inventory to make the candidate appear supported. Actual Q1/Q2 and authorized
device/foreground/PID-update/URL side-effect qualification remain separate gates.

Checkpoint: three tracked files modified (two workflow invocations and roadmap),
six new files (two shared headers, portable/native tests, checker and this handoff).
Index remains empty; no commit/push, CI rerun, device install/launch or setting
change was performed. Stop after A2a for review/continuation; C1 has not started.

Continuation: the user requested A2b on this same uncommitted working tree.
[A2b1](icli-a2b1-darwin-app-provider.md) adds a bounded Darwin provider candidate
and per-query support downgrade; the core/native/checker/tests are extended and
retested there. Public runtime/JS/wire activation remains outstanding.
