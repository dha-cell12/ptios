# C1b — local clipboard metadata binding

2026-12-26. **IMPLEMENTED_UNREVIEWED — LOCAL API / READ ACCESS UNSUPPORTED.**

The user requested continuation after C1a. Base/HEAD is
`f4438c79c2dcbe56bd356289c3a8ba99d88334de`, branch
`codex/consolidate-legacy-implementations`. Work began with three tracked C1a
modifications, six new C1a files and an empty index. This batch extends that
working tree; it does not establish review or Apple/device acceptance of A2/C1a.

## Contract and access decision

Root in-process and TrollStore scripts expose `device.clipboardInfo()`. The
first argument may be omitted, undefined or null; other values return
`clipboard_info_invalid_request` without converting an object or evaluating
its properties. There are no caller-supplied permission flags. The native
`clipboardInfoV1` method is local-only, excluded from the helper RPC allowlist;
no raw task ID, remote endpoint or clipboardd route is added.

`device.runtimeInfo().clipboardInfo` separates API presence from provider
support: `apiAvailable` describes the local binding, while
`metadataReadSupported`, `remoteSupported`, `contentReadSupported`,
`imageDimensionsSupported`, `postWriteVerificationSupported` and
`deviceQualified` remain false. Helper execution reports API unavailable.

Neither Root's automation context nor streamd's script session establishes a
permitted foreground UIKit metadata context. Both adapters therefore call the
C1a reader with its **empty access policy**. A licensed, current caller receives
`ok:true` with `clipboardInfo.availability="unsupported"`, `status="partial"`,
`source="not_observed"`, `accessPolicy="runtime_context_unqualified"` and
`availabilityReason="no_trusted_foreground_metadata_context"`. The reader
does not join the main queue, acquire a pasteboard or invoke a metadata getter.

Change/item counts, reported emptiness and sample agreement are null;
representation kinds are empty with `representationKindsKnown=false`.
Unsupported is not evidence of an empty clipboard. Content, exact type
identifiers, hashes, image dimensions and post-write equality are not observed
or verified. No fallback to existing text/image/daemon APIs is attempted.

## Caller, license and resource controls

The shared entry requires an explicit parent budget, actor-stop callback and
authorization callback. It latches cancellation and creates a child deadline
of at most 0.25 seconds. A separate two-slot binding admission is acquired
before license work and released on returns/exceptions. The C1a reader retains
its independent two-slot admission. Both normal and optimized portable tests
exercise the two domains, including simultaneous ownership and unwind.

Root reuses the existing native-only `appQueryRunId` initialized when the
device bridge is created. It validates that immutable run against the same
runtime actor, running/abort state and task-context cancellation token. Its
native dispatch precedes compatibility context creation and requires the
actual context/parent; it does not select an unrelated active runtime or TLS
parent. Authorization reuses `TLinkRootfullLicenseTaskAllowed(24)`.

TrollStore reuses the session ID/run/generation captured before JS starts and
the current production frame-owner stop predicate. Session identity is checked
again during execution. It does not replace the frame-owner TLS slot. The
existing native parent is inherited; if absent, the local call creates an
explicit 0.25-second, 4-KiB parent. Authorization reuses the `automation` feature.
Parent timeout/output failures retain their error classification instead of
being relabeled as actor cancellation.

The complete success envelope is serialized again after access-policy labels
are added, capped at 4 KiB and checked against the inherited output allowance.
Stop is checked before returning. Fixed errors cover missing context, invalid
request, stale/stopped actor, busy admission, license denial, timeout, output
limit and exceptions; exception contents are not returned. Opaque calls are
not forcibly preempted.

## Changed files and compatibility

- `shared/TLinkClipboardMetadataBindings.h` contains the capability/envelope,
  caller/license and pre-license admission boundary. The C1a core adds a second
  admission domain without changing its metadata normalization contract.
- `TLinkClipboardMetadataRoot.inc` and `TLinkClipboardMetadataTroll.inc` bind
  current production caller contexts. Six existing runtime/request/JSExport
  files add the local method, dispatch and capability fields; no source-list
  or entitlement changes are required for these header/include additions.
- `scripts/lib/clipboard-bindings-baseline.mjs` and its new specs reverse only
  the exact six-file C1b patch to f4438c79 for historical guards. The existing A2
  restorer applies this layer first. Old A2/frozen specs and fixture oracles are
  unchanged; new Foundation fixtures extract and compile current C1b source.
