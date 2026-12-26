# SDK v2 staged runtime example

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

New project creation in both UIs uses the shared v2 template. Existing packaged
v1 examples and native-generated recording replay retain their legacy paths
until S5 migration; they are not relabeled as v2. The example directory here is
not yet automatically embedded into both packages.

Local component checks:

```sh
node scripts/check-js-sdk-contract.mjs
node scripts/check-js-sdk-runtime.mjs
```

On macOS use `node scripts/check-js-sdk-runtime.mjs --require-apple` to require
the real Foundation/JavaScriptCore component matrix. Both macOS validate jobs
use that flag. Actual iOS runner/build/Q3 gates remain separate.
