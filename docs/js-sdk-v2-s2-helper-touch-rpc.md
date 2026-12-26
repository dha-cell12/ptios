# SDK v2 S2d: one typed touch RPC to the Root owner

Source-level continuation from c92f9b89142f7867487d66703a424d312c8f2c18.
This completes the helper transport tranche, not all of S2 or an Apple/device
release gate.

## Boundary

- Root stays the only native input owner. Helper never gets access to a native
  endpoint or a per-frame/generic task/RPC tunnel. Two reserved internal method
  names are eligible only for a validated v2 run and existing owner transport
  (`sdkV2.touch.capabilities`, `sdkV2.touch`).
- Root validates the existing helper/session/request replay reservation, run ID,
  current helper-enable config and the existing native script/automation policy.
  The exact read-only capability snapshot alone is allowed in starting; effects
  require running and matching owner/run. Standalone helper CLI without an
  owner broker does not negotiate input; runtime-only bundles remain usable,
  required touch fails before modules.
- Existing Root/TrollStore/native controller/legacy methods and admin allowlist
  are unchanged. Recovery never retries a possibly started effect. All existing
  helper policy and boundary hashes remain; historical checks invert only the
  complete reviewed source deltas.
- A single typed operation or complete batch is published once with an absolute
  5,000ms shared continuous-clock window and 250ms reserve for response. Both
  sides reject work that cannot fit before input. Registry ceilings do not
  extend the transport or caller deadline. No legacy per-frame or fallback path.
- The Root owner revalidates operation schema and expected geometry, then runs
  exactly the validated plan through the same exclusive native broker. A
  metadata-only peer monitor rechecks session, request, stop/config and deadline
  independently of frame count. Owned cleanup remains exact; no global UP.
- A missing or invalid effect result is outcome_uncertain (non-retryable);
  a known rejection carries no false completion. Reply validation checks plan
  frame/completion bounds, exact success counts, typed flags and no physical
  completion claim.

## Evidence and qualification

- Source/Node contract, module, bootstrap, historical inverse and helper one-RPC
  checks PASS on Windows. The 61 registry entries and 103/113/75 existing
  binding inventories stay unchanged.
- Real Windows Visual Studio 2019 BuildTools x64 C++ tests PASS via
  `node scripts/check-js-sdk-runtime.mjs --require-native`: touch core,
  broker, endpoint, deadline/uncertainty/peer monitor. The existing helper
  identity and change-wait checker entrypoints also PASS their C++ portable
  cases. No Foundation/JavaScriptCore or physical result is claimed from MSVC.
- The Apple strict runtime fixture includes remote snapshot and one-batch
  execution with controlled numeric fake endpoint, oversized batch refusal,
  lost/invalid reply, owner mismatch, stale geometry, unsupported operation,
  expiry and post-close rejection. Helper slot identity/lifecycle/Root wait-loop
  extraction fixtures compile current code in the Apple gate; they were not
  run locally. Actual Root helper, iOS builds and TestHost remain NOT RUN.
- The diagnostic batch recognizes only the explicitly reviewed SDK
  `--require-apple` command. Its manifest now reports 110 independent
  checkers, no unsupported declarations. Auto collection runs on failure of
  either SDK validation or the existing Sanity step without weakening either
  gate, changing triggers or disabling the opt-out.

## Next

S2 still requires typed app/device providers and full actual three-runner
Apple/native, package and physical input/contention evidence. S3 owned
frame/image/file/storage resources, S4 capability/Rich and S5 example, recorder,
package and clean-break retirement remain outstanding.

## Full Windows regression on the completed source tree

The declared workflow manifest was executed locally with VS 2019 x64 initialized:
110 independent checker entrypoints plus the diagnostic runner unit test.
First pass: 109/111 successful exits in 408s; two failed checks were historical
comparison integration, not native effects. Both were corrected without changing
protected hashes or loosening their tests, then executed again successfully:

- `check-clipboard-metadata-safety.mjs`: preserve the C1b historical inverse
  rejection label through the new exact S2d inverse.
- `check-project-diagnostics-safety.mjs`: use the existing exact S1 adoption
  inverse for the predecessor UI hash and independently assert that the actual
  M1b diagnostic UI block remains identical. No M1b production UI or permission
  changed.

Final result: all 110 local checker entrypoints and the diagnostic unit test
passed across the full pass and these two targeted reruns. The complete suite
was not rerun a second time. The current Root/TrollStore injector fixtures also
passed local C++ execution through `check-touch-safety.mjs`. Apple-only portions,
including Foundation, JavaScriptCore, UIKit, package and device evidence, were
not run on Windows. M1b's POSIX filesystem fixture was likewise not run here.
