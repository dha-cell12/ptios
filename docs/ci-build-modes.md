# PTIOS CI: one selected product, or full release

Use the registered **Build** workflow. It has one `mode` dropdown; there are
no TestHost/IPA, UI-broker-only, or extra TrollStore toggles. The default is
`dev-fast` for the current RootHide iPhone.

| Mode | Installable product | macOS runners | Validation |
|---|---|---:|---|
| `dev-fast` (default) | RootHide Observe DEB | 1 | Developer SDK/native/package gates |
| `rootfull` | Rootfull Observe DEB | 1 | Same developer gates |
| `rootless` | Rootless Observe DEB | 1 | Same developer gates |
| `trollstore` | StreamControl Observe TIPA | 1 | Developer SDK/native/package gates |
| `release-full` | Six Root DEBs + two TrollStore TIPAs (Observe and Enforced) | 6 | All previous Root and TrollStore checks, independent release gates |

All developer selections run the portable contract on Ubuntu, then validate
Apple SDK/runtime and selected native/packaging checks on **the same macOS
runner that builds the chosen binary**. A failing developer check prevents
packaging/upload. No separate Mac validation job or qualification-plan artifact
is produced for developer builds. Full checks are not silently marked PASS:
`ci-build-tier.txt` in each validated artifact identifies tier and exact SHA,
and `deviceQualified=false`. Developer artifacts are Observe-only, not release
qualification. Full modes retain all original full validation checks before
building, per-flavor isolated worktrees, license and package artifact review,
and exact-SHA provenance. Automatic push/PR on release branches remains full;
TrollStore's independent path-filtered workflow is retained.

## Commands (PowerShell / GitHub CLI)

```powershell
$gh = 'C:\Program Files\GitHub CLI\gh.exe'
$branch = 'codex/consolidate-legacy-implementations'
# RootHide, the default for device iteration
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch
# Other single products (choose one)
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=rootfull
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=rootless
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=trollstore
# Complete release matrix (all native safety checks)
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=release-full
```

The standalone StreamControl workflow retains its prior `release-full` default
when invoked directly; use the single registered Build dropdown with `trollstore`
for a one-TIPA developer build. Normal push/PR also remains full. Neither workflow downgrades an automatic release to the
developer tier.

## No test-only IPA builds

No CI workflow builds or uploads a standalone TestHost or settings candidate
IPA. Its existing source/unit checks may still run, including iPhoneOS/iOS
Simulator **syntax only**, and the standalone historical `test-host.yml` is a
source-validation workflow with no artifacts. Use the real installed apps in
[the device QA matrix](sdk-v2-real-app-qa.md). TestHost sources remain for local
regression diagnosis only; local fixture results never qualify cross-app UI.
The production TrollStore TIPA is a real product, not the retired TestHost IPA.

## Artifacts and failure isolation

Artifact names stay `TLinkauto-<runtime>-deb-<mode>` and
`StreamControl-tipa-<mode>`. Each package is built from a separately-created
clean detached Git worktree at the exact `GITHUB_SHA`, reviewed for runtime,
architecture, license mode, SDK examples and OCR models before its ready marker
and upload. No invalid or failed package is uploaded; full matrix partial
success is not a successful release. Retries rebuild clean source and replace
only the same run's validated artifact names. Verify artifact digest/SHA before
installing. Actual device tests happen outside CI. A single runner reduces
queue acquisitions; elapsed time still depends on hosted runner availability.
