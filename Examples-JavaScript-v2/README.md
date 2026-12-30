# SDK v2 staged runtime example

This is the only production JavaScript example suite. Retired v1 scripts live
only under test/fixtures/legacy-js-v1 and are not packaged or seeded.
For the PC/Apple/device matrix, exclusive reports and actual evidence requirements,
see [SDK v2 test runbook](../docs/sdk-v2-test-runbook.md).

Rootfull/RootHide/Rootless packages install this suite into `SDK v2 Examples`
in the shared scripts list. Installation removes only unchanged historical JS
v1 example bundles after v2 publication; edited/custom scripts and RAW remain.
An existing modified v2 directory is preserved and reported as a conflict.
Nothing runs automatically. TrollStore continues to use explicit Import.

`Screenshot.tl` defaults to preview without capture. Configure a new lowercase
PNG/JPEG filename in its own `storage/` and an intended frame-pixel ROI before
enabling `scenario.json`. It creates only one exclusive managed file, returns
metadata (no pixels), and refuses existing names before capture. Native
Root/TrollStore only; no album/raw task/helper, actual Apple/device separate.

`WaitText.tl` defaults to preview without capture. Configure expected literal
text, frame-pixel OCR ROI, installed model, case mode, confidence and timing
in `scenario.json` before enabling. Every admitted typed Tesseract observation
captures one owned frame, matches privately and closes the frame; only wait
summary escapes. No input, raw task, regex or helper route. Native Root/TrollStore
only; actual Apple and device qualification remain separate.

`FrameOCR.tl` defaults to preview without capture. Enable its `scenario.json`
only after choosing an explicit frame-pixel text ROI and installed Tesseract
language. It captures once, runs typed `frame.ocr` and closes the same frame;
no input, raw task or file path. Native Root/TrollStore only, actual Apple and
device qualification are separate.

`WaitImage.tl` defaults to preview without opening an image or capturing. Enable
its `scenario.json` after selecting a suitable bundled template and ROI. It
opens the ImageHandle just once, runs the bounded `wait.image`, and closes the
image afterward. Every native poll closes its temporary frame, no touch occurs.
Same bundle for native Root/TrollStore; helper and Apple/device qualification
remain separate.

`FrameCrop.tl` captures once, crops an exact small frame-pixel ROI into a private
ImageHandle, matches it against the same retained frame, then closes the frame
and independent image. No asset path declaration or input action is needed.
Root/TrollStore native only; Apple/device execution remains separately gated.

`FrameMatch.tl` opens its bundled example PNG, captures once, and searches a
small frame ROI with a fixed-size RGB template. It returns match/miss and
integer permille score (no tap), and closes both resources in `finally`.
The same script/asset is used by Root/TrollStore native; helper and Apple/device
qualification remain separate.

`ImageOpen.tl` opens its own 2x2 PNG under `assets/` using an opaque native
ImageHandle on Rootfull/TrollStore. It verifies decoded dimensions, closes in
`finally`, does not capture or perform input, and publishes no raw ID or path.
Helper is unsupported; matching/crop/OCR and actual Apple/device qualification
remain separate.

`ScreenGeometry.tl` performs one native Rich `device.screen.geometry()` query
on Rootfull/TrollStore. UI/fixed points, native-display pixels and scales retain
their units; orientation and capture/UI mapping remain explicitly unverified.
It captures nothing and performs no input/app effects. Helper is unsupported;
Apple/device execution is pending.

`SettingsRead.tl` performs one native Rich `device.settings.read()` query on
Rootfull/TrollStore. Brightness is normalized 0..1; inconsistent/unsupported
fields stay explicit and every write flag is false. It invokes no setter and
uses no capture or input. Helper is unsupported; Apple/device pending.

`SystemStatus.tl` performs one native Rich `device.system.status()` observation
on Rootfull/TrollStore. It keeps byte counts as decimal strings and reports
missing fields/services as unknown or unavailable. It never enables monitoring,
probes peers or changes settings. Helper is unsupported; Apple/device pending.

`FrameMultiColor.tl` captures one owned native frame, samples two colors and
searches a small explicit anchor ROI on that same frame using signed relative
offsets. It closes the frame in `finally` and sends no touch/app effects. Its
returned point has `space:'frame-pixels'`; no native-screen mapping is implied.
The same native bundle runs on Root/TrollStore; helper remains unsupported.

`WaitColor.tl` uses S3h `device.wait.color(scanOptions, timing)` on Rootfull/
TrollStore native execution. It defaults to preview; choose the intended integer
frame-pixel ROI/RGB in `scenario.json` before enabling. Each observation uses
one owned frame and closes it before another poll. Errors stop the wait, and no
frame/point is returned as a touch target. Its manifest declares wait, capture
and findColor separately. Helper is unsupported; Apple/device execution pending.

