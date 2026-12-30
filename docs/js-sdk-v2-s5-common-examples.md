# S5a — Common SDK v2 example package source and qualification boundary

Checkpoint base: 4e1f3f15 (S4f). Historical S5a source checkpoint; the later [S5b explicit UI import](js-sdk-v2-s5-example-import.md) adds the user-confirmed Rootfull/TrollStore import without changing the package source layout. This is a package-source/readiness tranche,
not S4g AX implementation, a clean-break retirement, or device qualification.

## One canonical package source

The 45 project bundles in Examples-JavaScript-v2/ are the only v2 example
source. All bundle files (121 including the suite README) are packed as
the exact bytes from the checkout; there are no generated duplicate source
trees, v1 aliases or format conversions. The manifest is the actual v2 entry
truth; info.plist is optional in current native v2 admission.

| Flavor | Package-owned location (extracted artifact) |
|---|---|
| Rootfull DEB | usr/share/tlinkauto/Examples-JavaScript-v2/ |
| Rootless DEB | var/jb/usr/share/tlinkauto/Examples-JavaScript-v2/ |
| RootHide DEB | usr/share/tlinkauto/Examples-JavaScript-v2/ (bootstrap-relative) |
| TrollStore TIPA | Payload/StreamControl.app/Examples-JavaScript-v2/ |

The Root aggregate Makefile stages once into Theos's unprefixed staging
root before its existing scheme handling. The Rootless artifact validator
checks the actual /var/jb prefix. The TrollStore aggregate stages in
StreamControl.app before the existing signing commands, checks the payload
after copying, then packages normally. Existing workflow artifact validation
also verifies the **extracted** examples in each DEB and the selected TIPA
resource subtree. The TrollStore push/PR path filters include only the new canonical package
source and its specific package fixture, so edits to those inputs trigger the
existing checks. No branch/schedule trigger, sign/entitlement/license mode,
runner policy, or production gate is relaxed.

The staging tool has a fixed explicit inventory, rejects unexpected/missing
entries (including edited storage outputs), symlinks/junctions, hardlinks,
special files, oversized files and invalid demo metadata, requires disabled
scenario switches and checks canonical registry capability names. It uses
bounded file snapshots, exclusive writes into a fixed package-owned
subdirectory, no recursive delete, and only accepts an existing staging
suite if already byte-identical. A partial or changed old stage fails and
requires a clean build; it is never repaired/merged over existing files.
This tool operates on trusted build staging roots, not an adversarial
device filesystem, and is not a package-signature verifier.

Inventory digest is SHA-256 of the deterministically sorted relative file
path/length/per-file SHA-256 entries. The same checkout is required for both
artifact verifications. It is independent of archive timestamps, ordering
and unrelated binary bytes. Source changes legitimately alter this digest;
an equality result is package-content evidence, not license, runtime or
physical-device qualification.

## What can be manually copied or selected

The shipped resource is **not** placed in the writable scripts root and is
never automatically imported, overwritten, started, or configured as an
autostart script. At S5a the existing legacy compatibility/example installation and old native
recording replay were unchanged; S5c and [S5d](js-sdk-v2-s5-legacy-example-retirement.md) now migrate new recorded RAW and retire the TrollStore v1 producer respectively. At S5a a future UI import would create
new user-owned copies with explicit no-overwrite handling; S5a deliberately
adds no device file-copy action or import race.

For authorized manual use, copy one complete .tl directory from the verified
artifact resource (or the canonical repo directory) into a **new** directory
under the existing managed scripts root for the selected runtime. Preserve
all nested files, exact manifest and assets; do not copy loose main.js, merge
over an existing bundle or execute directly from package-owned storage.
Use the existing Root data-root equivalent (/var/mobile/Library/TLinkauto/scripts,
or /rootfs/var/mobile/Library/TLinkauto/scripts where the current install uses
that root) and TrollStore managed scripts directory. Copying/starting examples
on a physical device requires separate authorization. Retain exact SHA and
build-flavor identity for qualified cross-runtime comparison.

