# SDK v2 S3d: managed create-only storage

`device.storage.writeText(path, text)` and `writeJSON(path, value)` now share
one native provider across Root native, Root helper and TrollStore. This is
**exclusive creation only**: a successful call creates one new regular file.
It never overwrites an existing file (including a link or directory), removes
the destination, creates parent directories, opens writable FileHandle modes,
or falls back to a generic/legacy task/RPC. The stable error for an existing
destination is `context_changed` with `reason:'destination_exists'`. The caller
must select a new filename. `storage.remove` and overwrite stay unavailable:
no conditional unlink/replace-by-inode primitive has been qualified.

## Admission and scope

- The exact write capability must be declared in manifest required or optional
  capabilities. The runtime capability snapshot marks undeclared writes
  unauthorized. Declaration is not an OS permission grant.
- Only the native `openBundle:underRoot:` admission can create. Generic
  descriptors/read metadata cannot grant writes. The native scripts root FD
  remains pinned; the original project-relative chain is revalidated against
  the admitted bundle inode. Unlike pinned reads, a renamed/replaced project
  name is refused for writes.
- All directories in the scripts/project/storage chain must be regular
  directories on the same volume, without symlinks or world-write. On iOS
  the owner must be mobile UID 501 and effective UID must be 501 or 0;
  group-write is accepted only for the existing native mobile GID 501.
  This matches TrollStore's existing managed 0775 mobile:mobile directory
  setup, without relaxing ownership to foreign groups. macOS fixture directories
  must be owned by the effective UID without group/world-write.
- Paths are relative to an **existing** `storage/` directory, at most 64 storage
  components/1016 UTF-16 units/255 UTF-8 bytes per component. Project ancestry is
  separately capped at 64. The internal `.ptios-sdk-stage-` prefix is reserved
  case-insensitively in storage paths, including reads, to avoid exposing
  pending/orphan staging names via SDK. No symlink or hard-link is followed.
- Text must be a valid primitive UTF-16/UTF-8 string. JSON serializes only
  JSON primitives, dense arrays and plain own enumerable data fields without
  invoking getters or caller `toJSON`. Cycles, unsupported types, nonfinite
  numbers, malformed Unicode, nesting >64 or >65,536 value nodes are refused.
  Exact encoded UTF-8 bytes (including escaping) are capped at 512KiB, and
  native JSON is independently parsed with strict BOM/duplicate/depth checks.
- Existing process-wide four-operation admission and per-call cooperative 5s
  inherited deadline/output budget apply. The shared run quota allows at most
  32 actual native creation attempts (at most 16MiB of input in one run);
  failed validation does not consume a slot, but dispatched refusals do.
  The bounded response envelope is checked before effects.

## Exclusive publication and failures

The script's final filename is never opened for writing. Native code creates a
private random stage in the exact verified parent with `O_EXCL|O_NOFOLLOW`,
holds the FD, and writes bounded chunks with stop/chain/identity checks. The
privileged helper keeps it private to the effective owner while writing, changes
only its own staging FD to the admitted project owner before commit, verifies
regular file/single link/identity/0600/size and compares the exact staged bytes.
It fsyncs the staging file and issues **one** Darwin
`renameatx_np(...,RENAME_EXCL)` publication. No replacement or link-based fallback
exists; filesystem support is mandatory. Apple documents the exclusive-renaming
volume capability in its [developer reference](https://developer.apple.com/documentation/foundation/urlresourcevalues/volumesupportsexclusiverenaming).
After publication, the destination name/FD and exact bytes are checked again;
content size/mtime/ctime stamps surround both pre- and post-publication readback
and the last stop callback precedes the last identity/stamp check.
The implementation does not promise a crash-durable directory entry or atomic
protection against a malicious concurrently editing authorized owner between
checks. If a race is observed, it fails closed before publication or reports
uncertainty afterwards; it never attempts deletion of the final destination.

Stage cleanup is limited to our random stage name while its stat identifies the
same regular single-link inode. Unexpected stage substitution is not deleted;
cleanup status is explicit. A clean precommit failure does not publish the
destination. Lost/failed publication evidence or stop after possible creation
returns `outcome_uncertain`, `effect:'maybe_created'`, and `retryable:false`;
there is no automatic retry, rollback by destination name or false cancellation.

Success:
```js
{ok:true,code:'ok',value:{
  bytesWritten:...,created:true,mode:'createExclusive',atomic:true,crashDurable:false
}}
```

Each successfully created file is 0600 at publication under the admitted owner.
Independent pre-existing administrative repairs outside this SDK can later change
permissions; this method does not alter existing files or their mode/owner.

## Example and verification

`Examples-JavaScript-v2/StorageCreate.tl` has one auto-execution manifest across
the three runner identities. It creates sample `result.txt` and `result.json`
only under its own storage directory. Re-running reports existing files without
changing them. No device execution was performed.

Node/source tests cover strict JSON/text, capability declaration (required and
optional), no-overwrite/no-remove, invalid inputs/no-dispatch, bounded output,
runtime stop and uncertain non-retryable response, all three simulated
identities and the actual example. The portable C++ fixture exercises the real
native publication fence, write-operation allowlist, 32-attempt quota and shared
admission. Existing FileHandle/legacy writer tests retain their original
protected source baselines.

The Apple fixture is wired into the strict SDK runtime checker. It uses owned
temporary directories to exercise real exclusive publication, owner/mode, exact
bytes, size limits, existing file/link refusal, missing parent, generic/undeclared
admission, project movement, cancellation during staging and after possible
commit, same-name competitor and same-inode staging tamper, all three JSC
identities and terminal denial. This Apple fixture is **NOT RUN** on Windows.
No Apple-native writer/device qualification or hard-stop/cross-process atomic
snapshot claim is made.

Remaining: safe overwrite/remove design (not by weakening descriptor policy),
writable FileHandle modes, owned visual resources/capture/vision and S2/S3
exit plus actual Q1/Q2/Q3, S4 and S5.

## Final Windows regression

The final manifest-based regression used Visual Studio 2019 BuildTools x64:
110 independent workflow checker entrypoints plus the diagnostic runner unit
test passed **111/111** in one pass (430 seconds), no failures/timeouts/retries.
The SDK checker used `--require-native` and ran all thirteen C++ fixtures.
This includes the portable quota and one-publication fence, not the Darwin
filesystem mutator. On macOS the actual fixture is required by
`node scripts/check-js-sdk-runtime.mjs --require-apple`. Q1 Apple-only,
actual iOS runners, Q2 package and Q3 devices are NOT RUN for this candidate.
