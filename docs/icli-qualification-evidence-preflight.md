# Q1/TestHost qualification evidence preflight (offline)

Scope: support the existing Q2/Q3 gates after M1, not a new runtime/API feature.
Base: `398b8c40f5b68d68feaa3a98d425f595b725bbad`.
No production source, entitlement, permission, helper, socket protocol, device
installation, setting, clipboard access, or release gate is changed by this
tranche. The only workflow delta is the separate manual TestHost packaging
workflow and its offline artifact checks.

For the SDK v2 candidate/source/packaged resource and explicit helper/lab
input scope, the separate [S5j offline readiness command](js-sdk-v2-s5-qualification-preflight.md)
checks clean exact SHA, fixed byte equality and optional helper smoke report
without replacing the actual TestHost artifact or device reviewer here.

## 1. Build on an authorized macOS/Xcode host

Use a clean checkout of the **same full Git SHA** as the intended runtime
candidate. Do not reuse old artifacts or infer identity from filenames.

```sh
git status --short
git rev-parse HEAD
python3 scripts/build_tlink_testhost.py --sdk iphoneos
python3 scripts/build_tlink_testhost.py --sdk iphonesimulator
```

The builder already runs local `codesign --verify --strict` before packaging.
It now writes the final archive's SHA-256, byte length and fixed artifact
filename in its external `TestHostBuildInfo.json`. The embedded BuildInfo
continues describing the build; it cannot contain its own archive digest.
The two sidecars are in separate SDK directories. Keep the matching pairs.

Optional, separately scoped lab brightness candidate (build only):

```sh
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphoneos
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphonesimulator
```

The independent **TLink TestHost qualification artifacts** workflow
(`.github/workflows/test-host.yml`) remains manual-only. Its standard and
optional settings-candidate jobs now review each inner archive and sidecar
after building, before upload. No workflow was dispatched by this tranche.
If GitHub has not registered the workflow on the repository's default branch,
a feature-branch dispatch may not be available; use the direct macOS commands
above in the intended clean checkout instead. No production workflow trigger
or permissions changed.

## 2. Offline review on Windows, macOS, or Linux (Python 3.10+)

After obtaining the matching inner IPA/ZIP and JSON sidecar, run from the
repository root. Replace FULL_SHA with the exact intended lowercase
40-character commit from an independently selected source, not the manifest.

```sh
python scripts/review_tlink_testhost.py --artifact test-host/build/iphoneos/TLinkTestHost.ipa --manifest test-host/build/iphoneos/TestHostBuildInfo.json --expected-sha FULL_SHA --sdk iphoneos
python scripts/review_tlink_testhost.py --artifact test-host/build/iphonesimulator/TLinkTestHost-simulator.zip --manifest test-host/build/iphonesimulator/TestHostBuildInfo.json --expected-sha FULL_SHA --sdk iphonesimulator
```

For the optional settings candidate, select the separate variant and paths.
Do not combine it with the standard package/report.

```sh
python scripts/review_tlink_testhost.py --variant settings_candidate --artifact test-host/build/settings-candidate/iphoneos/TLinkSettingsCandidate.ipa --manifest test-host/build/settings-candidate/iphoneos/TestHostBuildInfo.json --expected-sha FULL_SHA --sdk iphoneos
python scripts/review_tlink_testhost.py --variant settings_candidate --artifact test-host/build/settings-candidate/iphonesimulator/TLinkSettingsCandidate-simulator.zip --manifest test-host/build/settings-candidate/iphonesimulator/TestHostBuildInfo.json --expected-sha FULL_SHA --sdk iphonesimulator
```

Only the three explicitly supplied local files are read (the report is
optional). No network, archive extraction, executable launch, device contact,
automatic path or credential discovery, or raw report text in the output.
Reject non-regular/symlink/reparse leaf inputs, conflicting file identity or
size, oversized files, malformed/duplicate/nonfinite JSON and unsupported plist
types. Bound the archive to 64 MiB, executable to 32 MiB, report to 8 MiB,
and the other members individually. Legacy sidecars without the digest are
not silently promoted; regenerate the package with the current builder.