| Example group | Bundles | Execution / limitation |
|---|---|---|
| Common runtime/read-only data | Runtime, StorageRead, StorageHandle, StorageStat, StorageDigest, StorageList, FileReadAt, SystemInfo, Wait | auto; Root native, Root helper when selected by existing policy, TrollStore native; optional runtime capture remains gated |
| Common managed create-only | StorageCreate | auto; supported only when Darwin exclusive create and owner/root policy admit; explicit run creates two small files in own storage; no auto run |
| Native application metadata | AppInfo, AppList, AppState, RunningApps, FrontmostApp, WaitApp, WaitForegroundApp | native only, partial/endpoint-unverified as individually documented; no launch; helper unsupported |
| Native device metadata | Battery, ScreenSize, ScreenGeometry, ScreenCoordinateBasis, SettingsRead, SystemStatus | native only; unknown fields/geometry remain explicit; no setting mutation |
| Native owned visual | FrameCapture, FrameColors, FrameSearch, FrameMultiColor, FrameCrop, FrameMatch, FrameGeometry, ImageOpen | native only, owned capture/image scope; no UI action; helper unsupported |
| Native preview-first visual | FrameOCR, ScreenDescribe, ScreenDescribeContext, Screenshot, WaitColor, WaitImage, WaitText | native only; scenario ships disabled, configure intended scope before explicit run; screenshot enabled creates one exclusive file |
| Native bounded URL scheme | AppURLSupport | Root native only; optional capability, explicit script start, one fixed standard scheme query; true/null, no app/URL launch or handler identity. Helper/TrollStore unsupported. |
| Native explicit launch | AppOpen | Root native only; optional capability and disabled scenario; accepted launch only, no foreground claim or retry; helper/TrollStore unsupported. |
| Native feedback | Toast, Alert, Dialog | Root native only; disabled scenarios; independent operator and visual evidence required. |
| Native touch | Touch, Zoom | native only even though S2d has a separately gated helper touch provider; scenario ships disabled; exact explicit batch, not a physical touch claim |

10 auto, 35 native-only. auto does not grant helper execution or override
existing policy; manifests and runtime capabilities still determine admission.

## Remaining capability gates

The [S5i negative qualification](js-sdk-v2-s5-negative-capability-qualification.md) originally pinned 14 registry-only capabilities without adding a provider. P5a now wires feedback.toast on Root native and preserves explicit unsupported results on helper/TrollStore. The shared bootstrap and Apple preflight gates remain independently tested; hard-stop is still separate unqualified metadata.

60 of the 68 stable operation entries have a source-wired implementation
(including run-scoped cleanup); this is not a count of passed actual runner
or device checks, nor a claim of shared provider availability. The remaining
8 registry-only operations, and platform-specific effect boundaries, are explicit:

| Operation(s) | Reason / safe next condition |
|---|---|
| ui.snapshot / ui.find / ui.at / wait.element / wait.elementGone | No proven ready, already-authorized, foreground-only typed AX provider. The legacy TLinkAXPrepare initializes by calling _AXSApplicationAccessibilitySetEnabled, _AXSSetAutomationEnabled and requesting-client override symbols; legacy snapshot serializes free-form label/value/identifier without a dependable secure/private marker. Existing Root/TS fallback context paths can scan processes and TS fingerprint capture. Calling legacy AX and filtering afterwards is not a safe read-only contract. Require an independently proven no-activation/read-only provider, strict foreground/PID identity and lock readiness, field allowlist/redaction before access, bounded native/time/output and physical TestHost evidence. Do not populate AX in screen.describe or use UI results for an action meanwhile. |
| ui.tap | No complete trusted selector/coordinate/context mapping or approved action qualification; no inferred foreground pixel ownership. Cannot derive from a partial AX snapshot. |
| app.canHandleURL | Root native only, fixed standard scheme references; observed true or unknown null, no handler identity or launch. Root helper/TrollStore unsupported; physical device evidence pending. |
| app.open | P5c Root native one-attempt typed launch, explicit manifest, no uncertain retry or foreground claim; helper/TrollStore unsupported; actual effect qualification pending. |
| touch.zoom | P5d native Root/TrollStore atomic pair only; preview default, explicit touch-raster coordinate and independent device evidence; helper unavailable, no retry. |
| storage.remove | Existing v2 storage is read-only or create-exclusive, never overwrite/delete; removal requires separately approved managed transaction semantics. |
| feedback.toast | P5a Root native typed queued acceptance; optional scenario ships disabled; helper/TrollStore remain unsupported. See [P5a](js-sdk-v2-p5a-feedback-toast.md). |
| feedback.alert / feedback.dialog | P5b3 Root native owned system notification response (Alert OK/Cancel; Dialog 1–2 choices plus Cancel); optional disabled scenarios require an operator. Helper/TrollStore unsupported. Independent display/dismissal and actual matching response are required for device qualification. |
| clipboard.metadata | Existing C1b trusted foreground metadata provider gate remains closed; no clipboard content read or permission expansion. |