`StorageCreate.tl` exclusively creates `storage/result.txt` and `storage/result.json`
in its own managed storage directory. Its manifest explicitly declares writes.
On re-run it reports `destination_exists` without replacing either file. No remove,
overwrite or writable FileHandle mode exists; Apple/device execution is pending.

`StorageHandle.tl` uses the same auto-execution v2 bundle with a read-only
owned FileHandle: readLine, seek, readBase64 and close. It reads only its own
fixture `storage/data.txt`; writes remain unavailable. Apple/device execution is pending.

`StorageRead.tl` reads text/JSON and checks existence under its own `storage/`
directory using the same bundle on Root native/helper and TrollStore. It
preserves the message's newline and Unicode content. No files/directories are
created and no write/remove/FileHandle API is required. Actual Foundation/POSIX
storage and device execution remain separate Apple qualification gates.

`Wait.tl` uses shared S3a `device.wait.until()` with three probes and two 1ms
sleeps on Root native/helper and TrollStore. `WaitApp.tl` performs one native
`device.wait.app()` probe for Settings; unknown/timeout does not prove absence
or foreground state. It launches nothing. Helper app wait is unsupported.
Both waits use monotonic milliseconds; predicates must return boolean or a
typed boolean result, and programming exceptions propagate.

`ScreenSize.tl` performs one S2k `device.screen.size()` query on Rootfull/
TrollStore native execution. Width/height describe native-display pixels from
`UIScreen.nativeBounds`; orientation and frame mapping remain unverified.
The example captures nothing and performs no touch or app effects. Helper
fails required preflight. Apple/device execution is not qualified.

`Battery.tl` performs one S2j `device.system.battery()` query with identical
native bundle bytes on Rootfull and TrollStore. It never enables monitoring;
disabled monitoring returns explicit null/unknown fields. Levels use percent
0..100. Helper fails required preflight. Apple/device execution is unqualified.

`AppList.tl` performs one S2i `device.app.list({limit:16})` query on Root/
TrollStore native execution. The sorted primary registration list is partial;
omission does not establish absence. It queries no process state, launches
nothing and supplies no private paths. Helper fails required preflight.

`AppState.tl` performs one S2h `device.app.state(bundleId)` query on Root/
TrollStore native execution. `bundle.json` initially selects Settings.
`running:true` reports a corroborated registered process; `running:null`
means unknown and does not establish that an app stopped or is in foreground.
The example launches/kills nothing. Helper fails required preflight.

P5d Zoom.tl is preview-only by default and requires an authorized controlled
pinch surface, native execution, a declared optional touch.zoom capability,
and an available atomic two-finger driver. Helper remains unsupported. The
sample uses symmetric normalized points in the actual touch raster, not
unverified frame/display mapping; success does not prove visible completion.
There is no fallback or automatic retry.

P5d StorageStat.tl is a shared auto/Core metadata-only example. It compares
the managed fixture's exact decimal size via storage.stat and its own read-only
FileHandle.stat, closes in finally, and never reads content or writes/deletes.
It does not add to the five-case formal Rootfull helper CLI smoke suite.

P5c AppOpen.tl is an optional-capability Root-native-only launch example.
The scenario ships disabled and names Calculator only. Enable manually only
for an authorized controlled target. Helper and TrollStore runners cannot
launch. Accepted means one launch request accepted, not foreground verified;
no automatic retry. Packaging, import, preflight and preview launch nothing.

`AppInfo.tl` exercises S2g `device.app.info(bundleId)` once on Root/TrollStore
native execution. `bundle.json` selects the registered bundle, initially
`com.apple.Preferences`. Names/versions may be `null`; the observation makes
no running, foreground or absence claim. Helper fails required preflight.
No app is launched by this example. Apple/device execution is not qualified.

`RunningApps.tl` uses S2f `device.app.running({limit:16})` on Root/TrollStore
native execution under the existing A2 license gates. Its list is partial:
an empty list does not establish absence and no foreground state is inferred.
The same native bundle is used on both platforms. Helper has no app-query
provider and fails required capability preflight; no RPC fallback is added.

`SystemInfo.tl` uses the S2e shared `device.system.info()` provider. The same
`execution:auto` bundle reads local Foundation OS version, logical/active CPU
counts and physical memory on Root native, Root helper and TrollStore. It
keeps the memory byte count as a decimal string and performs one read-only
query. It does not require the touch broker or a helper owner RPC. The Node
matrix uses a controlled host; actual Foundation/JSC is a separate Apple gate.