- `scripts/check-clipboard-metadata-safety.mjs`, portable/native tests and the
  status-only `test-host/ClipboardInfo.js` companion cover the new boundary.
  The two C1a workflow checker commands remain; no CI was dispatched.

Existing clipboard text/image, paste task, clipboardd, helper allowlist,
Makefiles, permissions and S2 production write gate are unchanged. No new
permission request, foreground exemption, preference or background observer is
introduced. The C1a fake-board reader remains a candidate for later qualified
native callers; it is not activated by this script binding.

The companion is opt-in and records only fixed status/boolean fields in
`qualification/testhost-clipboard-info.json` within the script project. It
never persists a raw reply, type list, counter or content. It reports PARTIAL
for the current unsupported policy and FAIL for a contradictory capability or
data response. Before invoking the binding it requires all six closed support/qualification
flags to be explicitly false (including content reads, image dimensions and
post-write verification); an advertised or missing flag is not treated as a
normal unsupported sample. It does not provide independent clipboard ground truth.

## Validation and outstanding gates

Windows x64, Visual Studio 2019 BuildTools `cl`, CXX=cl and
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-c1a-check.cmd"` runs Node syntax plus
  `node scripts/check-clipboard-metadata-safety.mjs` normally and with CL=/O2:
  PASS. Each portable run covers 100,000 metadata/admission lifecycles and
  80,000 concurrent snapshots, both admission domains and final zero charges.
  The checker runs `node test/testhost-clipboard-info-test.mjs`: PASS, including
  no content/mutation fallback, redaction, false-capability rejection and
  status-only reports. Log: `%TEMP%/ptios-c1b-check.log`.
- `& "$env:TEMP/ptios-a1-all.cmd"` discovers and runs 106 workflow checker
  invocations locally: **106/106 PASS, no failed checker or targeted retry**.
  Logs: `%TEMP%/ptios-c1b-all-console.log` and `%TEMP%/ptios-c1b-all.log`.
  After tightening the TestHost capability guard, the default and /O2 clipboard
  checker passed again, including 12 negative cases (six flags, true or missing)
  asserting zero clipboardInfo calls. A fresh full run also passed 106/106 with
  no retries (log: `%TEMP%/ptios-c1b-postguard-106.log`). These are local regression
  results, not GitHub CI or an Apple build.
- Exact C1b reverse-layer round trips and unrelated-mutation refusal PASS;
  guards confirm no policy override, content getter/fallback, helper/task/daemon
  activation or source-list change. Final whitespace/scope checks PASS.

`test/clipboard-metadata-bindings-runtime-test.mm` is wired for macOS
ARC/Foundation/JSCore with ASan/UBSan and warnings-as-errors. It extracts the
current Root JS method/native dispatch, Troll JS block and production owner
predicate, and links actual Root task-context/request/response sources. Cases
include stale run/session/generation, stop during license, denied/throwing
license, busy-before-license, invalid options with throwing getters, missing
context, parent deadline/output and TLS/admission restoration. The binding
keeps its real empty access policy; the fixture does not sample an OS clipboard.

**Q1 Foundation/JSCore fixtures NOT RUN on Windows.** The strict macOS-only
entry point and isolated CI workflow are documented in [C1 Apple Q1](icli-c1-apple-q1.md).
After Q1 harness preparation Q0 normal, /O2 and the full 106/106 Windows
suite passed again; these do not prove the Apple fixture run.
Q2 Apple runtime builds and
Q3 real-device/foreground/privacy/permission/consistency qualification remain
outstanding. Windows checker success includes explicitly skipped Apple
branches. No device clipboard was read or changed. No earlier build report is
applied to this diff; C1 remains unreviewed and not device-qualified.

## Checkpoint and next work

Against f4438c79, combined C1a/C1b scope is eleven tracked modifications and
fifteen new files, empty index. The agent did not commit, push, rerun CI or
perform device operations. Review this source/fixture candidate before enabling
metadata access.

Next C1c work must establish a trustworthy permitted foreground native caller
and a TestHost qualification path before supplying any Allowed policy. Script
activity, a JS option or an unverified UIApplication state is not sufficient.
Until that evidence exists the Root/Troll API remains unsupported. Optional
owned-write verification and image metadata require separate scope and tests;
I1/M1 have not started in this batch.
