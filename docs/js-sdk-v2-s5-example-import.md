# S5b — Explicit canonical SDK v2 example import

Base 28dbb6af (S5a). Scope: local UI and managed script project creation,
separate from script execution, SDK API support, recorder/replay retirement,
and physical qualification.

## User workflow

Open Scripts at the managed root, tap Add, then Import SDK v2 Examples.
Confirm Import. Rootfull and TrollStore both use the same shared implementation
and package bytes. The resulting folder is SDK v2 Examples containing the
same 33 .tl projects, module/assets/storage fixtures and the suite README.
An existing folder, file or link at that name causes a refusal: no merge,
overwrite, automatic rename or hidden retry. An existing project may be
renamed by the user separately if a fresh import is wanted.

The new action exists only at the top-level managed Scripts view, not inside
another script/folder. Root's existing Add script license gate remains; both
confirmation handlers recheck the existing local cached script-license
snapshot without refreshing the network. Import does not start a script,
change launch settings, select a new foreground app, ask for a privilege,
modify existing projects or call a remote/native task. Runtime manifest,
capability, native license and execution checks are still independently
applied when the user later starts a project. Source-profile evidence:
6 execution:auto projects (the existing restricted helper may be selected
only by current native policy); 27 execution:native projects. Importing
does not establish or claim device support for any project.

Rootless and RootHide still ship the common resources from S5a but UI import
explicitly reports unsupported. Their bootstrap aliases are not adopted as
trusted descriptor paths in S5b. There is no silent fallback into a different
bootstrap or data root. Canonical suite can still be manually copied by the
user into a new managed project as described in S5a.

## Fixed source and destination

Only the two actual app identities, com.tlinkauto.tlinkauto (Rootfull build)
and com.tlinkauto.streamcontrol (TrollStore), as mobile uid 501, are eligible.
Rootfull source is /usr/share/tlinkauto/Examples-JavaScript-v2. TrollStore
source is the actual main-bundle path under the fixed /private/var/containers/
Bundle/Application/<UUID>/StreamControl.app root (stock /var alias normalized
explicitly) plus Examples-JavaScript-v2. No caller or JS path parameter,
arbitrary resource selection, helper lane or generic IPC is exposed.
Destination is only the already existing managed
/private/var/mobile/Library/TLinkauto/scripts, the stock /var UI alias.
Missing/unsafe/non-writable structure fails; no mkdir of user root, chmod
of an existing user folder, permission repair or task44. TrollStore's
completion refresh uses the split read-only listing method, not its old
reload that can request task44; Root's existing read-only refresh is retained.

## Exact package inventory and transaction

The checked-in generated TLinkJSExamplesInventory.h contains the sorted
path/length/per-file SHA-256 records from the canonical source (87 files).
Node source preflight checks manifest v2, exact entry, recognized profile
and required capability names; explicit helper manifests, auto with required
native-only operations, blocked required capabilities, disabled-preview
violations, duplicate decoded JSON keys and over-bound metadata fail before
packaging. Actual JS runtime native validation remains authoritative.
Packaging stage and artifact verification both check that this compiled
inventory matches canonical source bytes. Scoped Git attributes pin the suite text to LF across Windows/macOS and preserve PNG binary bytes. Regenerate only after reviewing a
legitimate canonical source change:

    node scripts/generate-js-sdk-v2-example-inventory.mjs
    node scripts/generate-js-sdk-v2-example-inventory.mjs --check

The shared native importer does not trust a package-provided manifest/index
on its own. Each file must match the compile-time exact size and SHA-256
computed by CommonCrypto. Directory and file inventory must be complete and
exact, no missing/extra entries, no symlink, hardlink, nonregular file,
cross-volume source entry or writable group/world source entry. Source root
owner must be package root or the expected mobile owner. Manifest and assets
are copied as exact reviewed bytes, not interpreted or rewritten on-device.

The native job holds descriptor chains from /, retaining source/destination
directories and rejoining named identities. Destination TLinkauto/scripts
must be owned by mobile, on the same volume, with no world-write and no group
write except the approved mobile group. Source bytes are fully bounded before
any destination writes: per-file <=1 MiB, entire suite <=8 MiB, exact
generated inventory count. One import is admitted per process and uses a
10-second cooperative monotonic window beginning at confirmation submission.