The reviewer confirms consistency, not authenticity: exact clean candidate
SHA, expected SDK/variant/bundle, fixed archive layout/members, external
digest, exact embedded metadata and Info.plist, and thin Mach-O architecture,
platform, SDK and minimum OS/structural code-signature envelope. It verifies
no cryptographic signer, entitlements, source provenance attestation or
device deployment. An altered archive plus recomputed/forged sidecar and
embedded declarations could be internally consistent. Obtain artifacts
through an independent trusted channel; verify actual signing and build
evidence separately on Apple. The reviewer never treats digest equality as an
authenticity proof.

## 3. Q3 handoff and report (requires explicit separate device authorization)

This is a checklist for the operator, **not an executed device run**.
Before any Q3 work, verify exact-SHA Q1 Apple and Q2 build/package for the
actual runtime (observe/enforced, as applicable) independently. Record which
of TrollStore, Rootfull, Rootless and RootHide actually built, their OS and
architecture. A TestHost package is not the production runtime.

On a dedicated authorized lab device, manually install matching packages and
open standard TestHost foreground. Ensure no other automation owns fingers or
frames. Only when explicitly authorized to execute existing device tests,
the existing runner can be used:

```sh
python scripts/qualify_tlink_testhost.py --host DEVICE_IP --runtime trollstore --device-authorized --runtime-sha FULL_SHA --device-label lab-iphone --iterations 10 --duration 600 --idle-seconds 5 --output test-host/build/device-result.json
```

Use the correct runtime and exact declared installed runtime SHA, not merely
the TestHost SHA. The clipboard case remains SKIP by default; add its existing
separate opt-in only on a specifically authorized dedicated clipboard. Do
not use an important real clipboard. Settings-candidate actions also require
separate manual confirmations under their existing scope.

When the operator has produced a report, review it offline against the exact
same standard device artifact and independent candidate SHA:

```sh
python scripts/review_tlink_testhost.py --artifact test-host/build/iphoneos/TLinkTestHost.ipa --manifest test-host/build/iphoneos/TestHostBuildInfo.json --expected-sha FULL_SHA --sdk iphoneos --report test-host/build/device-result.json
```

The runner now records the explicit requested iterations/duration/idle and
device/clipboard opt-in plan, including no-device SKIP and connection FAIL.
The preflight checks ordered cases for each requested iteration, all five
explicit manual gaps, source and runtime declarations, cleanup, final
touches, and bounded metrics scopes/counts. Old reports without this plan
cannot establish the requested completeness; preserve them as historical
evidence, do not edit them to manufacture a matching plan.

Separate brightness reports continue to use the prior
`scripts/validate_settings_candidate_report.py`; never treat that report as
a standard TestHost Q3 result. A single primary runner report is deliberately
partial. Complete independent evidence for all applicable runtimes, device/OS
and orientation matrix, native Smart Wait and stop/late callback, OCR boxes
and emoji glyphs, and scoped streamd/store/CPU/FPS/soak/cleanup as required
by the roadmap. Record unsupported separately from NOT RUN; do not lower the
gate if an existing transport cannot supply ground truth.

## 4. Exact status and exit contract

- `PARTIAL`, exit 0: package-only structural consistency or a consistent
  partial primary report with matching declared and observed SHA. **Not** a
  package authenticity, deployment, device or release PASS.
- `BLOCKED`, exit 1: structurally coherent report is SKIP/FAIL or lacks a
  declared/observed matching SHA.
- `FAIL`, exit 1: missing, malformed, oversized, tampered or contradictory
  evidence; a stable reason is emitted, no host/device label/raw error/path
  or archive bytes printed. Usage error exits 2.
- Every result keeps `qualification_complete=false`, `device_verified=false`,
  `eligible_for_production=false`, `artifact_authenticity_verified=false` and
  `installed_runtime_verified=false`. Package `codesign_verified=false`
  expresses the offline check's limitation, not a finding of bad signing.

Review and accept Q0/Q1/Q2 independently. This helper cannot complete Q3;
it neither contacts the device nor alters production readiness.

## 5. Local regression

```sh
python -m unittest discover -s test -p test_testhost_evidence.py -v
node scripts/check-testhost-qualification.mjs
node scripts/check-settings-candidate-safety.mjs
node scripts/run-apple-native-diagnostics.mjs --list
```

Unit archives and fake device observations are intentionally synthetic.
They exercise strict parsing, tampering, report omissions and permission
contradictions, not Apple compilation, valid signing or real Q3. No fake
package can promote device qualification. Actual Apple results, if any,
must be attached for the exact candidate SHA; no device run from Windows.
