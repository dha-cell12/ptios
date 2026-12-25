# C1a — clipboard metadata core and native reader candidate

2026-12-26. **IMPLEMENTED_UNREVIEWED — UNBOUND / ACCESS POLICY CLOSED.**

The user requested continuation after A2b2. At start HEAD was
`18c69d29d6127b7a5ab4df1007d374b4b066a497`, with sixteen tracked modifications
and twenty-two new A2 files, empty index. During this batch an external commit
advanced HEAD to `f4438c79c2dcbe56bd356289c3a8ba99d88334de`, incorporating that
A2 work. The agent did not commit, reset or alter that commit. C1a remains a
separate working-tree diff against the new HEAD.

## Scope and contract

`shared/TLinkClipboardMetadata.h` implements a C++14 metadata snapshot model,
type-category allowlist, consistency/redaction rules and two-slot admission.
`shared/TLinkClipboardMetadataNative.h` implements the current candidate
Foundation/main-queue reader and bounded `clipboard_info_v1` envelope.

**No `device.clipboardInfo()` binding, raw task, helper/remote route, daemon
endpoint or runtime/Makefile import is added.** Existing clipboard text/image,
keyboard/paste, TestHost round-trip and daemon behavior remain unchanged. There
is no new entitlement, background-access assumption, named pasteboard, observer,
privacy-option change or prompt suppression. A2 source is preserved; its
commit does not establish its Apple/device gate. S2 production write gate is false.

The native entry is internal, requires an explicit parent budget and actor stop
callback, and takes a trusted native access-policy callback. Missing policy
returns unsupported without joining the main queue or acquiring a pasteboard.
Denied/unavailable policy prevents acquisition; policy is checked again around
each sampling stage and after the sample. An Allowed result is a caller decision,
not permission granted or independently verified by this library. There is no
request-provided `allow` flag, preference/environment switch or default runtime
exemption. Real foreground/access decisions still belong to C1b review.

Callbacks are synchronous and must not retain borrowed context/stop references.
Future policy providers must use existing access/foreground evidence, bound
their work and avoid starting a permission escalation/prompt-bypass flow. No
clipboardd/content-read fallback is used if metadata access is unavailable.

## Read-only sampling and provenance

After access approval, the reader retains one pasteboard object and checks
selector return ABI before reading only:

1. changeCount before;
2. numberOfItems before;
3. pasteboardTypes;
4. numberOfItems after;
5. changeCount after.

The default object factory resolves the existing public UIPasteboard class; it
does not load a framework or create a named board. It only runs after a native
access-policy approval. Missing objects/metadata are unavailable; unsupported
selector ABI is unsupported. Provider/policy exceptions produce unavailable
metadata without logging/returning exception contents. Actor/budget failures
use fixed clipboard_info_* errors.

