# M1b - Selected project metadata and typed info.plist diagnostics

Status: **IMPLEMENTED_UNREVIEWED - LOCAL READ-ONLY / APPLE DEVICE OUTSTANDING**.
Candidate based on clean `9c32e1b17dd1c5a5c39c59df793451fa4e03bd84`
on `codex/consolidate-legacy-implementations`. The user authorized continuing
after M1a. This adds the selected-project tranche only; no C1c, I1, new
Root/Troll service/CLI/task/JS/remote or system-file authority.

## User entry and authorization

After building the candidate StreamControl package, open **Scripts**, locate a
managed `.tl` bundle, swipe right (leading swipe) and tap **Diagnostics**.
The full swipe gesture is disabled. This is separate from the existing
trailing actions, Run, Settings, editor, folder/seed/repair and reload logic.
There is no path field, file-picker, new route out of the app or automatic
scan. One explicit row action authorizes one bounded observation of that
selected project. The action copies its existing path for immediate lexical
validation, then passes only checked relative components and bounded native
work to a worker. A changed historical table row is not an identity token;
the opened descriptor chain is checked during the actual observation.

The only accepted paths use the exact existing managed scripts root
`/var/mobile/Library/TLinkauto/scripts/` or its known
`/private/var/mobile/Library/TLinkauto/scripts/` spelling. The root itself
cannot be selected, nor a non-`.tl` directory, another bundle inside a bundle,
absolute arbitrary path, dot/dotdot, hidden component, repeated slash, wrong
prefix, NUL/control, invalid UTF-8, colon/backslash, overlong names/path or
more than eight selected relative components. No standardization/realpath or
symlink resolution of caller data. The production native entry point also
requires the current StreamControl main bundle identifier and effective UID
501; it refuses elevated/other processes instead of calling a helper.

## Descriptor and resource boundary

- Open the fixed canonical anchor by no-follow directory descriptors from
  `/` through `private/var/mobile/Library/TLinkauto/scripts`, not the
  known system `/var` symlink. Retain each opened parent and named identity.
  The ptios-owned TLinkauto/scripts and every selected component must be
  UID 501, not world writable, and if group-writable have GID 501. Starting
  at scripts, no other filesystem/device is traversed. These coordinates are
  the existing runtime directory ownership policy; no chmod/chown/repair is
  attempted when it is not met.
- Each directory descent performs no-follow named stat, no-follow openat
  (read-only, directory, nonblocking and close-on-exec), descriptor identity
  and mode/owner/device validation. Directory stamps are checked around
  readdir/recursive work, and every selected ancestor is rechecked against
  its parent before/after observation; managed stamps include mtime/ctime.
  Ordinary regular file metadata is sampled with double no-follow stat,
  never opened. Hardlinks, symlinks, devices, FIFOs, sockets, foreign owners
  and writable-by-others entries are excluded as unsafe; hidden entries and
  other nested .tl projects are not descended. No path/name, owner ID,
  permission bits or raw file content is returned.
- Aggregate limits: at most **256 admitted entries**, relative depth **4**,
  **1 GiB logical bytes** (saturating explicitly flagged lower/partial
  observation), no more than eight selected path components and 255 UTF-8
  bytes per individual name. Hidden/unsafe/nested/deeper/limit counters
  explain omissions. The selected directory itself is not counted. The
  result is explicitly non-atomic: an ordinary file may change in place
  after its two metadata samples without changing a parent directory stamp;
  we do not claim a filesystem-wide snapshot or current stable contents.
- Only the immediate fixed filename `info.plist` inside the selected bundle
  may be read. It must be a same-device, single-link owner-checked regular
  file, not world writable, length 1..16,384 bytes. A replacement/race between
  named stat and descriptor open cannot yield accepted content; the named
  and open file identity, size, mode, owners, links, mtime and ctime are
  rechecked after read, after parse and with the final anchor recheck,
  including verified absence. Cancellation or unverifiable changed root/
  file/scan identity fails closed with a fixed unavailable/cancelled error
  and no partially accepted aggregate or plist values. No script entry,
  image, recording, other plist, manifest.json or arbitrary file is opened.
