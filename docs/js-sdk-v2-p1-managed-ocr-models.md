# P1 — Managed Tesseract models (SDK v2)

The RootHide Calculator functional smoke found absent `eng.traineddata` /
`vie.traineddata`. This implementation ships one offline, immutable model set
for **SDK v2 native** Rootfull, Rootless, RootHide and TrollStore. Legacy OCR
Task 91, script helper RPC and controller/RAW transport retain their existing
model source/OEM semantics; no user-managed models are modified.

## Provenance

Official [tessdata_fast 4.1.0 release](https://github.com/tesseract-ocr/tessdata_fast/releases/tag/4.1.0)
is pinned to commit `65727574dfcd264acbb0c3e07860e4e9e9b22185`.
The official non-truncated Git tree was checked and the downloaded bytes were
matched against its Git blob identities. The original LICENSE and README are
included with the unmodified model bytes and a local PROVENANCE notice in
`third_party/tessdata_fast/4.1.0` (Apache-2.0). No upstream NOTICE file was
present in that tree. This is not the MIT licence of the G8 wrapper.
The vendored Tesseract header identifies engine version 5.4.1; upstream release
documents Tesseract 4+ compatibility and these models are LSTM-only (OEM 1).
Actual vendor initialization on iOS is still a separate test.

| Model | Bytes | SHA-256 |
|---|---:|---|
| eng | 4113088 | `7d4322bd2a7749724879683fc3912cb542f19906c83bcc1a52132556427170b2` |
| vie | 531275 | `79df64caf7bcfb2a27df5042ecb6121e196eada34da774956995747636d5bfa1` |

The package checker pins exact sizes/SHA-256, upstream blob IDs, license/readme
and provenance. It uses source-controlled bytes, does not fetch models during
build or runtime, rejects missing/extra/linked/altered files, and refuses
partial/tampered restaging rather than silently repairing. Build roots are
controlled by the packager; this path-based staging tool is not a sandbox
against a concurrent hostile build-root writer.

## Package layout and validation

| Flavor | Extracted package path |
|---|---|
| Rootfull | `usr/share/tlinkauto/tesseract/tessdata` |
| Rootless | `var/jb/usr/share/tlinkauto/tesseract/tessdata` |
| RootHide | `usr/share/tlinkauto/tesseract/tessdata` (bootstrap package) |
| TrollStore | `Payload/StreamControl.app/tesseract/tessdata` |

Before packaging, both Makefiles stage and verify. Each Actions build verifies
the extracted model directory against the same exact inventory. The package has
no new installer copy to the mutable mobile data directory. Root uses
`TLinkJailbreakPath("/usr/share/tlinkauto")` as the trusted package anchor;
TrollStore uses the actual streamd executable's app directory.
For offline package checking:

```sh
node scripts/stage-tesseract-model-package.mjs --verify rootfull --root EXTRACTED_DEB_ROOT
node scripts/stage-tesseract-model-package.mjs --verify rootless --root EXTRACTED_DEB_ROOT
node scripts/stage-tesseract-model-package.mjs --verify roothide --root EXTRACTED_DEB_ROOT
node scripts/stage-tesseract-model-package.mjs --verify trollstore --root EXTRACTED_TIPA_ROOT
```

## SDK runtime contract

- `frame.ocr()`, `wait.text()` and explicitly requested OCR in
  `screen.describe()` select `eng`, `vie`, `eng+vie` or `vie+eng`.
  Other syntactically valid languages return `ocr_language_unsupported`;
  invalid language grammar is still invalid argument. No fallback to mutable
  custom language files, legacy OEM modes, Vision, download or another provider.
- Runtime resolves only the fixed package children `tesseract/tessdata`,
  opens them without following symlinks, checks non-writable-to-group/others,
  nonlinked regular model files, exact bytes and digests in bounded chunks,
  and revalidates identity before use. The trusted bootstrap/application anchor
  may require an OS alias resolution. Vendor engine ultimately opens validated
  paths, so this relies on the package ownership/trust boundary, not descriptor-
  pinned engine reads against an attacker who can rewrite the package itself.
- Root verifies requested model bytes before ROI copy on the existing serialized
  OCR owner. Strict engine initializer uses only the explicit directory,
  LSTM/OEM1, and compares loaded language set. Its bounded engine cache is keyed
  separately from legacy, by model commit/directory and configuration, with
  per-request package verification before cache use.
- TrollStore has a separate internal SDK OCR child mode, selected only from the
  owned SDK frame path. It uses the same verified package source, one explicit
  OEM1 engine initialization and exact loaded languages. Original transport,
  legacy child path, time/memory caps, process retirement and frame ownership
  are unchanged.
- `ocr_model_missing`, `ocr_model_corrupt`,
  `ocr_language_unsupported`, `ocr_engine_init_failed` are distinct nonretryable
  SDK results. A requested optional describe OCR can report unavailable with the
  precise code while preserving its partial geometry result. WaitText terminates
  on such failure rather than treating it as an unmatched text poll.
- Compiled capability still means the OCR interface/engine is bound; actual
  language readiness is checked at invocation. Package verification and
  source/fixture PASS do not prove live engine or physical-device OCR.

## Verification and remaining gates

Run `node scripts/check-tesseract-model-package.mjs`,
`node scripts/check-ocr-safety.mjs`,
`node scripts/check-trollstore-ocr-frame-safety.mjs`, and
`node scripts/check-js-sdk-runtime.mjs --require-native`.
The OCR gate includes an Apple Foundation adversarial model resolver fixture
(actual pinned model bytes, same-size corruption, missing, composite, symlink,
hardlink, writable and cancellation), apart from existing OCR engine doubles.
Run the official portable suite and actual Apple Q1/Q2 before installing a
candidate. Q3 still requires an approved real device test, including FrameOCR
and WaitText on Calculator/TestHost, language composite, cold/warm latency,
timeout and safe frame retirement. Do not report physical OCR PASS until that run.

## Apple Build #455 fixture follow-up

For commit 5639ba3a, Build #455 passed the package byte/inventory checks but
aborted in the Apple managed-tessdata fixture's combined assertion of
Status::Ready and equality to Foundation's symlink-resolved path. That assertion
did not reveal whether verification failed or just the string spelling. On macOS
a POSIX realpath can include a /private/var alias that Foundation normalizes
differently. This is the strongest candidate explanation; the old log did not
prove status Ready.

The fixture now separately checks Status, clearing of the output on rejection,
exact canonical bytes from POSIX realpath, and directory device/inode identity.
It independently checks copied regular single-link file mode, size and one-shot
SHA-256 against the same pinned inventory before native verification. It tests a
trusted outer anchor alias while preserving rejection of symlink children,
hardlinks, writable directory/file modes, same-size byte tampering, and
cancellation. On unexpected status it emits a fixed case/status and individual
file verifier status, never model contents or path details. The production
resolver and Root/TrollStore package/native OCR contracts remain unchanged.
Re-run strict Apple OCR fixtures before claiming the corrected candidate passes
macOS; actual packaged iPhone OCR remains separate.
