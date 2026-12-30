# SDK v2: test execution and v1 example retirement

The product has one JavaScript example source: `Examples-JavaScript-v2/`.
The 21 Rootfull v1 bundles, 12 TrollStore compatibility scripts and seven old
TestHost companions have been removed from product/active script directories.
The 82 historical files (42 JS) exist only under `test/fixtures/legacy-js-v1/`
with original Git blob hashes, for independent native/protocol regression.
No v1 JS example is shipped or seeded. The package verifier refuses JS under
the retired Root examples path and all TrollStore CompatibilityExamples.
Rootfull/RootHide/Rootless package installation now copies the verified 42-bundle
suite into `scripts/SDK v2 Examples` before removing unchanged historical JS v1
bundles from `scripts/examples`. The installer compares all filenames, lengths,
SHA-256 hashes and descriptor identities against the 21 archived bundles.
Edited bundles, extra files, unknown projects and native RAW recordings remain.
An existing v2 directory is accepted only if its complete inventory matches;
modified/colliding destinations are preserved and the installer prints a warning.
The migration prints its result and removed/preserved counts to the package
manager installation log. RootHide uses the shared `/rootfs/var/mobile` data
view. No script is executed.
The app puts `SDK v2 Examples` first. The old `examples` directory is displayed
as `RAW & Saved Scripts`; its actual path stays unchanged for native callers.
The PC qualification tool itself never modifies installed device files.

This does not remove native RAW/TCP/helper/controller protocols or their tests.
The retained compatibility runtime still serves independently audited callers;
this checkpoint retires product examples, not every legacy native binding.

## One entry point

Run from the intended checkout:

```sh
node scripts/run-sdk-v2-qualification.mjs --phase plan
node scripts/run-sdk-v2-qualification.mjs --phase pc
# macOS with Xcode only:
node scripts/run-sdk-v2-qualification.mjs --phase apple
```

Each invocation creates a fresh directory under the OS temporary directory and
prints its absolute path. `--out NEW_DIRECTORY` can select another new directory
outside the checkout; existing output is refused, never merged or overwritten.
The checkout must remain unchanged while a run is in progress. Windows C++
checks require a Visual Studio x64 developer shell (`cl` on PATH); missing
compilers are failures, not native PASS. A clean exact commit is needed before
device evidence can complete. No Git checkout/index/config changes are made.

Every output contains `test-plan.json`, `checklist.md`, an entirely NOT_RUN
`device-results.template.json` and a phase `summary.json`. Executed checks have
separate logs. The plan pins the source commit, dirty state and canonical
example inventory. PC executes all 110 declared independent checkers with the
SDK's native compiler gate required. Apple delegates to the existing strict
all-checker diagnostic runner with Xcode SDK/environment preparation. Running
Apple mode on Windows writes BLOCKED_ENV and exits 2 without a fixture run.

The SDK runtime gate also executes the qualification tool's regression test.
The manual `SDK v2 qualification reports` Actions workflow exports plan/PC/
Apple evidence separately. Actual eight-package builds still use the existing
Build and StreamControl workflows; those outputs are not invented by this tool.
Those two existing workflows also export `sdk-v2-plan-root-<sha>` and
`sdk-v2-plan-troll-<sha>` artifacts before their component/build steps, so the
checklist and NOT_RUN device template are available from the current branch's
ordinary CI run. The separate new workflow is manually selectable once GitHub
registers it on the default branch; the CLI works directly from the checkout.

## Actual device matrix

The checklist contains eight package variants: Rootfull, RootHide, Rootless and
TrollStore, each observe/enforced. It contains 450 example cases: all 45 bundles
across those four native lanes plus Rootfull helper, each license mode.
RootHide/Rootless are package variants, not new SDK runtime names: their
`device.runtime.info()` identity remains rootfull/native. Check package flavor
independently. Observe-mode license faults verify reporting and unchanged
authority; enforced-mode faults require authorization refusal and cleanup.

Five baseline helper examples use the existing explicit helper smoke CLI:
Runtime, StorageRead, StorageHandle, SystemInfo and Wait. StorageCreate remains
a separately chosen write test. The 35 native-only bundles must refuse helper
preflight before user entry; that records an expected UNSUPPORTED result, never
a claim that the provider ran. RootHide/Rootless require independently verified
installed managed-path verification; their UI import/helper CLI remains
unsupported. Their v2 suite is provisioned by the package installer, so the
unsupported manual Import button is not needed to see the examples.

