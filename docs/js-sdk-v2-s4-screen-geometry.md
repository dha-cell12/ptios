# SDK v2 S4c: live display geometry

`device.screen.geometry()` is connected to Rootfull and TrollStore native
execution through the existing G1 screen observer. This checkpoint accepts no
arguments, including explicit `undefined` or an empty options object. It exposes
only `liveDisplay`; legacy numeric frame IDs, conversion and frame queries are
not accepted. Required capability denial fails before module I/O. Helper remains
unsupported, with no new RPC or privilege fallback.

The provider reuses the same registered metadata support, task-25/automation
authorization and direct `TLinkGeometryObserve` sampler as `screen.size()`. Each
query reads two fresh samples on the main queue. Both must be valid and have
equal observed G1 generations and fields. Changes return `context_changed`;
missing/invalid samples return `backend_unavailable`. Registration and capability
discovery never call `mainScreen` or screen getters. The legacy G1 source,
wire codec, native frame ownership and external task routes are unchanged.

`screen_geometry_v2`, version 2, is a partial, uncached, non-atomic result with:

- `uiPoints`: `UIScreen.bounds` width/height in points.
- `referencePoints`: `UIScreen.fixedCoordinateSpace.bounds` in points.
- `nativeDisplayPixels`: `UIScreen.nativeBounds` in native display pixels.
- `scale` and `nativeScale`: independent reported screen scales.
- `origin:'top_left'`, `coordinates:'continuous_edges'` and explicit source names.
- `capturePixels:null`, `capturePoints:null`, `orientation:'unknown'`,
  `orientationSource:'unavailable'` and `uiMapping:'unsupported'`.
- False `verified`, `deviceQualified`, `pixelsVerified`, `rotationTracked` and
  `contextStable`; monotonic start/end times and `consistency:'endpoint_samples_equal'`.

UI and fixed sizes can differ. They are not derived from native pixels or scale.
Native dimensions must be positive integer pixels, at most 32768 per edge and
16Mi pixels total; UI/fixed dimensions and scales retain the G1 validators.
Continuous right/bottom edges are not pixel indices. Equal endpoint samples do
not establish stability between observations, app orientation or a UI-to-capture/
touch transform. No capture generation/frame ID is fabricated or exported.

Capability metadata declares `supportedQueries:['liveDisplay']`,
`frameQueries:false`, `conversion:false`, `requiresCapture:false` and
`qualification:'not_run'`. No screen capture, app lookup, input or image access is
performed. The common `ScreenGeometry.tl` native Rich example performs one query
and logs the explicit units and unknown mapping.

The Device provider keeps run closure, exact immutable endpoint identity,
latched caller stop/revoke, monotonic-clock checks and the two-second cooperative
ceiling. Geometry shares S1's four-slot admission with status/battery/screen,
held through serialization. Its reply is limited to 4KiB and inherits the
caller's native cancellation/deadline/output budget. Stop or endpoint replacement
after sampling discards publication. Synchronous UIKit getters/main-queue waits
remain cooperative, not forcibly interruptible. Late callbacks cannot start reads.

Windows validation: SDK contract/Node/source and **twenty C++ executables PASS**
with VS 2019 x64 `/W4 /WX`. The new geometry fixture covers independent units,
fractional UI/native-scale observations, invalid/fractional/nonfinite/oversized
pixels, unknown-only orientation, shared admission, cross-translation-unit
identity, helper/platform isolation, transient stop/revoke, 1999/2000ms deadline,
clock regression, exceptions, replaced endpoints and terminal closure. Node
executes the actual common example, strict arguments without getter acquisition,
frozen namespace, optional refusal, required denial before module reads and
helper refusal. Existing G1 portable/TestHost regression PASS, including 1.92M
transforms and 80k concurrent observations. No device mapping follows from them.

Apple fixtures extend the existing current Root/Troll registration and shared
JSCore tests using a controlled UIScreen and the actual G1 sampler. They cover
metadata-only capability discovery, result units/unknown flags, native argument
revalidation, missing/changing/invalid/throwing samples, stop, contention, license,
inherited budgets, preflight/helper denial and late callbacks. These Foundation/
JSCore tests, actual Apple runners/packages and device qualification are **NOT RUN**
on Windows. S3 completion, remaining S4 providers and S5 remain outstanding.
