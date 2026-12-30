# S5j — Offline SDK v2 candidate qualification preflight

P1 managed OCR extends the preflight to 111 bound candidate blobs (105 prior
plus five model/provenance files and the compiled model inventory header).
Every supplied extracted package must also verify its exact official
eng/vie model resources. See [P1](js-sdk-v2-p1-managed-ocr-models.md).

Base 03cd74fc (S5i). Scope: consolidate candidate, package-resource, six lab
bundle and five Rootfull helper-smoke readiness using the existing reviewed
source/layout and helper protocol contract. This is an offline read-only
structural check, not an SDK/runtime/provider addition, device qualification,
artifact authentication, automatic CI/build/install/import/launch or release
gate. All v1 consumers, native/legacy/TestHost and external RAW/TCP/controller
contracts and permissions remain unchanged.

## 1. Independently choose the exact candidate

Choose the full 40-character lowercase Git commit from the intended checkout
or independently verified build handoff. Do not infer it from artifact
filename, helper result, lab report or a branch name.

    git rev-parse HEAD
    git status --short
    node scripts/preflight-js-sdk-v2-qualification.mjs --expected-sha FULL_SHA

Run from the intended checkout. The CLI uses its own fixed repository root;
it never checks out, changes the index, fetches, creates a build or uses
credentials. It reports the actual HEAD/branch (or detached), dirty status
including untracked files and submodules, hidden index flags (assume-unchanged
or skip-worktree), and digests of status/index flag listings, not raw paths.
The listing digest is not a worktree content hash or remote provenance.
Git environment selectors are scrubbed, optional index refresh disabled and
local Git replace objects disabled, so a replacement tree cannot masquerade
as the requested original SHA. Candidate HEAD/status/index flag digests
rejoin after all validations. A mismatch, dirty or hidden-index checkout is
blocked. Do not treat a prior SHA plus uncommitted source as a release
candidate.

The structural candidate-input check hashes 105 fixed Git input blobs
(including exact source bytes pinned LF/PNG; generated/native contract text
normalized to LF): 87 canonical example files, 14 unique lab staging source
inputs (six manifest/main pairs and two common resources), compiled inventory
header, helper case policy, operation registry and existing native helper
summary source. The original SHA's Git tree must contain exactly matching
regular tracked object IDs for these selected paths. It supplements the
clean status; it is not a full build/source authenticity attestation or
signature check. Trusted static local checkout and installed Git tools are
required, not a hostile-same-UID sandbox; do not edit during review.

The current immutable source inventory dimensions are:

