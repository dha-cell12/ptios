# SDK v2 S2f: licensed partial running-app observations

`device.app.running(options?)` now uses the existing A2 Darwin provider in
Root native and TrollStore. Both runtime adapters register process-local
callbacks at load time; registration performs no provider discovery, license
probe or app action. A shared factory removes adapter duplication. The SDK
does not serialize a task string or parse a wire response on this path.

Root retains task-25 authorization; TrollStore retains the automation feature
gate. Call admission, cooperative caller stop, license and endpoint identity
are checked during collection and before returning data. The per-run provider
closes at terminal; replacement of a registered endpoint invalidates an older
provider instead of silently redirecting it. Shared A2 binding/provider gates
still permit at most two concurrent queries. P2 gives the SDK bulk app.running
operation a 2000ms cooperative ceiling inside the registry ceiling, while
legacy A2 remains at 500ms. The exact parent deadline, stop/output budgets and
32KiB response cap still apply through serialization. Private getters and I/O
are synchronous and may overshoot before a timeout can be returned.

JS preparation rejects accessors, unknown options, coercions, invalid limits
and extra arguments before admission. Native code independently requires the
normalized `{limit:1..64}` schema, including exact decimal-number validation.
Whole observations pass through the existing PID/birth/registration identity
normalizer. SDK results rebox only bundle ID, PID, unknown state and bounded
metadata. Private paths, raw/parts and foreground/absence claims are excluded.
Results always remain partial and unqualified, including an empty inventory.

Helper app queries stay unsupported even if a Root endpoint exists in the
owner process. There is no new helper method, admin allowlist entry or raw
task tunnel. Required `app.running` fails preflight before user modules.
`RunningApps.tl` is a single native example for Root and TrollStore. App
frontmost/state/info/list/open and URL handling remain unavailable in v2;
the existing legacy/native/controller contracts remain separate.

Validation: SDK contract/source/Node gates and all six C++ runtime executables
PASS with VS 2019 x64. The new native fixture covers platform/transport
isolation, cross-translation-unit registration, strict limits, missing caller,
empty/rejected/ambiguous/truncated observations, shared contention, revocation,
latched stop, clock/deadline faults, callback closure and endpoint replacement.
Existing A2 portable identity/backend-join and TestHost companion checks also
PASS. Apple fixtures compile the current production registration blocks and
exercise Foundation/JSCore schema, exception unwinding, output/deadline,
required-capability denial and terminal callbacks using a controlled provider.
Apple execution, actual runners/packages and device qualification are NOT RUN
on this Windows host. S2 Core app/device completion and S3–S5 remain open.