`Touch.tl` additionally exercises the S2c Root/TrollStore **native** provider.
It requires `touch.batch` and uses the same bundle bytes in both native runners;
this native example keeps `execution:native`. S2d separately wires the Root helper
provider; no physical parity is claimed. Its `scenario.json` defaults to
`enabled:false`, so it only prints the three-command preview. Choose explicit `touch-pixels` coordinates for the actual driver raster or
`normalized` coordinates relative to that raster, never physical-display or frame
pixels by assumption. Set `enabled:true` to submit one
typed batch with explicit 20/21/20ms durations. S5a packaging source is wired for both variants; actual Apple package/device
qualification remains pending. This is not a device PASS.

`FrameCapture.tl` requests S3e licensed capture on Root/TrollStore native only, logs frame dimensions and actual storage format, and closes its opaque frame in `finally`. It does not dump pixels, save screenshots, call vision or open helper RPC. Run only on your intended device; this example is not physical qualification.

`FrameColors.tl` extends the native owned frame example with S3f `pickColor` and `pickColors`: one capture, one single RGB sample, one ordered batch with a duplicate point, then exact close in `finally`. It uses frame-pixel coordinates and the same bytes on Root/TrollStore native; helper and physical qualification remain unsupported/pending respectively.

`FrameSearch.tl` demonstrates S3g on the same native frame: sample a stored center pixel, search a contained ROI for the first exact RGB match, check two point colors, then close in `finally`. Tolerance is an integer per-channel deviation and step is actual frame-pixel stride. One capture, no recapture or helper RPC; physical qualification remains pending.

`Runtime.tl` is one source bundle for Root native, Root helper (when existing
native configuration/license permits) and TrollStore. It exercises module/JSON
loading, Unicode console output, runtime identity, optional capability denial
and `device.sleep(20)` in milliseconds. It does not request touch, capture,
storage, shell, app launch or any extension permission.

S1 source routes are implemented. Apple package builds and actual device
execution are **NOT RUN** at this checkpoint. Do not interpret Node simulation
or source-wiring checks as device qualification or full Core availability.

For authorized manual qualification, copy the same `Runtime.tl` directory to
the native scripts directory (`/var/mobile/Library/TLinkauto/scripts`, or the
existing Root `/rootfs` data-root equivalent) and select the bundle directory.
The manifest is `execution:auto`; helper selection remains the existing Root
configuration policy. No installation, copy to a device, start, or CI dispatch
has been performed by this batch. Keep identical file bytes for cross-runtime
comparison and record the exact installed runtime SHA independently.

New project creation in both UIs uses the shared v2 template. Old v1 JS example
files are absent from product directories and retained only as isolated regression
data under test/fixtures/legacy-js-v1. Independent RAW recordings and native
controller protocols are unchanged. The build embeds this canonical suite into both package flavors (Root DEB
package-owned usr/share/tlinkauto/Examples-JavaScript-v2, TrollStore TIPA app
resource Examples-JavaScript-v2). Actual Apple artifacts must be verified.
These package resources are never automatically copied or executed on install.
S5b adds the explicit root Scripts > Add > Import SDK v2 Examples action for
Rootfull and TrollStore, followed by confirmation. It creates one new managed
SDK v2 Examples folder or refuses an existing name, and starts no script.
The installer checks the complete compiled inventory; runtime capability and
device qualification remain separate. Rootless/RootHide import is explicitly
unsupported until their dynamic bootstrap path can be safely verified. See docs/js-sdk-v2-s5-common-examples.md
for exact package verification commands and current runtime/blocked API matrix.

Local component checks:

```sh
node scripts/check-js-sdk-contract.mjs
node scripts/check-js-sdk-runtime.mjs
```

On macOS use `node scripts/check-js-sdk-runtime.mjs --require-apple` to require
the real Foundation/JavaScriptCore component matrix. Both macOS validate jobs
use that flag. Actual iOS runner/build/Q3 gates remain separate.

P3b introduces three explicit read-only examples. ScreenCoordinateBasis.tl
observes a public UIKit UI/fixed-space quarter-turn basis (native only);
FrameGeometry.tl observes the exact already-owned capture geometry, not a
current live display or a pixel-to-touch transform (native only).
StorageDigest.tl is shared auto/Core and checks a known three-byte fixture
against SHA-256 without returning its contents. The five formal helper
qualification examples remain unchanged. No example runs on package install.

The expanded batch adds AppURLSupport.tl, StorageList.tl and FileReadAt.tl.
AppURLSupport explicitly observes one fixed standard scheme (`https:`) only
on Root native with declared automation capability; true means an observed
handler, null means unknown. It neither launches a URL/app nor returns any
handler identity. Helper and TrollStore are unsupported and never probe.
StorageList and FileReadAt are shared auto/Core, read-only, managed fixtures:
listing is nonrecursive and bounded; positional `readAtBase64` keeps its
owned file cursor unchanged. All three execute only on explicit script start.