- Two process-local admissions are acquired **before enqueue** and released
  before posting completion. Deadline **750 ms** from submission, inherited
  parent native cancellation/output/deadline, checked before/through work
  and encoding, output JSON cap **4096 bytes**. A blocked OS file operation
  cannot be hard-preempted; the bounded lane prevents an unbounded queue.
  No live device effects, periodic scan, monitor, logging, persistence, helper
  invocation, entitlement, network, shell or remote forwarding added. The
  UIKit completion is on the main thread; if the selecting view is no longer
  visible/topmost, it is ignored.

## Fixed typed plist metadata

The historical script bundle creator writes `info.plist` containing Entry,
FrontApp and Orientation. M1b understands a bounded UTF-8 XML plist scalar
dictionary: optional standard UTF-8 declaration and literal Apple plist DTD
(no resolution), fixed plist/dict structure, at most 32 unique keys, bounded
key/value text and scalar strings/integers/booleans. Only five predefined XML
entities are decoded; nested/other scalar structures, binary plist, custom
DTD/entity/markup and unsupported format are explicitly unsupported or
invalid. This is not a general XML or plist parser and does not invoke a
loader that could access external entities. Malformed/truncated data and
duplicates fail without any partially parsed field exposure.

Only these fixed projections are returned:

- Entry type: valid only for a bounded string (up to 255 bytes) whose relative
  components obey the same safe path grammar. The raw string is omitted.
  Classification is `main_js`, `javascript`, `raw_recording`,
  `other_relative_entry` or unknown. This is declared metadata, not proof
  that the entry exists, is executable, valid code, or would be chosen over
  the separate manifest by the existing runtime. It is never opened.
- Orientation: a canonical single legacy code 1..4, either string or integer;
  other types/codes are invalid or missing with a null output value. It is
  not an observation of actual screen orientation.
- FrontApp and all other key/value content are discarded; no foreign bundle
  ID or arbitrary name/value appears in the result. Missing, malformed,
  oversized, unsafe, unsupported or unreadable plist is distinguished from
  an observed valid typed field. Failure to verify placement returns no
  aggregate or parsed data.

Schema `project_diagnostics_v1`, version 1, scope
`ptios_selected_script_bundle`, top status observed/partial/unavailable,
`atomic=false`, `readOnly=true`, `remoteSupported=false`,
`pathsReturned=false`, `fileContentsReturned=false`. `logicalBytes`
is an exact unsigned decimal string with a marked cap. No raw path, project
name, file names, plist text or FrontApp value is displayed or serialized.

## Evidence and scope

| Acceptance | Coverage |
|---|---|
| root selection, traversal/prefix/UTF-8/duplicate and malformed XML | portable fixture with positive/negative cases and 100k deterministic fuzz samples; finite count/byte/depth policy |
| real descriptor containment, symlink/owner/hardlink/FIFO/hidden/nested | POSIX synthetic temporary project and sibling, actual directory descriptors, no raw file read apart from fixed plist |
| identity races | actual POSIX deterministic hooks for child directory replacement, plist pre-open symlink, in-place mutation during read/after parse, selected project rename and missing→created; no partial result on changed |
| caps and cleanup | 256 entries, depth 4, 1 GiB sparse file, cancellation, two-slot admission with 80k concurrent attempts, repeated real descriptor cleanup |
| native payload/async | Foundation/GCD fixture wired: actual temporary POSIX project through native worker, no raw contents in JSON, exact uint64 decimal string, main completion, inherited cancellation/output, no late admission; Apple runtime outstanding |
| UI and existing behavior | source checker reverses only the two additive UI methods/import to exact previous SHA256, legacy script run/edit/reload/repair source unchanged; only new leading swipe action, no auto scan or remote API |

