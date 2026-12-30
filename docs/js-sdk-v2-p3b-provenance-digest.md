# P3b - observe coordinate basis and owned capture provenance; bounded storage digest

## Scope

This tranche adds three stable operations: 25 screen.coordinateBasis,
41 frame.geometry, and 94 storage.sha256. Root/TrollStore native share
both geometry providers; helper is unsupported (no new geometry RPC).
Storage digest shares the existing managed descriptor provider on all
three runtime profiles. Each new operation requires its own declared intent;
frame.geometry additionally requires screen.capture; existing native capture
and display Task25/66 policy gates are unchanged. No raw TCP, controller,
AX, clipboard, keyboard, app launch or other effect path changes.

## Coordinate basis (continuous UI/fixed points only)

    const result = device.screen.coordinateBasis();

Public UIKit UIScreen.coordinateSpace and fixedCoordinateSpace are read on the
existing bounded native main-thread lane. Four corners and one interior
point are observed in both directions, twice with the same display/space
identities. Only one exact axis-aligned quarter-turn is admitted; nonzero
origins, unknown/malformed bounds, mirror, inconsistent inverse, endpoint
drift and failed access refuse rather than infer a basis. Numeric extent and
rotation revision use a separate observed-basis tracker; this does not track
unobserved ABA/rotation or guarantee future identity. Schema
screen_coordinate_basis_v2 includes uiPoints, fixedPoints,
uiToFixedQuarterTurnsClockwise (0..3), continuous_edges,
generation/observed_basis_only and monotonic before/after times. It explicitly
reports atomic:false/rotationContinuouslyTracked:false and capture, touch,
physicalMappingVerified:false, deviceQualified:false.

The 2s budget is cooperative and clipped by the parent; synchronous UIKit
main-queue residence cannot preempt an already blocking earlier operation.
No late result is published after timeout/stop or revoked authority. No
capture, foreground inference, tool/UI action or user data read.

## Frame geometry (exact owned stored snapshot)

    const captured = device.screen.capture({ttlMs:5000});
    if (captured.ok) {
      try { console.log(captured.value.geometry()); }
      finally { captured.value.close(); }
    }

Schema frame_geometry_v2 includes the actual stored raster extent and pixel
format plus its existing capture-time display sample and observation
generation/time. Sample fields are unavailable when invalid;
physical UI mapping, pixel verification and orientation remain explicitly
unsupported/unknown, captureMappingVerified:false, touchMappingVerified:false,
atomic:false and deviceQualified:false. Each read rejoins the exact native
store and local owner/TTL; boxing is followed by a second exact immutable
snapshot and store rejoin. No new capture, pixel materialization, live
display substitution or exposed native frame ID. A closed, expired, foreign,
replaced, revoked or changed snapshot cannot publish.

Root's legacy capture can portrait-normalize or rotate for iPad. The actual
TrollStore capture reads a fresh LCD image, whereas both numerical HID
drivers normalize their own sorted portrait raster. Matching extents on
6s Plus (frame/touch 1242x2208, physical 1080x1920) are not proof of common
axes, origin or orientation. UI/fixed conversion is a genuine observed
UIKit relation; it does *not* imply frame/fixed/HID equality or authorize any
new touch coordinate spaces. All old touch gates remain unchanged.

Before any frame-to-touch mapping, establish independent asymmetric four
corners + center markers on portrait, upside-down and landscape test
surfaces; verify capture row/origin and actual HID target response,
including standard/Plus and iPad. Bind proof to the exact capture/driver
revision and live generation, invalidate on endpoint/orientation/owner/TTL
drift, and reject an entire action before any DOWN if no proof. Do not let JS
supply a trusted proof bit. TestHost Q3 remains a distinct physical activity.

## SHA-256 of managed project storage (read-only)

    const digest = device.storage.sha256("fixture.txt");

Read-only, regular single-link file under the explicitly managed storage
root/ancestor chain; bounded to the existing 512 KiB transfer limit. The
same held descriptor is read positionally in bounded 8 KiB chunks, exact EOF
witness and before/after descriptor and named stamp rechecks; no reopen,
seek, write, deletion or pathname disclosure. Existing native CommonCrypto
SHA-256 is used. Cancellation, timeout, ownership, link/identity/race,
read failure and result-budget failure publish no digest. Empty files are
valid. Schema storage_sha256_v2 contains algorithm:"sha256", canonical
lowercase 64-digit sha256, exact decimal string sizeBytes, atomic:false,
deviceQualified:false. No file bytes or private path/identity returned. A
digest is an observation, not proof the file cannot change after return.

## Deliberate remaining gates

At the P3b checkpoint, app.canHandleURL was still blocked. The following
expanded batch introduces a narrower Root-native standard-scheme observation
(true or unknown), not an exact handler/launchability answer; see
[js-sdk-v2-p5e-url-storage-list-read-at.md](js-sdk-v2-p5e-url-storage-list-read-at.md).
UI AX/keyboard/clipboard remain blocked; no new global mutations.
TrollStore UIService TCP6017 is unauthenticated and legacy ACK is not a
presentation receipt; no typed effect tunnel or retry is authorized. Future
TrollStore parity needs an independently authenticated/attested package-owned
bootstrap channel with exact owner/session/generation, bounded one-shot
delivery, exact closure/cleanup and no key-window takeover or screenshot
policy change; anonymous inherited socketpair capability alone cannot verify
peer executable identity. No transport change in this tranche.

storage.remove remains unimplemented; pathname compare-then-unlink has no
atomic same-inode guarantee in the existing managed scope. The digest does
not grant removal or overwrite permission.

Validation separates portable MSVC/Clang and controlled Apple
Foundation/JavaScriptCore from actual iOS package and physical marker/device
qualification. The three examples have no automatic execution or actions;
FrameGeometry acquires and closes one explicitly owned frame only.
