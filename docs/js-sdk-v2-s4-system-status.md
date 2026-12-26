# SDK v2 S4a: typed partial system status

`device.system.status()` is installed for Rootfull and TrollStore native
execution. It accepts no arguments, including explicit `undefined`. Root
retains task-25 authorization and TrollStore retains automation. Required
preflight rejects unavailable/unauthorized status before user modules; helper
remains unsupported and no RPC/admin route is added.

The Device endpoint registers an independent status callback and metadata-only
NSProcessInfo support probe. Capability discovery does not run the sampler,
construct UIDevice or read system fields. Status shares the existing per-run
provider closure, immutable endpoint identity, latched stop/revoke/clock checks,
S1 four-operation admission and two-second cooperative ceiling. Admission is
held through serialization. A 16KiB reply bound and inherited native deadline,
cancellation and output limits apply. Individual OS/getter calls cannot be
forcibly interrupted; late callbacks cannot start a new read.

The adapter directly reuses the existing S1 native sampler, pure normalizers
and dictionary formatter. It does not serialize/parse a legacy response, enable
monitoring, change low-power settings, acquire unique identifiers or probe peer services.
The S1 implementation and its legacy response remain unchanged. The SDK applies
a final battery observation through its checked read-only UIDevice adapter so
an invalid NSInteger state cannot wrap into a known charging enum. This means
two battery observations may occur within one overall status query; the result
is explicitly non-atomic and uncached, not a simultaneous device snapshot.

The `system_status_v2` value has `version:2`, `status:'partial'`, `atomic:false`,
`cache:'none'`, `deviceQualified:false`, monotonic start/end times and the S1
field layout: OS version, machine model code, logical/active CPU counts,
physical memory, fixed data-volume storage, uptime, battery, low-power mode,
unknown software version, services and warnings. The SDK validates OS/model/
storage flags before formatting. Missing or malformed individual fields remain
nullable with explicit status; they do not become zero/false successes.

Byte counts remain uint64 decimal strings, including values above JavaScript's
exact integer range. Uptime uses seconds; battery level uses percent 0..100.
Available RAM stays unsupported. Disabled monitoring means unknown level and
charging; invalid battery values are unavailable. Per-field `verified` retains
the S1 reported-value meaning and is not device qualification.

`runtime` reports only `{platform,execution:'native',source:'registered_sdk_endpoint',
deviceQualified:false}`. Every service entry remains `status:'unknown'`,
`verified:false`, with no observation timestamp or peer-probe support. Executing
an SDK endpoint does not establish that a named daemon is running. No peer state
is inferred from the chosen platform string.

`SystemStatus.tl` is a shared native Rich example. It reads once, preserves byte
strings and logs the partial result without input, capture, writes or app effects.

Windows validation: SDK contract/Node/source and eighteen C++ executables PASS
with VS 2019 x64. The new fixture covers partial/invalid fields, full uint64
memory preservation, independent method support, cross-translation-unit endpoint
identity, shared admission, permission/stop refusal, latched revoke/cancel,
deadline/clock regression, exceptions, endpoint replacement and terminal closure.
The bootstrap gate executes the actual example on both simulated native hosts,
rejects extra arguments and checks required denial/helper refusal before modules.
Existing S1 system-status portable/companion regressions also PASS.

The Apple gate extends the current-registration Device fixture to exercise the
actual S1 reader/formatter with controlled UIDevice values and real shared JSCore.
It covers nullable/invalid battery, exact uint64 strings, invalid OS/storage,
unobserved services, native argument checks, shared contention, inherited budgets,
required denial/helper refusal and late callbacks. Those Foundation/JSCore tests,
full Apple runner/package builds and physical-device checks are NOT RUN locally.
This adds one Rich provider; it does not complete S3, S4 or device qualification.