| Inputs | Exact source scope | SHA-256 |
| --- | --- | --- |
| Production canonical examples | 34 bundles, 90 files, 52,195 bytes | `2e9bd9fd52db1724dd4732ef1bd17419dc55f34c66991d552f74fbaeb603eec4` |
| Separate manual lab observations | 6 bundles, 24 staged files | `03e01125d2573291cae25c1ef7fe91664c407ca210cd140d6ab78472857028da` |
| Rootfull helper selected inputs | 5 bundles, 15 files (subset of canonical) | `a672edfe365e82961ca0513cb58b0001e1c754722ba30328acedd94f8cd48f32` (subset digest, not helper CLI's full canonical inventory digest) |

The tool revalidates exact canonical manifests and disabled visual preview
scenarios through the existing inventory utility, checks generated compiled
inventory bytes, exact lab manifests/entries and source shape, fixed native
helper case order, and discovers the existing 110 independent checkers/zero
unsupported declarations without running them. Common lab JS is treated
as data and syntax-checked **without execution** in preparation/preflight;
a dirty/tampered module cannot run through the source check. Staging also requires exact lab source directory/member shape and rejects observed linked or changed source paths. Existing explicit
report reviewer and actual controlled runtime tests still use the known
lab schema module. No lab entry runs here.

## 2. Optional explicitly supplied local inputs (all read-only)

    node scripts/preflight-js-sdk-v2-qualification.mjs --expected-sha FULL_SHA \
      --lab-dir ./new-observation-projects \
      --helper-inputs ./fresh-local-SDK-v2-Examples \
      --package rootfull ./extracted-rootfull-deb \
      --package trollstore ./extracted-tipa

Use actual independently obtained local directories. Each flag is optional;
omissions are explicitly NOT_PROVIDED, not a claim that these checks ran.
Each package target may be provided once: rootfull, rootless, roothide or
trollstore. The existing verifier checks only the exact canonical resource
layout/bytes and absence of retired CompatibilityExamples in TrollStore;
no archive extraction, binary verification, signing, install, build or
attestation. Rootless/RootHide package bytes do not imply qualified UI import
or helper CLI support. Actual Q2 flavor build evidence remains separate.

For lab source staging use the existing offline tool in a new directory:

    node scripts/prepare-testhost-sdk-v2-observations.mjs ./new-observation-projects

The preflight `--lab-dir` expects that **pristine** six-project output, exact
24 files, complete relative directory set, no reports or extra files. After
an authorized real observation export the report separately and review by
`node scripts/review-testhost-sdk-v2-observation.mjs exported-report.json`;
structural PARTIAL is not Q3. Do not supply a used live project or a directory
containing sensitive reports.

`--helper-inputs` expects a fresh local copy of the canonical SDK v2 Examples
suite, or the five selected complete project directories. It reads only
Runtime.tl, StorageRead.tl, StorageHandle.tl, SystemInfo.tl and Wait.tl
(15 files); no unrelated sibling content or logs are read. Extra/missing
entries inside those five, including _logs from prior execution, refuse this
**pre-run** check. It does not prove on-device UID, ownership, imported
managed paths or runtime availability. The native helper CLI retains its
existing stricter on-device owner/session/descriptor checks independently.

All staged tree checks are exact byte matches, reject extra/missing entries
before opening unknown data, reject observed symlink/junction/hardlink,
nonregular, cross-volume or changing paths using bounded reads and rejoining
identity stamps. The explicitly selected root's OS-level aliases may resolve
to its real path; do not use a concurrently edited or hostile tree. The
package checks reuse existing trusted static extraction utilities with
their stated path-based limitations. No input is copied, repaired, deleted,
installed or changed by preflight. Paths, raw helper errors and private IDs
are not included in output.

## 3. Optional helper CLI structural evidence review

Only later on a separately authorized Rootfull lab device, after actual
matching runtime install and explicit fresh canonical import, the already
implemented native CLI may be run by an authorized operator:

    /usr/libexec/tlinkauto-jsd --client-run-sdk-v2-regression --repeat 1 --json

That command is **not invoked by preflight**. If its JSON output is separately
exported to a local file, provide the independently intended repeat count
(1..20) in the same offline review:

    node scripts/preflight-js-sdk-v2-qualification.mjs --expected-sha FULL_SHA \
      --helper-summary exported-helper-summary.json --helper-repeat 1

The bounded regular single-link UTF-8 JSON reader rejects oversized input,
BOM, duplicate keys, malformed/deep data, tampered canonical inventory digest
or repeat, wrong/stale/reordered/duplicate case records, invalid UUIDs,
changed helper instance, contradictory counts, failed/unknown state, missing
runLogVerified/workerRetired or nonzero RPC. A successful suite has exactly
5×repeat ordered records and zero failed/not-run. A coherently failed suite
has one last failed row and correct remaining notRun count; early pre-suite
failures remain blocked. It never echoes raw logs, errors, run/session/helper
UUIDs or paths. It returns only validated counts, status and file digest.

`STRUCTURAL_SMOKE_COMPLETE` means the reported successful shape/declared
native checks are consistent, **not** an independent verification of those
runs, logs, installed build SHA, package signatures or device provenance.
The native CLI JSON contains full canonical fixture digest, not runtime Git
SHA. The tool never fills in that missing identity using the checkout SHA.
`runLogsReverified:false` and `runtimeSHAVerified:false` remain literal; a
forged but internally consistent report is not authenticated. Retain original
authorized evidence and compare installed artifact SHA through the independent
device workflow. No raw native task, helper or socket contact in the tool.

## 4. Result and next authorized gates

- Exit 0, `READY_FOR_MANUAL_QUALIFICATION`: clean exact HEAD, bound input
  bytes match, inventory/checker discovery coherent and supplied optional
  checks structurally valid. Not a qualification or release PASS. It is valid
  for optional evidence to be NOT_PROVIDED at preparation time.
- Exit 1, `BLOCKED`: wrong candidate SHA, dirty checkout, hidden index flags,
  source-candidate mismatch or a structurally failed/incomplete helper smoke.
- Exit 1, `FAIL`: invalid Git identity/input/source or contradictory,
  changed, unsafe or tampered supplied data. Stable phase label, no raw
  diagnostics from the provided files.
- Exit 2: invalid arguments (including duplicate flags, invalid target,
  missing independent repeat paired with a helper summary).

Q0/Apple Q1, runtime/TestHost Q2 and physical Q3 are always
`not_run_by_preflight`. device_verified, qualification_complete,
runtimeSHAVerified, artifactAuthenticityVerified and eligible_for_production
are always false. The CLI only prints JSON, no implicit report-file creation
or other write. Preserve the six lab scripts, 14 blocked registry operations
and separate hard-stop metadata, all seven historical TestHost companions,
Root legacy CLI and old examples until equivalent actual coverage. No gate is
weakened.

For a **clean exact SHA** on an authorized macOS host:

    node scripts/check-js-sdk-contract.mjs
    node scripts/check-js-sdk-runtime.mjs --require-apple
    node scripts/check-clipboard-metadata-safety.mjs --require-apple
    node scripts/run-apple-native-diagnostics.mjs --list

Independent full Apple diagnostics are available through the existing
documented `scripts/run-apple-native-diagnostics.mjs` entry and
[Apple Native Diagnostics](icli-apple-native-diagnostics.md); they are a real
Apple operation, not executed here. Record the actual checker results and
same SHA. Component Q1 and actual three runner integrations are separate.

For Q2, follow existing Root/TrollStore build workflows and actual flavor
(observe/enforced where applicable), preserve package SHA/signing/build
metadata; the extracted resource comparator is only one part. Actual TestHost
device/simulator build and offline package review remain:

    python3 scripts/build_tlink_testhost.py --sdk iphoneos
    python3 scripts/build_tlink_testhost.py --sdk iphonesimulator

Review documented matching inner archives + sidecars against independent
FULL_SHA through [existing Q2/Q3 evidence preflight](icli-qualification-evidence-preflight.md).
No TestHost archive proves installed production runtime. Q3 requires separate
explicit controlled-device authorization, exact runtime artifact and installed
identity, actual TestHost and independent ground-truth/performance/cleanup
matrix; the six v2 structural lab observation reports and five helper smoke
records do not replace that evidence. Clipboard/AX gates remain closed.

**Manual GitHub workflow caveat (local refs only):** at inspection, local
`origin/HEAD` pointed to `origin/new-codex`; local and cached remote-tracking
`new-codex` both resolved to
`26359502d47dbfcf1b2c150a6cdb5a38c9c5f679`. That tree had only
`.github/workflows/build.yml` and its `on` section lacked workflow_dispatch,
while the current feature HEAD included workflow_dispatch in build.yml and
additional manual TestHost/Apple diagnostics/StreamControl workflows.
This is a verified local Git observation, not a fresh remote registration
check. A feature definition alone does not guarantee a dispatch button/API:
manual workflow registration may require workflow_dispatch on the default
branch. Use the exact-SHA direct authorized macOS commands if unavailable;
do not merge/change default/dispatch merely for this preflight. No remote
fetch or CI trigger was performed.

## Local verification

    node test/js-sdk-v2-qualification-preflight-test.mjs
    node test/js-sdk-v2-testhost-observations-test.mjs
    node scripts/check-js-sdk-runtime.mjs --require-native

Test uses an isolated temporary minimal Git fixture built from the actual
CLI/source/workflow declaration bytes, never stages or commits the user's
repository, and checks clean structural readiness, exact SHA refusal, bound
blobs, tracked/staged and untracked dirty states, assume-unchanged and
skip-worktree flags, actual replacement refs disabled, dirty throwing lab
source never evaluated, pristine six/five directories and both extracted
flavor fixtures, tampered/extra/linked/missing input and privacy-bound helper
summary/duplicate/count/order/identity/repeat/malformed/hardlink cases. No
artifact or synthetic fixture can supply Q1/Q2/Q3 or production eligibility.
Existing Node/source and Apple/portable SDK gates remain; the new test is
added to the existing strict SDK check, not a new official checker.

## Final local evidence

Final local S5j Windows/VS 2019 MSVC x64 immutable implementation regression: 110 official independent checkers plus one diagnostic-runner unit = 111/111 PASS, exit 0, 435 seconds in one pass. Strict SDK (`node scripts/check-js-sdk-runtime.mjs --require-native`) PASS in 131.3s, TestHost Q0 PASS in 10.1s. Focused actual isolated preflight CLI clean/dirty/mismatch/hidden-index/replacement-object tests, data-only staged/source linked/throw canary, six lab bootstrap, canonical package verifier, helper source policy, TestHost 100k state/25+20 Python tests, settings candidate 100k/80k/7 Python cases all PASS. Real current Windows checkout preflight correctly returned BLOCKED `checkout_dirty`, with expected HEAD 03cd74fcc552103189b85326dd3532271d88e050 and 105/105 candidate Git input blobs matching; optional evidence was NOT_PROVIDED. Exact canonical 33/87, lab 6/24 and helper 5/15 inventories current. No Apple Foundation/JavaScriptCore Q1, iOS/package/TestHost Q2 or physical device Q3 executed; no build, dispatch, install, device contact, source capability, transport or release-gate change. The fixture's isolated Git commits are synthetic test-only; the actual user's index/HEAD was untouched.

P5a current canonical inventory: 34 bundles, 90 files, 52,195 bytes, SHA-256 `2e9bd9fd52db1724dd4732ef1bd17419dc55f34c66991d552f74fbaeb603eec4`. The P5a preflight binds 124 candidate Git input blobs (including ten typed toast provider/bootstrap/registration/presentation inputs); the S5j historical evidence and table above remain historical.

P5b current canonical inventory: 36 bundles, 96 files, 56,317 bytes, SHA-256 `efcb080aba86a0747fb3db0d724a45e2153c85074c27491ca01605a40ca9e23f`. The offline preflight now binds 136 input blobs: six new canonical example files and six owned modal provider/compiled-chain and contract-validation source blobs, in addition to the 124 P5a inputs. P5a and S5j evidence remains historical.

P5b3/P2b retains the same 36 canonical bundles, 96 files and canonical inventory SHA as P5b. The offline preflight pins 155 candidate Git blobs: 136 from P5b plus the system notification ABI header and 18 direct AppQueries/native cached/live-authorization source and build inputs. A changed guard fails the Git blob identity check even when examples are byte-identical. This remains structural provenance, not Apple execution or physical qualification.

P5c adds the optional disabled AppOpen.tl example and its direct Root-only provider chain. Canonical inventory is 37 bundles, 99 files, 57,952 bytes, SHA-256 5b51c5e22d541f3e9095a3aeb85e38aba54e499de25b3dac53e8013972b15502. Offline preflight pins 161 candidate Git blobs (previous 155 plus three example files and three AppOpen provider inputs). Example preview/import/structural preflight never launches an app; helper/TrollStore remain unsupported. Apple/device qualification is not implied.

P5d adds optional disabled Zoom.tl (Root/TrollStore native atomic pair; helper unsupported) and StorageStat.tl (shared auto, managed metadata only). Canonical inventory is 39 bundles, 105 files, 61,586 bytes, SHA-256 cd7cfd001482838220ecc5913a5d20b22ab7af1daf780b2dae97c3bf62b40599. Offline preflight pins 182 candidate Git blobs (previous 161 plus six example files and fifteen Zoom/storage metadata provider inputs). Offline structural preflight hashes committed fixture bytes only; runtime preflight executes no example entry, device input, metadata lookup or app launch. The formal five-case helper smoke remains unchanged; actual native/device qualification is separate.

P3b adds ScreenCoordinateBasis.tl, FrameGeometry.tl (both native-only) and
StorageDigest.tl (shared auto, managed read-only). Canonical inventory: 42 bundles, 112 files, 65,303 bytes, SHA-256 d1d02ff96205ebe110276cc23cce6d9a6a17882afb5ece3949a25f30eff62e7e.
The exact offline candidate
input count is now 197 Git blobs: previous 182 plus seven example files and
eight bound provider-source inputs. The upper bound remains explicit (224).
Neither the package inventory nor structural input digest constitutes an actual
runtime, Apple, or physical qualification.

The expanded batch combines P3b with AppURLSupport, StorageList and FileReadAt.
Canonical suite: 45 bundles, 121 files, 70,010 bytes, SHA-256
`42a93e486e3a5effb577ba7bf27266e38bb9a1f29eaed1dc5c323740f082867f`.
Preflight now pins 214 Git input blobs: 197 P3b inputs plus nine example files
and eight new URL/managed directory/positional-read source inputs. The explicit
224-input cap is unchanged. Controlled preflight does not execute any examples,
observe installed applications, read user storage, launch an app, change a
permission or qualify an installed device. The six TestHost and five formal
helper cases remain unchanged.

S4g/P6 retains the same canonical 45 bundles/121 files and 70,010-byte
inventory SHA `42a93e486e3a5effb577ba7bf27266e38bb9a1f29eaed1dc5c323740f082867f`.
Preflight now binds 220 candidate Git input blobs (214 previous plus six
shared closed-gate/UI/clipboard/owned-removal readiness source inputs). The
224-input cap, six lab observations and five formal helper cases remain
unchanged. This is structural provenance of a readiness model only, not
provider or device admission.


S4g2 pins six further standalone local-TestHost inputs: local registry, panel
source/interface, app entry, scene manifest and builder (226 candidate Git blobs
exactly). These bind provenance, not app launch, package/device verification or
production UI authorization.
