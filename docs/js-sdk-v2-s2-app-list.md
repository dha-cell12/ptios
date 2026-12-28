# SDK v2 S2i: bounded primary-app registry observations

`device.app.list(options?)` is connected to Root/TrollStore native execution.
The one typed request accepts only `limit` (integer 1–64, default 64), with
strict JS preparation and independent native validation. Root retains the
existing task-53 gate, TrollStore retains automation, and neither helper RPC
nor admin privileges are added. Required helper capability fails before modules.

The existing registry reader is reused with process requirements disabled only
for catalog collection; its running-app default behavior is unchanged. Listing
does not enumerate processes, read PID paths or require the process-path symbol.
Known class/selector absence is checked through metadata before evaluation,
without invoking a workspace/proxy factory to probe app state.

The catalog is bounded to 1024 backend candidates. Valid primary registrations
are sorted by exact bundle ID, identical rows deduplicated, and conflicting
same-ID/directory observations omitted. Every selected registration is read
again and matched against its directory/Info.plist stamps before publication.
A changed or unusable recheck fails `context_changed`. Only up to 64 selected
bundle IDs are returned; larger known catalogs set `truncated:true`.

`app_list_v2` contains `items:[{bundleId}]`, normalization counts, truncation
and observation times. It is always partial, non-atomic, uncached, unverified
and device-unqualified. Missing entries do not establish absence. Counts cover
rows returned by the backend, not registrations filtered during collection.
No private directory/executable path, process state or inferred app metadata
is exposed, and no legacy raw/parts parsing is used.

Shared admission, caller/endpoint/run closure, latched revoke/stop, and the P2
SDK bulk-only 2000ms cooperative ceiling with inherited parent deadline and
32KiB output bound apply through serialization. Legacy A2 and targeted app
queries, including each wait.app probe, retain their previous 500ms ceiling.
Private getters remain non-interruptible. `AppList.tl` is one native example for
both platforms and makes one query without app launch, kill or touch.

Validation on Windows: SDK contract/Node/source and all nine C++ executables
PASS with VS 2019 x64. New cases cover empty/truncated catalogs, stable ordering,
duplicates, conflicting identities/directories, source failure/caps, changed
registration, strict options, license, contention, deadline/clock, stopped/stale
providers and terminal closure. Existing A2 portable identity/backend-join and
TestHost companion cases PASS.

Apple fixtures compile the current Root/Troll registration blocks and test the
SDK in JSCore with controlled callbacks, including task-53-only denial, output,
exceptions and late callbacks. The actual Darwin catalog wrapper is exercised
against owned fixture files and controlled workspace/proxy classes, including
fallback selector, empty/malformed/oversized catalogs, changed registrations,
cancellation and no process-reader calls. These Foundation/Darwin/JSCore tests,
actual iOS runners/packages and device qualification are NOT RUN locally.
App frontmost/open, remaining device providers and S3–S5 remain outstanding.
