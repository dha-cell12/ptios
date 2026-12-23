# C02c5 — Demand-driven helper policy and owned config reloads

Date: 2026-11-18 (Asia/Bangkok). Baseline: `a547296f`; the user reported C03bf built successfully and requested larger batches. Scope: P1-40, rootfull/rootless/roothide JavaScript helper RPC policy, config reload storage and descriptor cleanup. Production TrollStore keeps its preceding runtime; TouchPOC is excluded.

## Runtime changes

Every new helper native RPC previously read the config snapshot before evaluating method policy. Even a metadata-cache hit took the config mutex and performed a synchronous stat. The policy only consumes `allowAdminRPC` for administrative methods; ordinary tap/color/gesture and other allowlisted methods ignore that flag.

Pass a synchronous config provider into the existing policy. Preserve method validation, allowlist and argument-sensitive admin classification. Missing/invalid/nonallowlisted methods and ordinary methods do not evaluate the provider. An administrative method evaluates it exactly once, after classification, and uses the freshly checked snapshot. An unavailable provider denies admin access. Existing missing-method, allowlist, admin-disabled and success dictionaries retain their fields and values.

The invocation remains inside the replay owner's execute callback and between the existing stop checks. Replay hits, collisions and unavailable decisions retain their preceding behavior. Runtime selection, helper enable/default aliases, runtimeInfo, task/license authority, native execution, result/reconnect ownership and counters keep their preceding source. There is no persistent admin permission, metadata TTL, asynchronous invalidation or new stop-on-disable rule for already running sessions.

Update the existing runtime-wait fixture's controlled policy stub to the provider signature and guard that dependency on every host. Its cancellation stage remains controlled; the helper-config fixture compares the actual policy. Existing helper-wait/replay checks remain enabled, with a focused passing Windows rerun after the dependency update.

For N ordinary and K administrative new RPCs, policy config lookups change from N+K to K. Runtime selection, runtimeInfo and other callers still perform their own reads. Each actual config lookup retains the complete metadata identity checks and serialized cache; hits still stat, and reloads still perform synchronous IO/parsing. This removes policy-side metadata work for ordinary RPCs, not all blocking work in the helper path.

Bundle reload storage with that admission change. The preceding loop read into a 4096-byte stack array and appended each chunk to NSMutableData. The shared bounded raw-read owner now supplies the actual read destination. Preserve the same request sizes, short-read/EOF sequence, cumulative 32-EINTR allowance, one-MiB ceiling plus detection byte, final descriptor/path identity checks and explicit close before parsing/publication. Reject over-return, growth beyond the cap, allocation/publication failure and changed files without preserving an old admin grant.

Seal only the produced prefix after successful reads, identity checks and close. A no-copy NSData initializer captures a shared owner by value; neither uninitialized capacity nor a borrowed stack pointer reaches the parser. The normalized cache still retains only its immutable flag/error dictionary. Raw capacity grows geometrically, at most 1 MiB+1; requesting the EOF probe can grow capacity even when no more bytes arrive. Reallocation may copy earlier bytes, and Foundation may make internal copies. No total allocation/RSS or device latency reduction is claimed.

The config descriptor clears ownership before calling close. Its destructor catches Objective-C/C++ cleanup exceptions so an injected after-close error cannot terminate the process during an earlier read failure or trigger a second close. Explicit close failures still deny the candidate and permit later recovery. Real POSIX close does not throw; an artificial closer that throws before retiring its descriptor cannot be safely retried because its effect is unknown. Tests use closers that retire before throwing.

## Compatibility and verification

Keep the complete preceding config header and all preceding policy functions as native oracles. A strict adapter reverses only the provider/call-site, raw-reader/factory and cleanup additions and compares complete source hashes. Feed the original runtime into the existing FileHandle/storage baseline chain; retain every old hash and build/link target. No Makefile or CI job is added. Both existing workflows already execute the expanded helper-config runner.

Portable tests pass 100000 preceding/current read comparisons with exact bytes, read-request sequences, EOF, short reads, cumulative EINTR refusal, over-return and provider exceptions. Poisoned moving allocators cover allocation refusal/unwind, zero/4-KiB/one-MiB/max+1 boundaries, SIZE_MAX rejection and zero final live blocks. Existing 100000 config identity tests and 80000 serialized publication lifecycles remain enabled.

The macOS Foundation/ARC/ASan/UBSan suite adds the full allowlist, invalid methods and connectivity getter/setter shapes against the preceding policy. It checks zero config-provider calls on ordinary/invalid requests, one per administrative request, 1000 ordinary requests without config IO, admin enable/deny/delete/recovery and provider exceptions. Runtime method/argument objects and config normalization remain real Foundation values.

The same suite adds 128 complete prior/current config-loader replies, read-request and counter comparisons; owner-backed NSData across normal caller-pool/cache destruction; poisoned allocations; nil/wrong-length/NS/C++ data-factory failures; allocator failure; and explicit/unwind after-close errors with recovery and no duplicate close. Ownership assertions allow Foundation to copy rather than requiring a particular private NSData representation. Existing real-file metadata/ctime/replacement/permission/missing/malformed/FIFO/max-size/race tests, 10000 cache hits and 8000 concurrent reads remain intact.

Windows source/portable totals are recorded in `STATE.md`. Actual Apple compilation/Foundation execution, device helper/runtime behavior and stat/lock/IO/allocation/latency measurements remain CI/device qualification work. C02/P1-40 remains partial because administrative and other config callers still perform synchronous metadata validation and reloads.