P5d Zoom is a disabled native-only scenario, requiring a separately authorized
pinch surface, admitted atomic pairs, exact effect count, stop cleanup and
independent visible pinch verification. StorageStat is shared auto/Core,
metadata-only; the exact known fixture size must agree for path and owned
handle queries and the handle must close. Formal helper smoke remains the
existing five examples, not all auto bundles.

P5c AppOpen is Root-native only, optional and disabled by default. Its enabled manual scenario requires an authorized controlled target, one launch attempt, accepted-not-foreground result and independent foreground observation. Helper and TrollStore refuse without effects. No automatic retry.

P5b Alert/Dialog examples ship disabled and use optional feedback capabilities.
On Root native, manually enable a scenario only when an operator is present
with an isolated test screen. Record actual response and choice index (null
for no choice), compare with the configured expected response; independently
verify display, response, and dismissal. A cancelled or timed-out scenario
is not a match to the default expected confirm/selection. A timeout may have
shown a modal and is nonretryable. On TrollStore, require unsupported capability
refusal without fallback; on helper the native manifest refuses before entry.
Neither preview nor a successful queue/response alone establishes physical UI evidence.

Execute in this order on an explicitly selected lab device:

1. Verify the exact installed package/commit and package example bytes.
2. Run baseline runtime/module/Unicode/read-only storage tests.
3. Run metadata queries and retain explicit partial/unknown values.
4. Use the controlled TestHost screen for frame/color/crop/match/OCR tests.
5. Run preview scenarios, configure an explicit local copy, record its input
   hash, then verify the enabled scenario against independent ground truth.
6. Run Touch last in the chosen TestHost pad with exact effect counts.
7. Complete the 100 lifecycle cases: missing capability, invalid arguments,
   stop, deadline, exception, revoke, ownership, expiry, contention and soak.

Each of ten runtime/license lanes has a 20-run soak case. Record 20 actual timing
samples and verify no remaining owned handles/held touches or growing resource
baseline. Percentiles are calculated per matched lane's soak case, never from
mixed operations. Independent TestHost build/report collection remains separate.
Six typed observation bundles are prepared by the existing
`prepare-testhost-sdk-v2-observations.mjs` tool; no archived v1 script is selected.

## Report review

Copy the generated device template to a new results file and fill it from real
operator evidence. Do not fill PASS from a PC/CI simulation. Each completed row
needs an artifact hash matching its package variant, input hash, duration,
relative evidence reference and every required result/ground-truth/cleanup check.
Scenario cases require both preview and configured-enabled evidence. Never
retry an uncertain publication; use a fresh project for another observation.

```sh
node scripts/run-sdk-v2-qualification.mjs --phase review \
  --plan /path/to/test-plan.json --results /path/to/device-results.json
```

Review requires the same current candidate and inventory. Duplicate JSON keys,
unknown/duplicate/missing cases, changed plan/source identity, unsupported-as-
success, incomplete assertions, missing hashes, preview-only assertions and
short soak samples refuse completion. Review never opens referenced evidence
paths or contacts a device. It checks operator report structure, not artifact
authenticity, installed runtime identity or physical ground truth independently.
`deviceQualified`, `artifactAuthenticityVerified` and
`installedRuntimeSHAVerified` stay false. No raw pixels/OCR text/credentials are
needed in this report; store controlled evidence separately.

Exit 0 means PLANNED, a completed PC/Apple component phase, or structurally
complete operator evidence, as identified by `summary.json`. Exit 1 means a
failed/refused check; exit 2 means environment blocked or evidence incomplete.
NOT_RUN is retained for all unexecuted package/device gates. Production release
qualification requires separate human review of the real artifact/device evidence.

P3b separately observes the UIKit UI/fixed coordinate basis and an owned
frame's stored capture geometry (both require native mode; no touch/HID mapping
is granted). Verify these observations against controlled expected geometry,
not mere matching extents. StorageDigest is shared auto/Core; compare to an
independently known SHA-256 and exact byte size. Neither new observation
permits frame-to-touch conversion or claims physical qualification.

Expanded batch: AppURLSupport is Root-native-only, optional capability. An
explicit run checks `https:`; a true observation or null/unknown is valid,
never infer false or app launchability. Verify zero launches and no handler
identity output. Root helper/TrollStore must refuse without provider calls.
StorageList and FileReadAt are shared Core: compare the exact managed known
fixtures, full and limited root result and truncation (nested paths are covered
by the independent native fixture); verify positional bytes/EOF and
unchanged file cursor before close. The formal helper five-case acceptance
remains unchanged; these are additional ordinary managed examples.
