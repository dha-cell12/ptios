# SDK v2 implementation and qualification checkpoint

Design: [clean-break plan](PTIOS-JavaScript-SDK-v2-Rootfull-TrollStore-Clean-Break.md).
Contract/evidence: [SDK v2 contract](js-sdk-v2-contract.md).

| Tranche/gate | State at this checkpoint | Evidence |
|---|---|---|
| S0 | Implemented | Registry, complete 103/113/75 mapping, reasons, caller locations, independent consumer/permission retain list. |
| S1 components | Source implemented; Apple execution pending | Strict native bundle admission, shared bootstrap/console/module factory, fresh caches, monotonic millisecond sleep and native argument revalidation. |
| S1 runner integration | Staged v2 routes wired; full exit pending | Root core, helper worker and TrollStore loop invoke the same bootstrap for v2. Runtime/module/sleep only; v1 paths remain for unmigrated callers. |
| S1 project creation | Source implemented | Both UIs use one v2 template and entry truth. Existing compatibility imports remain explicitly v1; common `Runtime.tl` example added. |
| S2a touch components | Source implemented; native execution pending; production gated | Typed ES5 methods, native decoder and local planner/executor with owner/lease cleanup; no production touch driver. |
| S2b input admission | Source wired; native execution pending; physical providers gated | One process broker covers both numeric injectors and the diagnostic digitizer path; owner/lease driver and current-source contention fixtures added. |
| S2 exit | Outstanding | Dispatch-aware Root/TrollStore providers, legacy failure review, one-RPC helper adapter, app/device providers and actual broker/runner/device evidence still required. |
| S3 | Outstanding | Opaque native-backed frame/image/file objects and descriptor-bounded storage adapters still required. |
| S4 | Outstanding | Runtime capability snapshots/preflight and proven Rich subset still required. |
| S5 | Outstanding | Common packaged v2 example suite and complete regression still required. |
| Q0 components | PASS on Windows/Node | Contract, arguments, actual ES5 module/bootstrap code, same on-disk example across three simulated identities, exact inverse/source-wiring gates. |
| Native C++ touch/broker/injector fixtures | NOT RUN locally | The required native compiler is absent; strict Clang/ASan/UBSan execution is wired into runtime/touch safety gates. |
| Q1 components | NOT RUN locally | Requires macOS Foundation/JavaScriptCore and Clang; CI is wired, not dispatched. Includes touch decoder/exception/terminal fixtures with a fake broker. |
| Q1 actual three runners | NOT RUN | Production v2 branches are source-wired, but full actual runner execution has not run on Apple. |
| Q2 Root/helper and TrollStore observe/enforced packages | NOT RUN | No exact-candidate Apple builds or artifacts produced. |
| Q3 iPhone ground truth/performance/resource matrix | NOT RUN | No device actions taken. |

The baseline inventories 121 pre-existing checkers. This batch verifies their
presence and the selected unchanged native/protocol source boundaries, not
that all 121 regressions have run. No native parity, hard-stop, owned-leak,
device performance or release readiness claim follows from Node tests.

The [S2a component checkpoint](js-sdk-v2-s2-touch-components.md) records the
native driver contract and why physical admission stays closed. All five touch
methods are present but have no production backend or authorization; required
touch capabilities fail before module evaluation. The runtime still needs a
qualified owned provider before touch can be enabled. The [S2b checkpoint](js-sdk-v2-s2-input-broker.md)
adds process-wide arbitration at primary/diagnostic input entry points; native
execution and dispatch-aware platform callbacks remain outstanding.

Additional existing gates executed successfully at this checkpoint:
`check-smart-wait-v1.mjs`, `check-ui-tree-v1.mjs`,
`check-rootfull-license-phase0.mjs` through `check-rootfull-license-phase6.mjs`, `check-ocr-p0-baseline.mjs` and
`check-zoom-p0-baseline.mjs`, `check-zoom-p1-multitouch.mjs`, plus `check-rootless-build.mjs`,
`check-roothide-build.mjs` and `check-run-history-v1.mjs`. These are source/Node
and controlled artifact-fixture gates; they do not qualify Apple/device
behavior. `git diff --check` is also clean.

`check-raw-playback-safety.mjs` was attempted: source assertions completed,
then compilation was blocked by `spawnSync cl ENOENT` on this Windows host.
The native RAW regression is **BLOCKED before execution; no PASS** here. Its Apple player fixture
now links the current SDK components so v2 additions do not bypass compilation.

`check-touch-profile-safety.mjs` also passed its JS/source assertions, then
stopped at `spawnSync cl ENOENT`. Its native execution is **BLOCKED; no PASS**.
The S2b run of `check-touch-safety.mjs` passed current-source assertions and
historical inverses, then stopped at the same missing compiler before either
current injector fixture executed. It is **BLOCKED; no native PASS**.

The native component fixture covers schema/version/permission-key refusal,
entry/plist agreement, strict UTF-8/JSON, duplicate decoded keys, bounded reads,
symlink/non-regular/FIFO rejection, descriptor walking under a trusted root,
pinned entry source, native preflight and a real shared SDK/console/JSON/Unicode/
sleep matrix for Root-native, Root-helper and TrollStore context identities.
It is a component test, not a substitute for three full iOS runner passes.
Both macOS validate jobs invoke it with `--require-apple`; Windows's default
command prints Q1 SKIP, and the explicit flag fails rather than accepting SKIP.

V2 preflight now precedes entry/module execution; Root's unsupported automatic
foreground switch is refused in this runtime-only stage. Each actual runner
admits/pins the bundle in a native scripts-root scope. Helper manifest/entry
disagreement fails, no v2 task tunnel is installed, and lost-start-ACK fallback
policy stays unchanged. Root/TS release the pinned descriptor before terminal
publication; helper owns it through its worker. Native protocol/license/admin
boundary hashes and all 103/113/75 legacy method mappings remain unchanged.

The recorder's native-generated v1 script and existing v1 examples are retained
on their existing runner paths until migration. Unversioned/plain legacy JS is
still a staged boundary, so strict v2 admission is not a claim that every
JavaScript loader is already a v2-only clean-break loader. S5 must retire those
paths with caller evidence; RAW/controller/native task contracts remain separate.

Remaining: Apple full runner/build gates; S2 broker qualification/physical providers and direct effects; S3
opaque owned resources/storage; S4 proven Rich providers; S5 example/replay
migration and common packaging. Follow the full Q1–Q3 matrix with the same
bundle bytes/hash and actual TestHost ground truth on authorized lab devices.
