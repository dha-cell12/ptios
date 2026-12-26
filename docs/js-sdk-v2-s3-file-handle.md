# SDK v2 S3c: run-owned read-only FileHandle

`device.storage.open(path, mode?)` supports one primitive storage-relative path
and `r` (default) or `rb`; both are read-only. The same manifest and JS run in
Root native, Root helper and TrollStore. No additional helper RPC, native task,
admin, platform filesystem or device operation is added.

Capability metadata reports `supportedModes:['r','rb']`, `writable:false`,
its exact handle methods and `qualification:'not_run'`.

The native descriptor is opened under the already admitted bundle's pinned
root using the S3b walker, then consumed by the existing shared
`TLinkJSFileHandle` engine. Adoption independently verifies read-only access,
regular-file type, one hard link, and the 512 KiB transfer ceiling; it does not
reopen a path. Per-run slots allow at most 32 live handles, monotonically
assigned private tokens never repeat, and native ownership is thread/run-local.
The tokens, FD, absolute/relative path and legacy file-engine JS object are not
returned. Each JS handle is a frozen object with mode and lexical methods.

The S3b walker now retains and rechecks its directory chain and leaf against
the admitted root before reads and publication, rejecting observed inode/link/
descendant movement. Paths have at most 64 components in addition to the
previous UTF-16/UTF-8 limits, bounding descriptors. A whole admitted bundle
rename does not redirect its pinned root. The strict JSON depth scan precedes
Foundation parsing; raw BOM is rejected for JSON and leading BOM/NUL are
preserved in text. The shared native read-only FileHandle adapter rewalks the
pinned path and checks the adopted descriptor before and after operations,
retiring it on observed identity drift. This detects observable races, not
an atomic filesystem snapshot or prevention of all transient external edits.

Methods return the normal SDK Result shape:
- `readText(bytes?)`, `readBase64(bytes?)` take an integer 0..524288 (default
  524288), return `value:{text|base64,bytes,eof,truncated}`. UTF-8 text requires
  a valid decoded chunk; a split/invalid UTF-8 chunk fails without replacing
  data with a fake empty success, although the stream cursor may have advanced.
  Existing engine's EOF and bounded-line behavior is retained.
- `readLine()` reads a bounded UTF-8 line (same ceiling and existing line
  ending behavior).
- `seek('set'|'cur'|'end', safeIntegerOffset)` and `tell()` return
  `value:{offset:decimalString}`, avoiding loss of 64-bit cursor precision.
- `close()` retires only that exact handle and is idempotent for its owner.
  It remains available after cancellation or terminal cleanup. A closed
  handle cannot perform data operations. No global release exists.

Each open/read/seek/tell has the four-operation process admission, cooperative
5s ceiling, current native caller budget, stop and bounded serialized output
checks. A native call may overrun cooperatively, and a rejected result can
leave a read cursor advanced; no physical or hard-stop guarantee is claimed.
All active owned handles are closed before the shared run terminal returns,
including JS errors and stop. Writes, flush, remove, creation, truncation and
any path outside bundle/storage remain unavailable. The existing legacy native
FileHandle methods, modes and hashes are retained for their independent
callers; exact inverse gates preserve the complete predecessor.

`StorageHandle.tl` defaults to pure local reading of its own sample data,
showing the same auto-execution bundle for all three identities.

## Evidence

- Windows SDK contract and shared ES5 behavior PASS, including frozen handle,
  strict arguments, no token/path/write exposure, cap, close/reuse, stop,
  denied preflight and same on-disk example for all three simulated identities.
- `check-js-sdk-runtime.mjs --require-native` PASS under VS 2019 BuildTools
  x64: twelve C++ fixtures, including actual run-slot cap/nonreuse/admission.
- Existing `check-file-handle-safety.mjs` PASS with MSVC, including inherited
  historical source and portable C++ owner/payload/line tests.
- Apple fixture for real descriptor adoption/FD closure, hard-link/rename
  drift, path and token boundaries, direct and JSCore file operations,
  ownership/terminal/stop and shared identity matrix is wired into the Apple
  runtime gate. Actual Foundation/POSIX/JSCore checks, packages and devices
  are NOT RUN on Windows.

[S3d](js-sdk-v2-s3-storage-create.md) follows this historical checkpoint with
exclusive-create text/JSON only. Remaining: safe overwrite/remove and writable
FileHandle modes, owned visual providers/waits, S4/S5 and Q1-Q3.

## Final Windows regression

The workflow manifest has 110 independent checker entrypoints and zero
unsupported declarations. The final Windows MSVC 2019 x64 regression executed
all 110 plus the diagnostic runner unit test in one pass: 111/111 successful
exits in 331 seconds, no failure/timeouts/reruns. SDK runtime required native
compilation and executed the twelve listed C++ fixtures. This is Windows
portable/native-component evidence, not Apple Q1, Q2 package or Q3 device proof.