Root helper continues its existing restricted typed subset; no AX, app,
screen/capture, clipboard, generic raw task or new administrative lane.
Other legacy extension/TCP/RAW/controller features are independent, not
retired because v2 examples are now packaged. Remaining S5 work: explicit
safe import UX if desired, native recorder/replay migration before any v1
JS route retirement, exact Apple builds/op execution and separate authorized
Q3; preserve RAW/Python/TS/controller/other consumers.

## Direct verification commands

From the repo, offline with Node:

    node test/js-sdk-v2-examples-package-test.mjs
    node scripts/check-js-sdk-contract.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native

After extracting a real DEB into an empty local directory, verify with the
actual flavor (rootfull, rootless, or roothide):

    node scripts/stage-js-sdk-v2-examples.mjs --verify rootfull --root "<extracted-deb-root>"
    node scripts/stage-js-sdk-v2-examples.mjs --verify rootless --root "<extracted-deb-root>"
    node scripts/stage-js-sdk-v2-examples.mjs --verify roothide --root "<extracted-deb-root>"

After extracting the TIPA into an empty directory:

    node scripts/stage-js-sdk-v2-examples.mjs --verify trollstore --root "<extracted-tipa-root>"

Compare reported digest and retain build SHA/flavor/license mode alongside
each artifact. These are structural/byte-equality reports, not signed proof.
Q1 direct Apple command: node scripts/check-js-sdk-runtime.mjs --require-apple.
Q2 real macOS build/package/archive extraction and Q3 authorized device
TestHost runs remain separately required, NOT RUN on this Windows desktop.

## Local test evidence

S5a Windows/MSVC evidence: focused package CLI/fixture PASS twice (including the final push/PR dependency path assertion); one complete regression collection **111/111 PASS** in 371s (110 independent workflow checkers plus diagnostics runner unit, zero failures or failed-check retries). Strict SDK gate used --require-native (31 portable C++ suites plus Node/source/common example fixtures and the new package test). The dependency-only TrollStore path-filter addition and its targeted test were finalized before the SDK checker in the collection; final targeted test and final manifest independently verified unchanged 110-check/0-unsupported discovery. No production/native source or earlier checker implementation changed during the collection. Rootless/RootHide build source gates, license gates, AX/D1/G1, RAW/recorder and TrollStore/VPN existing gates all passed locally. Two independent packaging source reviews found no concrete compiler/CI/layout/signing blocker; trusted build-root scope is explicit. Actual Q1 Apple Foundation/JSCore, Q2 build/artifact extraction and Q3 device remain NOT RUN locally.

Final local canonical inventory: 33 bundles, 87 files, 42591 bytes, inventory SHA-256 01b358363abc13393cc74210bd93cb9bf51f6d10d870b5ac3406e45a8ced23cf.

S4g/P6 adds explicit tested readiness contracts for the same eight remaining
registry-only operations (UI snapshot/find/at/tap and element waits, clipboard
metadata, and storage removal). Production capability/method counts and
canonical package inventory are unchanged. See the
[closed readiness and activation requirements](js-sdk-v2-s4g-managed-provider-readiness.md);
synthetic provider proofs do not authorize a production backend.
