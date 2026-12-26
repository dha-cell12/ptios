# SDK v2 S2k: native-display size observation

`device.screen.size()` is connected to Rootfull and TrollStore native execution.
It takes no arguments, including explicit `undefined`. JS rejects extra arguments
before dispatch and native code independently accepts only an empty argument
array. Required `screen.size` fails before modules when the platform/provider or
license is unavailable. Root uses task-25 and TrollStore uses automation; helper
remains unsupported with no RPC or privilege fallback.

This adapter reuses the actual G1 `TLinkGeometryObserve` sampler, its main-queue
dispatch and pure geometry validators. It performs two live samples and checks
both valid fields and observed generation agreement. A changed sample returns
`context_changed`; invalid/missing data returns `backend_unavailable`. Native
dimensions must be positive integral pixels, at most 32768 per edge and 16Mi
pixels in total, as required by the existing G1 pixel validator. UI/fixed sizes
and scale/nativeScale must also pass existing G1 validators. No dimensions are
computed by multiplying points by scale and no aspect-ratio orientation is inferred.

The `screen_size_v2` result exposes `width`/`height` from `UIScreen.nativeBounds`,
`coordinateSpace:'native-pixels'`, `reference:'native-display'`, `scale` and
`nativeScale`. It is partial, non-atomic, uncached and unverified. Endpoint
agreement is labelled `consistency:'endpoint_samples_equal'`; it cannot detect
an unobserved intermediate change or establish rotation/capture mapping.
`orientation:'unknown'`, `rotationTracked:false`, `capturePixels:null`,
`uiMapping:'unsupported'` and `deviceQualified:false` remain explicit. Consumers
must obtain frame geometry before using frame coordinates; this observation
does not authorize a screen-to-frame/touch transformation.

The existing Device endpoint owns battery and screen callbacks with independent
metadata support checks. Constructors register callbacks only; capability probes
inspect UIScreen class/selectors without invoking `mainScreen` or any getters.
All operations share the S1 four-slot admission through serialization, the
two-second cooperative ceiling, a 2KiB reply limit and inherited caller budgets.
The common lifecycle checks retain latched cancellation/revoke, monotonic clock,
endpoint replacement and terminal closure. UIKit getters and synchronous queue
residence cannot be forcibly interrupted. Stop/revoke observed after sampling
discards the result; no automatic retry, capture or app/input effect occurs.

`ScreenSize.tl` reads once using identical native bundle bytes on both platforms.
Node exercises its actual on-disk source and verifies there are no other provider
calls. Helper required preflight refuses it before module I/O.

Validation on Windows: SDK contract/Node/source and all eleven C++ executables
PASS using VS 2019 x64. Screen cases cover dimensions/units, invalid/fractional/
nonfinite/oversized values, unsupported orientation, independent battery/screen
support, cross-translation-unit endpoint identity, shared admission, strict
platform/helper isolation, revoke/stop, deadline boundaries, clock regression,
exceptions, replaced endpoints and terminal closure. Existing G1 portable and
TestHost, S1 system status and A2 app-query regressions also PASS. Original G1
and S0 protected-source boundaries are unchanged.

The Apple gate compiles current Root/Troll registrations and the shared SDK in
JSCore with a controlled UIScreen class while executing the actual G1 sampler.
Fixtures cover absent metadata, no getters at capability discovery, stable and
changed samples, nil objects, bad origin, exceptions, stop, admission, license,
inherited deadline/output limits, helper refusal and late callbacks. CoreGraphics
is linked explicitly for this fixture and the current-registration app fixture.
These Apple tests, full iOS runner/package builds and physical device validation
are NOT RUN on this Windows host. No Core parity or release qualification follows.

S2 remaining app-provider decisions and actual Apple/device/legacy-contention
gates, S3 owned resources/storage, S4 Rich coverage and S5 migration/packaging
remain outstanding.