Apple documents [types/pasteboardTypes](https://developer.apple.com/documentation/uikit/uipasteboard/types)
as representation types of the **first item**, while
[numberOfItems](https://developer.apple.com/documentation/uikit/uipasteboard/numberofitems?language=objc)
counts pasteboard items. Output explicitly declares typeScope=first_item and
complete=false; it does not imply inventory of all item types. NSInteger ABI is
checked at runtime, not guessed by an object-to-number coercion.

The output contains only fixed representation categories:
text/image/url/rich_text/file_url/pdf/data/other. Exact known public identifiers
map through an allowlist. Unknown, dynamic/custom or over-128-character type
identifiers map to other without copying them into a snapshot or output.
An unknown category does not establish that no image/text is present. Duplicate
categories coalesce in deterministic order. No text, emoji string, image/data
bytes, URL value, raw item dictionary, hash or custom type identifier is returned.

Successful metadata fields include decimal-string changeCount/itemCount,
reportedEmpty, representationKinds/representationKindsKnown, consistency,
samplesAgree, monotonic start/finish and fixed source/access-policy labels.
Large counters remain exact beyond JS double precision. If items exist but the
first item reports no types, item/generation metadata can remain available while
representationKindsKnown=false. A sampled zero item count plus empty type list
is only reported empty, not independently verified content absence.

Overall status always remains partial, with readOnly=true, atomic=false,
cache=none, verified=false, deviceQualified=false, contentIncluded=false and
rawTypeIdentifiersIncluded=false. Availability separately distinguishes
available/unsupported/unavailable/denied/unknown/inconsistent.

## Consistency, privacy and bounds

Changed generation/item count, or zero items accompanied by nonempty types,
produces inconsistent and hides categories/counts/emptiness. Missing/invalid
generation, malformed types, out-of-range counts and policy loss also hide
metadata. Unavailable/denied is never represented as an empty clipboard. There
is one sampling attempt and no retry, restore or write operation.

The count is not content identity. Apple documents that
[changeCount](https://developer.apple.com/documentation/uikit/uipasteboard/changecount)
may update at the end of an event loop, be batched and reset after reboot.
Matching counters/metadata therefore cannot exclude a change between reads or
prove text/image equality. No write receipt is consumed and postWriteVerification
is explicitly not performed. Legacy content read-back is not replaced or relabeled.

Image dimensions are unsupported with null value and reason image_content_not_read.
There is no image decoder, UIImage/CGImage access or byte/header peek. Text
Unicode/emoji round-trip, image-size validation and post-write equality are not
claimed by a metadata-only fixture. Those require separately authorized work
and an owned write/restore policy, not a content read hidden in this API.

The reader accepts at most 64 first-item type entries and 1,024 reported items.
Malformed lists/counts are refused without truncating into a false complete
result. Raw native snapshots contain only scalars and category bits. Type strings
are not copied wholesale; each temporary conversion of an allowlisted constant
is bounded and drained per type. Framework-created arrays/IPC remain opaque:
these bounds do not establish a hard heap limit inside UIKit.

Admission is acquired before any synchronous main-queue dispatch, capped at two
operations and released with RAII. The child budget is at most 0.25 seconds and
inherits the exact parent cancellation/deadline/output. Queue residence consumes
the deadline, with stop checks before/after dispatch and serialization. Actor
cancellation is latched. Opaque calls or a blocked main queue are not forcibly
preempted. The complete success envelope is limited to 4 KiB and the parent's
allowance. Counter/string limits and a no-content protocol avoid payload reads.

## Validation

Windows x64, Visual Studio 2019 BuildTools `cl`, CXX=cl,
NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`:

- `& "$env:TEMP/ptios-c1a-check.cmd"`: Node syntax and new checker normal +
  `/O2` PASS; `%TEMP%/ptios-c1a-check.log`. Each core run covers 100,000 metadata/
  redaction/admission lifecycles, 80,000 independent concurrent snapshots, known/
  custom/mixed categories, exact large counters, empty/unknown distinction,
  generation/reset/item drift, count/type bounds, denied redaction and unwind.
- `& "$env:TEMP/ptios-c1a-regression.cmd"`: existing native-budget/legacy
  source guards and A2 checker PASS; `%TEMP%/ptios-c1a-regression.log`. The Apple
  clipboard text/image/native/runtime branches remain NOT RUN on Windows.
- The new checker rejects content getters/writers, decoder/network/logging
  surfaces, confirms policy-before-acquire and admission-before-queue, and
  checks absence of C1 runtime/JS/task/daemon activation. Two existing safety
  workflows add only its command; no workflow was dispatched.
- Final whitespace/EOF and exact scope checks PASS: three tracked changes and
  six new files, with the external f4438c79 HEAD and empty index retained.

`test/clipboard-metadata-runtime-test.mm` is wired for macOS with ARC/Foundation,
ASan/UBSan and warnings-as-errors. **NOT RUN here.** It compiles the exact current
candidate with namespaced fake board/acquisition and access policy, not a fake
system UIPasteboard class or an actual system clipboard. It tests one-object/
main-queue/parent transfer, empty/multiple/custom/oversized types, generation/item
drift, unknown/denied metadata, ABI/provider faults, access withdrawal, output/
deadline/cancellation, and two admitted callers ahead of a blocked main queue.
Fake content getters fail if called; their text/image data are not read.

Q0 candidate tests passed. Q1 Foundation/queue/runtime fixture, Q2 Apple builds,
and Q3 foreground/OS/privacy/permission/prompt behavior and real clipboard
consistency are NOT RUN/outstanding. This phase makes no guarantee about privacy
UI behavior on an untested OS and does not suppress such UI. No device clipboard
was sampled or changed. No older 105/688 result is claimed as this batch's run.

## Checkpoint

Diff against f4438c79: three tracked changes (two workflow commands and roadmap),
six new files (core/native header, portable/native test, checker and handoff).
Index remains empty. Existing runtime/clipboard daemon/source lists, frozen
specs/oracles and production mutation gate are preserved. The agent did not
commit or push; the external A2 commit is retained.

**Next C1b:** define/implement reviewed caller/session/run/generation and access
policy binding, capability discovery and minimal read-only script API under
existing license/helper/remote policy. Without a trustworthy permitted metadata
context, return unsupported/unavailable before probing a pasteboard. Do not use
clipboardd's content endpoints as a metadata fallback. TestHost/device evidence
and optional owned post-write verification remain separate gates. C1 is not
complete/verified; I1/M1 have not started.

## C1b continuation

The later [C1b local binding](icli-c1b-local-clipboard-info-binding.md) adds
`device.clipboardInfo()` and capability discovery under caller/license/parent
controls. The C1a reader's access policy remains empty in both production
adapters, so they report unsupported without probing a pasteboard. The unbound
scope and validation above describe the C1a checkpoint, not the combined diff.
Apple/device qualification remains outstanding.
