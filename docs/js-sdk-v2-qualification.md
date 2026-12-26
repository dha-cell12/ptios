# SDK v2 implementation and qualification checkpoint

Design: [clean-break plan](PTIOS-JavaScript-SDK-v2-Rootfull-TrollStore-Clean-Break.md).
Contract/evidence: [SDK v2 contract](js-sdk-v2-contract.md).

| Tranche/gate | State at this checkpoint | Evidence |
|---|---|---|
| S0 | Implemented | Registry, complete 103/113/75 mapping, reasons, caller locations, independent consumer/permission retain list. |
| S1 components | Prepared; not activated | Strict native bundle component, shared ES5 module factory, fresh caches, argument preparation, deterministic embedded source. |
| S1 runner integration | Outstanding | Root in-process, helper and TrollStore still use current production runners. |
| S2 | Outstanding | Typed direct TrollStore calls, result adapters and native admission still required. |
| S3 | Outstanding | Opaque native-backed frame/image/file objects and descriptor-bounded storage adapters still required. |
| S4 | Outstanding | Runtime capability snapshots/preflight and proven Rich subset still required. |
| S5 | Outstanding | Common packaged v2 example suite and complete regression still required. |
| Q0 components | PASS on Windows/Node | `check-js-sdk-contract.mjs`, `check-js-sdk-runtime.mjs`. |
| Q1 components | NOT RUN locally | Requires macOS Foundation/JavaScriptCore and Clang; CI is wired, not dispatched. |
| Q1 actual three runners | NOT RUN | No actual runner cutover/qualification yet. |
| Q2 Root/helper and TrollStore observe/enforced packages | NOT RUN | No exact-candidate Apple builds or artifacts produced. |
| Q3 iPhone ground truth/performance/resource matrix | NOT RUN | No device actions taken. |

The baseline inventories 121 pre-existing checkers. This batch verifies their
presence and the selected unchanged native/protocol source boundaries, not
that all 121 regressions have run. No native parity, hard-stop, owned-leak,
device performance or release readiness claim follows from Node tests.

Additional existing gates executed successfully at this checkpoint:
`check-smart-wait-v1.mjs`, `check-ui-tree-v1.mjs`,
`check-rootfull-license-phase0.mjs`, `check-ocr-p0-baseline.mjs` and
`check-zoom-p0-baseline.mjs`. These are the existing source/Node contract gates;
they do not qualify Apple/device behavior. `git diff --check` is also clean.

The native component fixture covers schema/version/permission-key refusal,
entry/plist agreement, strict UTF-8/JSON, duplicate decoded keys, bounded reads,
symlink/non-regular/FIFO rejection, pinned entry source and a real JSCore
JS/JSON/Unicode module load. It is a component test, not a mock standing in for
three production adapter passes. It runs automatically inside the two existing
macOS validate jobs after checkout; Windows prints a separate Q1 SKIP.

Before the runner cutover, resolve the recorder's native-generated v1 script,
ensure preflight precedes Root foreground switching, and authorize/pin the
bundle root in each caller. Keep every native task/transport/license/admin
gate intact. Follow the full design's Q1–Q3 matrix after S1–S5; use the same
bundle artifact/hash and actual TestHost ground truth on authorized lab devices.
