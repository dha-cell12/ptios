# SDK v2 TestHost lab observation sources (not production examples)

This is a distinct, manual-only source tree for six SDK v2 qualification
companions. Do **not** run these source directories directly. Prepare the
complete, independently runnable .tl bundles offline:

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

The command requires a new local directory and writes exactly six .tl bundles
with an identical common validation module, their own native Rich manifest
and prepared storage/qualification directory. It refuses existing output;
it does not install, import, transfer, launch or execute anything on a device.

Only after authorizing a separate lab device and installing the intended
Rootfull/TrollStore runtime, manually provision a fresh complete bundle
inside the managed Scripts directory via your existing lab workflow.
Select it for native execution; helper is intentionally unsupported.
One observation writes only its fixed new report:

- DeviceSettings.tl/storage/qualification/testhost-device-settings-v2.json
- SystemStatus.tl/storage/qualification/testhost-system-status-v2.json
- AppQueries.tl/storage/qualification/testhost-app-queries-v2.json
- ScreenGeometry.tl/storage/qualification/testhost-screen-geometry-v2.json
- DescribeScreen.tl/storage/qualification/testhost-screen-describe-v2.json
- DescribeScreenOCR.tl/storage/qualification/testhost-screen-describe-ocr-v2.json

Never overwrite or retry an uncertain publication. If a report already
exists, use a manually created fresh project for further observations.
Do not enable battery monitoring, change settings, invoke raw tasks, launch
apps or probe peer services. The code only observes the typed provider and
creates one local report. AppQueries checks the typed running inventory but saves counts/flags only; no URL handling or foreground claim. ScreenGeometry checks the full P3a live-display schema (38 exact fields): UI/reference/native dimensions, nominal render dimensions when the integral bounded product is representable, independent touch-driver dimensions and matching registration token when observed, and separately the display-observation generation. Missing/invalid/drifting touch metadata remains null; nominal render is never verified as an actual raster. No capture, frame conversion, AX or rotation/mapping inference. Older pre-P3a reports do not satisfy this updated structural schema; prepare fresh lab projects, do not overwrite existing reports. DescribeScreen performs one private capture, no OCR; DescribeScreenOCR is a separate explicit project with fixed 64x32 top-left frame-pixel ROI and required capture/describe/OCR capabilities. Only run either capture project on a separately authorized lab device displaying a controlled non-sensitive screen. Both keep metadata only, no pixels, OCR text/confidence, IDs or AX/foreground data.

For an explicitly exported report, review on a local computer:

    node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json

A structurally valid PARTIAL report has not qualified the device. The reviewer
does not contact a device or compare it to external measurements. A FAIL report
is a failed observation even if its structure is valid; malformed data is
rejected. See [S5f settings/status handoff](../docs/js-sdk-v2-s5-testhost-observations.md), [S5g app/geometry handoff](../docs/js-sdk-v2-s5-app-geometry-observations.md) and [S5h describe handoff](../docs/js-sdk-v2-s5-describe-observations.md).

The [S5j offline candidate preflight](../docs/js-sdk-v2-s5-qualification-preflight.md) checks expected SHA and pristine six-bundle output via --lab-dir, without executing source or reading unknown reports. Staging syntax-checks the common module as data rather than evaluating it.

The seven historical test-host companions remain separate. [S5i unavailable capability tests](../docs/js-sdk-v2-s5-negative-capability-qualification.md) are internal component fixtures, not projects in this source tree or the six-bundle inventory.
