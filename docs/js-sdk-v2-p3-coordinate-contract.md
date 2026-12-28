# P3a — explicit coordinate contract and safe action boundary

## Incident and evidence

The prior controlled RootHide Calculator smoke on iPhone 6s Plus (iPhone8,2,
iOS 15.8.8) observed these independent dimensions:

| Space / source | Observed width × height |
| --- | --- |
| UIKit screen bounds (points) | 414 × 736 |
| Physical display nativeBounds (native pixels) | 1080 × 1920 |
| Nominal UIKit render size (bounds × scale, scale 3) | 1242 × 2208 |
| Actual owned capture (frame pixels, BGRA) | 1242 × 2208 |
| Actual legacy numeric touch driver raster | 1242 × 2208 |

nativeScale ≈ 2.6087 is **not** scale 3. These are observations of the prior
installed device build, not verification of this source candidate. The successful
Calculator tap used the actual driver dimensions. Coincidentally equal frame/
render/touch extents in one orientation do not prove that their axes, origin,
orientation, or pixels coincide on every device or even across later captures.

In production, Root's pccontrol/Touch.xm and TrollStore's
stream-app/streamd/TouchInjector.mm still divide the established integer driver
coordinates by their own configured width/height when creating HID events.
Those legacy paths and their TCP/RAW/replay/controller clients are unchanged.

## Current API contract (source implementation, not physical qualification)

| Space | Meaning | Touch support in this tranche |
| --- | --- | --- |
| ui-points | UIKit screen points (continuous) | blocked; no authoritative mapping |
| native-pixels | physical UIScreen.nativeBounds pixel indices | blocked; no authoritative mapping |
| render-pixels | nominal UIKit render-raster pixel indices, bounds × scale | blocked; no authoritative mapping |
| frame-pixels | indices in one currently owned frame's stored pixel raster | blocked as a touch source; frame APIs keep their own bounds/ownership |
| touch-pixels | integer indices in the numeric native touch driver's actual configured raster | supported |
| normalized | continuous coordinates relative only to the touch driver's two axes, each in [0,1) | supported; floor(value × extent) once |

All touch.points now require an explicit space. There is no default, no
ambiguous old native-pixels alias, and no implicit reuse of the manifest's
native-pixels field. Unknown space / missing provenance / malformed coordinates
are invalid_argument, valid but unmappable spaces are
geometry_transform_unsupported (not retryable, effect:none). The registry
capability advertises coordinateContract=explicit_touch_coordinates_v2,
explicitCoordinateSpaceRequired=true, supportedCoordinateSpaces=[
touch-pixels,normalized], crossSpaceMappingVerified=false. API/manifest version
2 stays intact; old v2 examples must be reimported or explicitly migrated before
using touch; do not relabel a physical or captured coordinate just to pass a
check. This SDK clean-break change does not change external native task bytes.

For a controlled surface whose driver raster is known independently:

    var g = device.screen.geometry();
    // Inspect g.value.touchPixels, not screen.size() and not frame.width/height.
    var r = device.touch.tap({x:621,y:1104,space:'touch-pixels'});
    // Equivalent *driver-axis* fraction for 1242 × 2208 only:
    var n = device.touch.tap({x:0.5,y:0.5,space:'normalized'});

The above two calls are alternative demonstrations, not a recommended double
tap. A successful accepted frame is not physical completion, and the examples
remain disabled by default. Device UI or app orientation is not inferred from
driver axes; normalized is not a UIKit or frame fraction.

screen.size() keeps the physical native-display extent. screen.geometry() now
adds renderPixels (strict nominal product if representable), renderPixelsSource,
renderPixelsVerified:false; touchPixels, touchPixelsSource and
touchGeometryGeneration are reported only if the same authorized runtime's
registered numeric endpoint yielded two matching valid extent/generation samples;
otherwise null/unavailable. geometryGeneration is the existing G1 observed
display-field generation, not a touch/rotation/capture proof. Capture sizes stay
null until actual capture. Unknown orientation/mapping, non-atomic and device
qualification flags are preserved. No helper screen RPC added: helper can use
explicit normalized or independently known driver points via its established
touch capability snapshot.

## Conversion and execution

