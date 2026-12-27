# SDK v2 TestHost lab observation sources (not production examples)

This is a distinct, manual-only source tree for four SDK v2 qualification
companions. Do **not** run these source directories directly. Prepare the
complete, independently runnable .tl bundles offline:

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

The command requires a new local directory and writes exactly four .tl bundles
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

Never overwrite or retry an uncertain publication. If a report already
exists, use a manually created fresh project for further observations.
Do not enable battery monitoring, change settings, invoke raw tasks, launch
apps or probe peer services. The code only observes the typed provider and
creates one local report. AppQueries checks the typed running inventory but saves counts/flags only; no URL handling or foreground claim. ScreenGeometry checks live display only, no capture, frame conversion, AX or rotation/mapping inference.

For an explicitly exported report, review on a local computer:

    node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json

A structurally valid PARTIAL report has not qualified the device. The reviewer
does not contact a device or compare it to external measurements. A FAIL report
is a failed observation even if its structure is valid; malformed data is
rejected. See [S5f settings/status handoff](../docs/js-sdk-v2-s5-testhost-observations.md) and [S5g app/geometry handoff](../docs/js-sdk-v2-s5-app-geometry-observations.md).

The seven historical test-host companions remain separate.
