# C03bf — Run History elapsed time across processes in one boot

Date: 2026-11-16 (Asia/Bangkok). Baseline: `d52c2723`; the user reported the preceding build passed and requested larger implementation batches. Finding: P2-16. Shared rootfull/rootless/roothide and production TrollStore history; TouchPOC excluded.

## Behavior

Begin and finish can run in different processes. The existing 50-entry local clock then has no matching start, so a wall-time change can still inflate duration or clamp it to zero. Supplement that local clock with optional metadata on the existing per-run record inode. Keep the public JSON, epoch fields, index, status/event layout, recovery protocol and required write acknowledgments.

Capture the existing continuous-clock start at begin preparation. After the required record and index writes have succeeded, attempt to store `com.tlinkauto.history.elapsed.v1` on the expected direct record. A failed begin does not publish metadata. Store failures, unsupported filesystems and Objective-C/C++ exceptions remain auxiliary; they cannot reject an acknowledged begin or increment persistence-failure diagnostics.

Finish samples the continuous clock once. A valid local lookup returns immediately without boot lookup or metadata IO. Otherwise, try the expected record under the runs directory. Accept the supplement only when its version, exact byte count, canonical run ID/padding, authoritative start epoch, boot UUID, device/inode and monotonic clock agree. Missing, invalid, regressed, inaccessible or mismatched metadata falls back to the existing nonnegative wall subtraction. All three duration consumers still derive from the same finished record.

Metadata is exactly 161 bytes: eight magic/version bytes, four big-endian uint64 values (device, inode, wall start, continuous start), 16 boot UUID bytes, one ID length, 96 zero-padded ASCII ID bytes and an eight-byte FNV-1a corruption checksum. The checksum is not authentication. IDs outside the safe direct-leaf alphabet, including traversal/NUL/oversize inputs, are ineligible. No native struct layout, variable-size metadata or sidecar file is persisted.

POSIX access opens the runs directory and expected record with no-follow/nonblocking/close-on-exec flags. Admission requires a direct directory, a regular single-link record of at most 32 MiB, current-process/mobile ownership, no group/world write permission, and descriptor/path identity checks before and after access. The metadata read buffer is only 162 bytes, including an oversize probe. Scoped owners close both descriptors on every return. The existing transaction flock coordinates cooperating writers; this does not claim protection against arbitrary filesystem races or hostile writers with the same authority.

## Compatibility and limits

Boot identity is queried once per process using `kern.bootsessionuuid`; unknown, malformed or denied results disable the supplement. Do not infer boot identity from wall time. Apple documents that this key is no longer available to apps in iOS 18; availability in each privileged runtime still needs device qualification. Missing access retains the previous behavior. See [Apple iOS 18 release notes, Kernel deprecations](https://developer.apple.com/documentation/ios-ipados-release-notes/ios-ipados-18-release-notes).

Use the descriptor-based [Apple extended-attribute write](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/fsetxattr.2.html) and [read](https://developer.apple.com/library/archive/documentation/System/Conceptual/ManPages_iPhoneOS/man2/fgetxattr.2.html) interfaces. This adds optional metadata IO while holding the existing mutation lock, not an IO-time bound or measured performance gain. A same-process finish retains its memory-only timing lookup. Begin incurs the extra access when boot identity is available.

The index remains authoritative. Atomic record replacement, recovery, copying without xattrs, failed/uncertain finish writes, retention or a reboot may make the supplement unavailable or invalidate its inode. Fall back rather than replaying metadata or adding required recovery writes. Existing local starts survive failed finish attempts as before. Metadata disappears with the inode; no new orphan-scanning protocol, fsync ordering or power-loss guarantee is introduced. License authority and build/link targets are unchanged.

## Verification

The existing workflow history runner includes the new tests, so no new CI job or repeated build variant is needed. A strict source adapter removes only the supplement and restores the complete user-passed history source before every prior historical hash check. A separate full-header restoration checks that the local lookup addition retains the preceding tracker. Unrelated source mutations are rejected.

Portable tests pass 100000 fixed-wire/identity/boot/inode/start/clock/corruption cases, canonical IDs and padding, truncation/overlength, invalid UUIDs, UINT64 boundaries and local lookup behavior. Existing elapsed, retirement, recovery, bounded JSON and status-memo tests remain enabled.

The macOS suite adds real xattr access and an independent executable reader, copied metadata on a different live inode, malformed lengths/checksum, missing metadata, boot/start/clock mismatches, symlink/FIFO/directory/hardlink/permission refusal and cleanup. The complete Foundation history fixture adds an independent-process public finish, 128 local/untracked artifact/status/event comparisons across wall jumps, zero supplementary reads on local hits, failed-begin ACK fencing and NS/C++/NO optional store/read faults. Earlier frozen tests keep the supplement disabled so their original oracles remain complete.

Windows source/portable verification is available locally. Actual Apple Foundation/POSIX/ARC/sanitizer execution, boot-query availability, device sleep/reboot/time-change behavior and IO cost require macOS CI and devices. Final local regression totals are recorded in `STATE.md`.