Files: new portable policy, POSIX descriptor adapter and native snapshot
headers `shared/TLinkProjectDiagnostics{,Files,Native}.h`; local
`stream-app/app/ScriptsViewController.mm`; new
`scripts/check-project-diagnostics-safety.mjs` and
`test/project-diagnostics-{safety-test.cpp,posix-test.cpp,runtime-test.mm}`;
the existing diagnostic runner manifest regression and both safety workflow
lists (one additional bare checker command, unchanged triggers/gates);
roadmap and this handoff.

No production write permission, task surface, policy or frozen fixture was
changed. This iteration does not establish an inventory or version/absence
of other installed ptios packages or peers; those remain unsupported without
an authorized bounded provider. No new plist preference/read API is exposed.

## Executed verification

- Windows/VS2019 BuildTools MSVC C++14 `/W4 /WX /EHsc`: `& "$env:TEMP/ptios-m1b-check.cmd"` final M1b normal and `/O2`, predecessor UI/M1a, diagnostic runner synthetic manifest (108), all PASS. Initial strict compilation found a test-only local shadow warning; variables renamed, no flags weakened.
- Independent Linux scratch validation of exact Windows source hashes: GCC 14.2, C++14, `-Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -no-pie -pthread`, both portable and real POSIX fixtures PASS. Actual Linux first pass identified test-only misleading indentation and EOF immediately after XML key misclassified unsupported; corrected the lexer to invalid and the indentation, refreshed source hashes, both passed. LSan unavailable under ptrace; actual ASan/UBSan execution used `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1`, `UBSAN_OPTIONS=halt_on_error=1`. POSIX fixture independently verifies zero FD leaks (`/proc/self/fd`) after repeated real scratch lifecycles. Final portable fixture SHA256 `17b1b541fff0befe30ecb81e58459b133c0f9b0388a3c9e013e6afe899859194`, policy `3449f66a0afa31f0821ec17b2e9eaedfe1063e542a0a6692659a121ea5e5153f`, POSIX header/test hashes matched the Windows files and stayed unchanged after actual success. The source-only scratch transfer was restricted to the new tests/headers and shared UTF8 helper; no device or project data.
- `& "$env:TEMP/ptios-m1b-syntax.cmd"`: native adapter/UI/native fixture macro/assert preprocessing PASS, JS syntax PASS. Local Clang 12 strict Objective-C++ frontend stub probes of actual native header and result/async fixture PASS; no Apple SDK/framework runtime is established by these stubs.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **108/108 PASS**, zero failures, one full Windows run, 173.39 sec. Log `%TEMP%/ptios-m1b-full-108-20261226-100408.log`. The official Apple diagnostics manifest agrees exactly on 108 names and zero unsupported declarations. SHA256 of all candidate source/test/workflow files was byte-identical before and after this full run. License public external-key validation is not part of that manifest.
- Prior-base public [TrollStore #463](https://github.com/dha-cell12/ptios/actions/runs/51883936082), exact `9c32e1b17dd1c5a5c39c59df793451fa4e03bd84`: native validation / Sanity succeeded; automatic diagnostic collection correctly skipped. At the last check enforced package upload succeeded, public artifact metadata `StreamControl-tipa-enforced` (4,116,049 bytes) exists, but enforced and observe jobs still in progress, so no completed Q2 matrix claim. Separate [License Worker #146](https://github.com/dha-cell12/ptios/actions/runs/51883936150) validation failed, deploy skipped; outside M1b and not hidden. Prior-base CI does not establish Apple execution of this uncommitted M1b candidate.
- New M1b Apple macOS Foundation/GCD fixture, UIKit package/build and actual device selected root/owner/permission behavior remain Q1/Q2/Q3 NOT RUN / outstanding. No CI dispatch, commit, push, device or service actions performed. Next: review source/fixtures, obtain Apple CI/package for this candidate and explicitly authorized iPhone observation on a test .tl project. Only a separately designed ptios-owned bounded provider could extend unsupported service/package metadata; no arbitrary preferences or package manager expansion.
