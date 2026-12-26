# SDK v2 S2g: registered app metadata

`device.app.info(bundleId)` is connected to the Root/TrollStore native SDK.
Exactly one bounded ASCII identifier passes JS preparation and independent
native validation. There is no task-string conversion, helper RPC expansion,
arbitrary path input, app launch or permission increase. Root rechecks the
existing task-33 gate; TrollStore rechecks automation. Running-app and metadata
authorization remain separate native callbacks. Helper stays unsupported and
required capability preflight rejects it before user modules.

The Darwin reader uses the existing app proxy and bounded registration reader.
It rechecks primary-app identity, directory/Info.plist stamps and metadata on
a fresh proxy lookup before returning. Changed observations fail with
`context_changed`. A missing or filtered registration cannot prove absence
and returns `backend_unavailable`. Missing name/version fields remain null;
reported empty strings remain empty. Metadata is validated as exact UTF-8,
with 1024 bytes for names and 256 for each version. No private path, process
state, foreground inference or legacy raw/parts reaches JS.

`app_info_v2` is explicitly partial, uncached and non-atomic, with no device
verification claim. The S2f orchestration is shared for both operations:
caller/closed/endpoint identity, latched revoke/stop, 500ms cooperative ceiling,
shared admission caps and inherited 32KiB output checks. Foundation/private
getters are not forcibly interruptible. An autorelease pool bounds the raw
reader's temporary objects per query; only copied C++ metadata leaves it.

`Examples-JavaScript-v2/AppInfo.tl` is one native bundle for both platforms.
It reads the configured bundle ID from JSON and makes one typed query. Existing
legacy/native/controller contracts and helper allowlist hashes are retained.

Validation on Windows: SDK contract/Node/source and all seven C++ executables
PASS with VS 2019 x64. New C++ cases cover strict identifiers, UTF-8/byte caps,
nullable fields, operation-specific admission, contention, owner/endpoint
changes, latched revoke/stop and clock/deadline faults. Existing A2 portable
identity/backend-join and TestHost companion checks PASS. The native runner
component fixture now includes app.info, separate task-33 denial, parent
output, exceptions and terminal callbacks. A new Apple fixture compiles the
actual Darwin implementation and tests owned primary-app files, Unicode,
changed registration/fields, invalid metadata, nulls and cancellation.

Apple Foundation/Darwin/JSCore execution, actual iOS runners/packages and device
qualification are NOT RUN on this host. App frontmost/state/list/open, remaining
device providers and S3–S5 remain outstanding; this is not complete Core parity.