The transaction creates one random hidden directory under the pinned managed
root, private 0700, with exclusive new directories/files, no links followed.
The stage root remains 0700 even after publication; descendant directories
0755 and files 0644 are owned by mobile. Rejoin stage ancestry and target
before new writes, compare every staged byte with its trusted source, and
verify exact identity/metadata/inventory again before publication. On Darwin
the only publication is one renameatx_np(RENAME_EXCL) from the hidden stage
to the fixed final child; unsupported atomic primitive fails closed. No
fallback copy/merge and no global cleanup. A final rejoin checks publication
identity, exact tree and stable source/target. A known failure cleans only
individually tracked, still named owned stage identities; no recursive
unknown-tree delete, no removal of any final name. If anything changes,
stop and leave unproven temporary data untouched. An uncertain result or
cleanupPending message means inspect the scripts list, do not retry blindly.

This provides atomic namespace publication, **not crash durability**, no
fsync promise, and no hard bound on native blocking syscalls. The descriptor
chain, exclusive names and mode checks prevent ordinary link/path substitution
and refuse detected concurrent drift. POSIX rename/unlink prechecks are not
inode-conditional; a malicious concurrent process with the same mobile UID
or root access can still race a syscall gap. This is not a sandbox against
arbitrary same-UID/root modification of the device.

## Verification

Windows local focused command:

    node scripts/check-js-sdk-runtime.mjs --require-native

The portable new C++ policy tests inventory bounds, ordering, digest syntax,
malformed paths and exact TrollStore bundle source resolution. Node tests
exercise generation/stale inventory, package source mutation/refusal, UI
explicit confirmation/cached gate/no repair/no auto-run and exact prior UI
source restoration. The Apple branch compiles and executes the actual
Darwin POSIX importer with real CommonCrypto in locally created fixture
directories (success, exclusive collision, byte/hash/link/type/owner/mode
faults, cancellation/cleanup, late destination drift, post-publication
uncertainty) and the native Foundation main-delivery/admission desktop
unsupported adapter test. Neither test writes a phone or executes scripts.

Independent Linux-only diagnostic: exact current POSIX header and fixture (SHA-256 cf59f635f98e7b0c74bae02370c87c8fcc81a0204a7a7c1af3dc4283310b862b and e634e66cb20055f7a0085321a7ec3ed39f7641d2f5bdbdb9329d5d026f9c9acf) plus the 87 canonical files were copied into isolated cloud scratch. GCC C++14 -Wall -Wextra -Werror -pedantic and an ASan+UBSan run both passed all fixture cases with an explicit TEST-ONLY Linux renameat2(RENAME_NOREPLACE) syscall shim and OpenSSL SHA-256 wrapper; Linux stat timestamps retained. LeakSanitizer could not initialize under sandbox ptrace and was disabled for the ASan run; no leak verification claim. No source change to the Windows repo resulted. This exercises real Linux filesystem logic, not Darwin renameatx_np, Apple CommonCrypto/Foundation/UI, physical device, or Apple qualification.

Q1 Apple component direction:

    node scripts/check-js-sdk-runtime.mjs --require-apple

Q2 actual Rootfull/TrollStore observe/enforced app package build and exact
DEB/TIPA resource verification remain needed; Q3 actual authorized lab
device requires verifying the Add/confirm/cancel flows, readonly/runtime
license behavior, current package source identity, import once, second
import refusal without changing any script, and selecting one reviewed
imported example manually only after capability preflight. No import or
execution on a device was performed here.

Remaining: Rootless/RootHide safe bootstrap source scope, S4g/other blocked
providers, Apple/device qualification and separate native recorder/replay
migration before any legacy JavaScript path retirement. No external TCP,
RAW, native task, controller or recorder behavior changed.

## Final local evidence

S5b Windows/MSVC final regression: **111/111 PASS** in 384s (one complete collection on the final code candidate; 110 independent manifest checkers + diagnostic runner unit, zero failures/retries). The strict SDK checker ran 32 portable C++ suites plus Node/source, including new exact inventory/route policy and package/source UI guards; focus SDK and final package mutation tests also PASS. Existing M1b exact prior UI checks, RAW/recorder, AX/D1/G1, all Root/Rootless/RootHide package/license source gates, TrollStore UI/VPN and legacy boundary guards PASS. Independent Linux real-filesystem fixture (test-only renameat2(RENAME_NOREPLACE) + OpenSSL SHA-256 shim) passed GCC strict and ASan/UBSan; LeakSanitizer unavailable, Apple native still NOT RUN. Independent Apple source review found no concrete compile/link/fixture blocker. Q1 actual Apple, Q2 iOS package/build and Q3 device remain NOT RUN on this Windows desktop.

Canonical inventory: 33 bundles, 87 files, 42861 bytes, SHA-256 4a1da7477ca652124cfecc053461302cc30936f61081df6b7e97d27e4742f582. Checkout branch unchanged, no commit/push/CI/device action.
