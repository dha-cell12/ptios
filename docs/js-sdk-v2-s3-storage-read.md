# SDK v2 S3b: pinned-bundle read-only storage

`device.storage.readText(path)`, `readJSON(path)` and `exists(path)` are wired
in the shared bootstrap for Root native, Root helper and TrollStore. Each
requires exactly one primitive string path relative to the admitted bundle's
`storage/` directory. Capability checks precede dispatch; native code separately
validates the operation and path. The helper uses its already admitted local
bundle without a new RPC or admin grant.

The implementation reuses the existing `TLinkJSManifest` descriptor walker,
bounded reader, post-read file checks and strict JSON parser. It does not create
another FileHandle/filesystem engine or reopen the bundle by its pathname.
Renaming the admitted bundle and replacing its old path cannot redirect reads.
Existing module admission uses the same reader with storage-specific restrictions
disabled and its existing response/entry snapshot semantics retained.

Paths are 1..1016 UTF-16 code units, leaving room for the internal `storage/`
prefix. At most 64 components are retained for bounded descriptor validation;
components are nonempty and at most 255 UTF-8 bytes. Traversal, dot
components, absolute paths, colons, backslashes, control characters and malformed
surrogates are rejected without coercion. Unicode filenames are supported.
Neither percent decoding nor path normalization introduces extra path syntax.

Every directory and the leaf is opened relative to the pinned descriptor using
`openat`/`O_NOFOLLOW`; the leaf also uses `O_NONBLOCK` before its regular-file
check. Symlinks, directories and other nonregular leaves are refused. Storage
files must have exactly one hard link. OS access denial is `permission_denied`;
missing files are `not_found` for reads. `exists` returns false only for a missing
path, and true only for an opened admissible regular file. It checks metadata
without reading content, including for files larger than the read byte limit.
Invalid paths/types and refused links stay errors, not false existence results.
This is a filesystem observation, not a permanent existence guarantee.

Reads admit at most 512KiB of file bytes and poll the native caller/budget between
8KiB chunks. The reader detects short EOF, growth and observed size/mtime/ctime
changes and publishes no prefix on failure. `readText` returns the exact decoded
UTF-8 string, preserving empty strings, BOM, NUL and newlines. Invalid UTF-8 fails.
`readJSON` reuses strict UTF-8/no-BOM parsing, rejects duplicate decoded keys and
nesting above 64, and returns the parsed JSON value, including scalar/null values.

A process-wide four-operation admission remains held through read, conversion
and serialized-output checks. A per-call autorelease pool bounds temporary
Foundation lifetimes. Replies are limited to `6*512KiB+2048` encoded bytes to
accommodate worst-case text escaping, also subject to the caller's smaller
output budget. Each call inherits native stop/deadline/output status and a
cooperative five-second ceiling. Already running OS calls cannot be forcibly
interrupted. Required stop callbacks and terminal run state prevent late reads;
all temporary descriptors retire on every normal/error/exception path.

No storage directory is automatically created. This S3b checkpoint read-only
simple storage is followed by [S3c](js-sdk-v2-s3-file-handle.md), which adds
scoped read-only `storage.open` using the existing shared FileHandle engine.
The later [S3d](js-sdk-v2-s3-storage-create.md) adds exclusive-create text/JSON only; overwrite/remove/writable handle remain closed. S3 remains incomplete.

`StorageRead.tl` provides identical auto-execution bytes for all three identities
and reads its own `storage/message.txt` and `storage/config.json`. The actual
on-disk example and strict path preparation execute in the Node bootstrap gate,
including denial before modules, missing files, scalar JSON, exact operation
dispatch, no legacy aliases, no writes and cancellation without another read.

Windows validation: SDK contract/Node/source, all eleven existing C++ executables
and `check-file-handle-safety.mjs` portable/source/frozen-oracle checks PASS with
VS 2019 x64. The FileHandle implementation and its legacy source boundaries are
unchanged. These portable tests do not execute the new Foundation storage reader.

The Apple gate adds an actual Foundation/POSIX/JSCore storage fixture. It covers
Unicode/empty/BOM/invalid text, scalar/duplicate/deep JSON, byte and escaped-output
limits, missing files, symlinks/hard links/FIFO/directory refusal, chunk stop/file
shrink, pinned-bundle rename/replacement, inherited budgets, cross-translation-unit
admission, all three shared context identities and late callbacks. These Apple
tests, full runner/package builds and physical-device checks are NOT RUN on this
Windows host; no storage native parity or device qualification is claimed.
