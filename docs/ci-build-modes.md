# PTIOS CI: DEV FAST and RELEASE FULL

The macOS hosted-runner queue previously acquired one runner for validation
and six for Root DEBs, plus one for standalone TestHost if selected. The
independently path-triggered TrollStore workflow acquired three more runners.
This design uses Ubuntu for lightweight source planning/contract checks and
keeps actual Apple Foundation/JavaScriptCore, native sanitizers, iPhoneOS and
simulator syntax and package validation on macOS. Linux is **not** a substitute
for the Apple build or a device qualification.

## Which mode to run

Manual **Build** (`.github/workflows/build.yml`) defaults to `dev-fast`;
the existing inputless GitHub CLI dispatch remains valid. For the RootHide
test phone use this mode while iterating. TestHost and TrollStore are explicit
opt-ins. Do not release Observe binaries.

| Manual Build mode | Root DEBs | TrollStore TIPAs | Optional TestHost | macOS jobs |
|---|---:|---:|---|---:|
| DEV FAST (default) | RootHide Observe | none | same Apple validation runner | 2 |
| DEV FAST + TrollStore | RootHide Observe | Observe | same Apple validation runner | 4 |
| RELEASE FULL | Rootfull, RootHide, Rootless each Observe + Enforced | Observe + Enforced | same Apple validation runner | 6 |

The original full candidate with optional TestHost and both TrollStore modes
required up to **11** macOS jobs. RELEASE FULL now needs **6** regardless of
TestHost. DEV FAST uses **2**, an 82% reduction relative to that worst-case
11-acquisition path. Each Root flavor shares its brew/Theos setup on one
runner and each TrollStore pair shares its Theos/SDK/Swift-support tool
setup; final code is compiled separately for each requested license mode.
The plan job adds a lightweight Ubuntu gate; an opt-in TestHost portable
gate adds one Ubuntu job, not a Mac. No elapsed-time guarantee is made:
grouped dual-mode packaging is serial per flavor, and runner availability
remains external.

The same-candidate Root validation and, when requested, the full independent
TrollStore validation remain strict. Full mode runs both validations, including
common checks, rather than assuming one backend's tests qualify the other.
Standalone TrollStore `stream-app.yml` keeps its existing full default on
manual dispatch and normal path-filtered pushes/PRs. Only automatic **pushes
to codex/consolidate-legacy-implementations** no longer launch TrollStore;
request it from Build or dispatch StreamControl independently. Other branches
and pull requests are not downscoped. Root push/PR gates targeting `main` and
`newjs` still run all six Root variants, while the independent path-filtered
TrollStore workflow handles its existing push/PR checks. The manually selected
RELEASE FULL mode always includes both TIPAs in the same run.

### Commands (PowerShell / GitHub CLI)

```powershell
$gh = 'C:\Program Files\GitHub CLI\gh.exe'
$branch = 'codex/consolidate-legacy-implementations'
# DEV FAST: RootHide Observe only (default)
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch
# DEV FAST: also package the same-commit test application
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=dev-fast -f testhost_artifact=true
# DEV FAST + TrollStore Observe (TestHost is independent)
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=dev-fast -f trollstore_artifact=true
# RELEASE FULL: all six DEBs and both TIPAs in one run
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=release-full
# RELEASE FULL + TestHost IPA and simulator package
& $gh workflow run build.yml --repo dha-cell12/ptios --ref $branch -f mode=release-full -f testhost_artifact=true
# Standalone TrollStore (both modes by default)
& $gh workflow run stream-app.yml --repo dha-cell12/ptios --ref $branch
# Standalone TrollStore Observe only
& $gh workflow run stream-app.yml --repo dha-cell12/ptios --ref $branch -f mode=dev-fast
```

There is no installation or device execution in these workflows. The portable
Root plan also verifies a same-commit, source-only own-app UI SDK kit in
runner temporary space; it is not an IPA or uploaded artifact.

## Isolation, failure and retries

Each mode uses a separately created clean detached Git worktree at the exact
`GITHUB_SHA`. Theos and SDK tools live outside those source trees. Xcode
products, object roots, precompiled headers and app plist modifications are
mode-local. Root and TrollStore each validate their public key, license plist,
compiled-mode evidence and every pre-existing package gate. A mode's exact
DEB/TIPA and validation manifest are copied to a dedicated runtime/mode
output directory only after validation succeeds. Uploads keep the existing
names and require that exact mode's ready marker. On full builds both modes
are attempted even if the first fails, and a mode failure still fails the
job/workflow. A successful other mode may upload; do not confuse a partial
artifact set with successful RELEASE FULL.

TestHost portable validation and packaging are optional but not silently
ignored if requested. Their failures remain visible and fail the workflow.
If all required Root Apple validation has passed, an independent later
TestHost failure does not invalidate or block Root DEBs. A failed required
Apple validation never sets the release-admission marker; no Root DEB builds
run in that case. TestHost IPA/simulator package and metadata are reviewed
against the candidate SHA before upload.

A grouped job retry rebuilds all modes in that runtime group from new clean
worktrees, including a previously successful mode. On attempt > 1, a freshly
validated artifact replaces the matching artifact name of the same run so
the established artifact names remain unambiguous. An unsuccessful mode is
never uploaded; always check workflow/job status and current artifact digest
before installation. Successful artifact IDs can change on retry. Root DEB
names remain `TLinkauto-<runtime>-deb-<mode>`; TrollStore names remain
`StreamControl-tipa-<mode>`. TestHost remains `TLinkTestHost-<SHA>`.

This is CI scheduling/build isolation, not a relaxation of release gates or
physical-device qualification. Foundation/JSC/ASan/UBSan and Apple linking
still require a real macOS runner. Reported job counts are expected pipeline
shape, not measured runtime performance.

### UI Broker validation-only (manual)

Run the registered `build.yml` workflow manually with `ui_broker_only=true`,
`mode=dev-fast`, `testhost_artifact=false`, and `trollstore_artifact=false`
for development of the opt-in UI IPC transport. It delegates to `test-host.yml`
without its optional settings candidate; all production jobs are skipped.
This acquires one macOS runner after portable checks, runs the real separate-
process Darwin broker fixture under ASan/UBSan, requires its explicit PASS marker,
and syntax-checks iPhoneOS/iOS Simulator. No DEB, TIPA, IPA or source ZIP is
published, no device is touched, and production release gates are unchanged.
An unavailable kernel peer check fails this focused validation rather than
reporting a misleading cross-process pass.