shared/jsruntime/TLinkJSCoordinate.h separates finite index samples from
continuous points/rectangle edges. Cross-raster pixel conversion uses centers
(i + 0.5)/sourceExtent and floors once in target; continuous UI/normalized
points instead use x/sourceExtent. A rectangle edge conversion uses outward
rounding separately. A trusted provider must explicitly supply same-axis and
same-origin proof before cross-space conversion. Equality of sizes/aspect or
scale is never accepted as evidence; current action path supplies only direct
touch extent and no cross-space proof. This is deliberate fail-closed behavior,
not a working frame/physical-to-touch API.

JS validates each point and preserves its original space. Foundation independently
revalidates typed data. Native prepareCoordinates converts the entire bounded
batch exactly once before native prepare/acquire; execute only accepts internal
touch-pixels. Down/move/up, generated swipe interpolation, timing, all-ownership
broker, scoped cleanup, stop/license, native ceilings and progress semantics
remain as previously audited. The input registration identity is monotonic
and changes on replacement, distinct from owner generation or rotation.
Registration cannot replace an active input lease; each operation retains and
rechecks native extent and endpoint registration. No action is automatically
replayed.

The Root helper internal wire contract changes to sdk_v2_touch_rpc_2, not a
new endpoint. Only converted touch-pixels and exact width/height/generation
are transmitted. Receiver revalidates all points, owner, matching generation
and extent, absolute deadline and input lease. Old/mislabeled peers are denied;
generation mismatch cannot be silently retried. One RPC per action or full
batch remains. Both Root app and helper must be packaged from the same revision.

## Apple Build #453 companion-schema repair

The actual Apple root Build #453 (commit aa58b17f) reached the Foundation/
JavaScriptCore lab fixture but failed the ScreenGeometry case:
observation_contract_mismatch_failure_report_saved. The native liveDisplay
response grew from 30 to 38 exact keys in P3a; the lab validator still expected
30, and its generic data copier refused objects above 32. Its Node mock was
also stale, so the earlier local pass could not detect the mismatch.

The companion and offline reviewer now use the complete same 38-field
contract. The copier checks that exact whitelist only for the ScreenGeometry
payload (raw observation or corresponding local report field); all other
objects keep their existing size, depth, accessor and data limits. Render
metadata must exactly match the bounded integral UI-size×scale computation or
remain null; touch dimensions must come with the numeric endpoint source and
a positive exact registration generation; otherwise the extent and generation
are null and source is unavailable.
These generations are observation metadata only, never a frame ID, orientation
or mapping proof. Root/TrollStore fixture and controlled Node tests cover the
present/missing/drifting variants, and top-level mock keys are checked against
actual source serializer dictionaries for all six lab cases. Legacy/capture/
describe schemas remain separate. Reprepare lab bundles and review fresh
reports under this contract; do not overwrite older results. Apple rerun is
still independently required.

## What remains P3b / P4

1. Establish authoritative orientation/axis/origin generation from the live
   display and actual input provider; verify against known markers in a
   controlled foreground test surface, including portrait/landscape,
   reversed axes and downsampled Plus devices. Do not acquire AX/admin or
   arbitrary app access for this.
2. For an owned frame, bind capture source/orientation/geometry generation
   alongside owner/run/session/TTL, then verify frame-to-touch mapping against
   the same live registration. For cropped images/template coordinates retain
   absolute origin provenance; cropped asset indices alone cannot drive touch.
3. Only with those proofs, connect the shared pixel-center or continuous-edge
   converter to the audited action path (helper owner performs the authoritative
   join). A changing/expired/unproven mapping must reject the whole action
   before DOWN. No hidden recapture or caller-provided proof bit.
4. Rebuild both native flavors and helper, run strict Apple Q1 and package Q2.
   On controlled physical devices separately verify direct/normalized tests
   and actual intended targets for every supported orientation. Record exact
   installed candidate SHA and result class; do not claim Q3 from portable
   fixtures or prior Calculator smoke.

Local validation is not Apple or physical evidence. Run
node scripts/check-js-sdk-runtime.mjs --require-native (strict portable
fixtures), then on macOS node scripts/check-js-sdk-runtime.mjs --require-apple.
