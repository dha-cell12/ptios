# TLinkauto JavaScriptCore Runtime

## Touch profiles

Touch APIs default to exact execution. Opt in per script with `device.setTouchProfile("natural-light")` for bounded coordinate offsets, eased swipes and small default-duration jitter. `device.setTouchProfile("exact")` restores exact calls; per-action `{touchProfile: "exact"}` bypasses the profile. See [Touch profile v1](touch-profile-v1.md) for options, frontend timing units, batch fallback, seeds and diagnostics.

## Runtime selection policy

JavaScriptCore scripts run in-process by default.

Helper runtime is opt-in and requires both:

- manifest requests helper execution with `runtimeLocation: "helper"` or `helperRuntimeEnabled: true`; and
- `/var/mobile/Library/TLinkauto/config.json` enables `javascript_helper_runtime_enabled`.

Supported runtimeLocation values:

- `"in-process"`: force in-process execution.
- `"helper"`: request helper execution. If config disables helper runtime, execution fails clearly.
- omitted/default: in-process.

Phase 5 does not make helper runtime the default. `javascript_helper_runtime_default` is reserved/report-only for now.

## Config

```json
{
  "javascript_helper_runtime_enabled": false,
  "javascript_helper_runtime_default": false,
  "javascript_helper_allow_admin_rpc": false
}
```

`javascript_helper_allow_admin_rpc` gates privileged helper-originated RPC. It is false by default.

## runtimeInfo

`device.runtimeInfo()` reports manifest metadata, helper requested/allowed/effective state, config path/error, helper daemon reachability, helper capabilities, and helper counters.

Capability flags include `nativeRPC`, `storageLocal`, `frameHandleRPC`, `imageHandleRPC`, `ocrRPC`, and `autoReleaseHandles`.

## Support matrix

| Feature | In-process runtime | Helper runtime |
| --- | --- | --- |
| Pure JavaScript / console / require / include | Yes | Yes |
| Native RPC through SpringBoard | Direct native bridge | Yes, via helper RPC bridge |
| Bundle-local storage APIs | Yes | Yes, helper-local and bundle-relative |
| Frame handle APIs | Yes | Yes, via session-owned RPC handles |
| Image handle APIs | Yes | Yes, via session-owned RPC handles |
| OCR APIs | Yes | Yes, via RPC wrappers |
| Admin/destructive APIs | Available to in-process scripts | Blocked by default; requires `javascript_helper_allow_admin_rpc` where allowed |

## Helper native RPC policy

Helper scripts can call safe RPC APIs through SpringBoard. Raw task execution is blocked from the helper production path. Privileged/admin RPC is blocked unless `javascript_helper_allow_admin_rpc` is true.

Blocked RPC returns `{ ok: false, error: "helper RPC method blocked by policy", reason: ... }`.

## Helper-local storage

Helper-local storage is bundle-relative and path-safe:

- `device.readText(path)`
- `device.writeText(path, text)`
- `device.readJSON(path)`
- `device.writeJSON(path, value)`
- `device.fileExists(path)`
- `device.deleteFile(path)`
- `device.openFile(path, mode)`

These APIs return normalized dictionaries. Successful reads include `text` or
`value`; successful writes include `bytes`; `fileExists` includes `exists` and
`directory`; delete includes `deleted`. Failures include `ok: false` and
`error`.

Paths must remain inside the current script bundle. Bundle metadata/source files are protected from modification.

### File handles

`device.openFile` is implemented by the same native core in the rootfull
in-process runtime, rootfull helper, and TrollStore streamd runtime. Supported modes are `r`, `rb`, `r+`, `w`,
`wb`, `w+`, `a`, `ab`, and `a+` (including the equivalent `rb+`, `wb+`, and
`ab+` spellings). A successful open returns a session-owned handle:

```js
const file = device.openFile('storage/example.txt', 'w+');
if (!file.ok) throw new Error(file.error);

file.write('first line\nsecond line\n');
file.seek('set', 0);
console.log(file.readLine().line);
console.log(file.read('*a').data);
file.flush();
file.close();
```

Handle methods are `read(request)`, `readLine()`, `readText(request)`,
`readBase64(request)`, `write(text)`, `writeBase64(data)`, `seek(whence, offset)`,
`tell()`, `flush()`, `isClosed()`, and `close()`. Each script may keep at most
32 handles open and each read/write operation is limited to 512 KiB. Unclosed
handles are closed after each script evaluation, including stop and exception paths.

All three `read` methods accept `*a`/`all` (the default for omitted/null input),
`*l`/`line`, or a byte count. They consume the same file bytes and share the
same limits, EOF/truncation flags and errors. A byte count is not a character
count; splitting a UTF-8 sequence can produce an undecodable text chunk.
Line reads consume the newline, omit it from the result and strip a trailing CR.

| Method | Successful payload fields | Encoding work |
| --- | --- | --- |
| `read(request)` / `readLine()` | `data`, `base64`, plus `line` for a line read | Both UTF-8 decoding and base64 encoding (existing behavior) |
| `readText(request)` | `data`, plus `line` for a line read; no `base64` | UTF-8 decoding only |
| `readBase64(request)` | `base64`; no `data` or `line` | Base64 encoding only |

Successful results also contain `ok`, `bytes`, `eof`, `truncated` and
`encoding`. Text uses `encoding: 'utf8'` on a successful decode; invalid UTF-8
keeps the existing `data: ''` / `encoding: 'binary'` behavior. Base64 reads use
`encoding: 'base64'` for every input, including an empty file. Choose base64
when the original bytes must be preserved. `readLine()` remains the complete
legacy result; use `readText('*l')` or `readBase64('*l')` to select one representation.

```js
const file = device.openFile('storage/example.txt', 'r');
if (!file.ok) throw new Error(file.error);
const line = file.readText('*l');
if (line.ok) console.log(line.line);
file.seek('set', 0);
const bytes = file.readBase64(4096);
if (bytes.ok) console.log(bytes.base64);
file.close();
```

These two explicit methods are shared by rootfull/roothide, the helper and
TrollStore. Existing scripts can keep using `read` unchanged; scripts that also
support older builds can check `typeof file.readText === 'function'` before use.

## Clipboard image API

JavaScript scripts can copy an on-device image file to the system clipboard and paste it into the current foreground app:

```js
const imagePath = "/var/mobile/Library/TLinkauto/clipboard-image-demo.png";

const shot = device.screenshotTo(imagePath);
if (!shot.ok) {
  throw new Error(shot.error || "screenshot failed");
}

const copied = device.setClipboardImage(imagePath);
if (!copied.ok) {
  throw new Error(copied.error || "setClipboardImage failed");
}

device.toast("Image copied. Open Notes/Messages and paste.", { type: 4, duration: 4 });
```

`device.setClipboardImage(path)` accepts an absolute file path on the iOS device. PNG, JPEG, GIF, and WebP are detected from file magic bytes, not from the file extension. GIF files are written to the pasteboard as original GIF data so animation is preserved in apps that support animated paste.

The native clipboard image payload is file-path based only. Do not send image base64 through `keyboardTask`; large payloads are intentionally out of scope for this API.

## Frame, image, and OCR RPC

Helper runtime supports frame/image/OCR wrappers:

- `captureFrame`, `releaseFrame`, `releaseAllFrames`
- `framePickColor`, `framePickColors`, `frameFindColor`, `frameIsColors`, `frameFindMultiColor`
- `openImage`, `captureImage`, `releaseImage`, `findImageInFrame`
- `ocrLanguages`, `ocrFrame`, `ocr`

Frame and image handles include owner metadata. Helper cleanup is session-scoped and does not globally release unrelated in-process handles.

## Helper client CLI

`tlinkauto-jsd` supports small client commands for test/diagnostics:

```sh
/usr/libexec/tlinkauto-jsd --client-handshake
/usr/libexec/tlinkauto-jsd --client-status
/usr/libexec/tlinkauto-jsd --client-run <scriptPath> <bundlePath> [manifestPath]
/usr/libexec/tlinkauto-jsd --client-stop <sessionId>
```

`--client-stop <sessionId>` sends `kTLinkJSHelperCmdStop` to the helper daemon, prints the JSON response, and exits `0` when the request succeeds or `2` on failure.

## Logs and observability

Helper logs are written under the bundle `_logs` directory:

- `_logs/<runId>-helper.log`
- `_logs/latest-helper.log`

Phase 5 appends a structured summary at the end of helper runs with state, exit reason, duration, RPC counts, blocked RPC counts, and storage operation counts.

Completed root-core/helper logs use best-effort retention of up to50 newest fitting marked run files and25MiB of logical file bytes per bundle/effective user. An oversized completed log can be retired; smaller older files can still fit. Logs become eligible only after their writes finish; `latest` and active logs remain separate. Earlier unmarked logs are not automatically migrated. Filesystem/ownership refusals and directories exceeding the4096-entry scan cap defer cleanup, so this is not a global disk-byte limit. Older run-history console paths can refer to retired logs; saved failure evidence remains separate. See [C03ay retention/logging policy](performance-audit/IMPLEMENTATION-C03AY.md).

Helper JavaScript console messages now retain at most4096 UTF16 units, with64-unit level/run metadata and surrogate-pair-safe prefixes. File lines are encoded once for run/latest and capped at16KiB; each file and the system sink handles its own faults without replaying a partial prefix. Oversized text uses a prefix without a suffix. Structured terminal summaries/status/error reporting retain their existing behavior and are outside this message policy.

Ordinary helper console file/system output runs asynchronously on a shared serial queue. At most64 records can be retained across all runs, including preparation and active output. Full queues drop new logs before formatting. Each run closes admission and drains published work before its terminal summary; late callbacks cannot append afterward. Ordinary completed bytes keep their formats, while intermediate output timing changes. If the asynchronous owner cannot be created, the bounded synchronous logger remains available. Terminal drain can still wait on filesystem/system logging.

`device.runtimeInfo().consoleLog` reports `mode: "async_bounded_batch_v1"` with per-run `accepted`, `dropped`, `truncated`, `writeFailures`, `systemFailures`, `pending` and `peakPending`. Accepted counts publication, not confirmed delivery; dropped includes refused/abandoned records, and pending includes preparing/consuming records. Construction fallback reports only `mode: "sync_bounded_fallback_v1"`. See [C03az helper queue policy](performance-audit/IMPLEMENTATION-C03AZ.md).

Root/helper console formatting now keeps only a4097-unit assembled prefix on the normal JSON/string path; native still retains4096 units with surrogate-pair-safe truncation. Every admitted argument conversion still runs, including later throws. Object/multi-argument/large-string calls can be refused before conversion when the logger is full or closed, so avoid relying on side effects in logging-only `toJSON`/`toString` methods. Argument expressions still execute before the call. Empty calls and one short string use the original single native submission. Individual object serialization and unusual overridden serializers can still allocate larger temporary values. See [C03ba producer policy](performance-audit/IMPLEMENTATION-C03BA.md).

Root console scheduling now rolls back failed publication and retires pending records if their queued job is discarded. A stale copied job cannot affect a later job/run. Finish drains published work before lifetime totals and retention; uncertain file writes are never replayed. Dropped counters include abandoned admitted logs, so accepted and dropped are not disjoint delivery totals. See [C03bb queue ownership](performance-audit/IMPLEMENTATION-C03BB.md).

## Safe demos

Safe demos intended for repeated validation:

- Helper Storage Demo
- Helper Frame Color Demo
- Helper OCR Demo
- Helper Full Safe Smoke Demo
- Clipboard Image Demo

## Phase 5 test matrix

1. config off + helper manifest -> fail clear.
2. config on + helper manifest -> helper run.
3. JavaScript exception -> helper finishes failed and cleanup runs.
4. timeout/user stop -> helper finishes cancelled/failed and cleanup runs.
5. duplicate native RPC request id -> cached replay, no duplicate side effect.
6. same request id with different payload -> collision error.
7. admin RPC while admin gate false -> blocked by policy.
8. admin RPC while admin gate true -> allowed.
9. repeated frame/image/OCR demos -> no growing handle leak.
10. daemon restart/poll failure during run -> SpringBoard fails cleanly.

## Native regression harness

The helper regression harness is built into `tlinkauto-jsd` so the iOS package does not depend on Python. S5e adds a separate explicit v2 read-only qualification entrance,
`--client-run-sdk-v2-regression [--repeat 1..20] [--json]`, for the current imported canonical five examples. See [S5e](js-sdk-v2-s5-helper-qualification.md). The existing legacy harness below remains unchanged:

```sh
/usr/libexec/tlinkauto-jsd --client-run-regression <safe|phase7|all|test-list> [--repeat N] [--json]
```

Run safe repeated regression:

```sh
/usr/libexec/tlinkauto-jsd --client-run-regression safe --repeat 20 --json
```

Run admin blocked regression while `javascript_helper_allow_admin_rpc` is false:

```sh
/usr/libexec/tlinkauto-jsd --client-run-regression admin-blocked --repeat 5 --json
```

Run failure-path regression:

```sh
/usr/libexec/tlinkauto-jsd --client-run-regression exception,timeout --repeat 3 --json
```

See `docs/helper-runtime-test-checklist.md` for the full device checklist, including the manual stop-mid-run flow using `--client-status` and `--client-stop <sessionId>`.

## Phase 7 default experiment

Phase 7 makes `javascript_helper_runtime_default` functional as a controlled experiment. The package default remains false and rollback is config-only.

Default experiment config for controlled deployments:

```json
{
  "javascript_helper_runtime_enabled": true,
  "javascript_helper_runtime_default": true,
  "javascript_helper_allow_admin_rpc": false
}
```

Rollback without reinstall:

```json
{
  "javascript_helper_runtime_default": false
}
```

Runtime selection matrix:

| Manifest/config | Result |
| --- | --- |
| `runtimeLocation: "helper"` + helper enabled false | Fail clear |
| `runtimeLocation: "helper"` + helper enabled true | Helper runtime |
| `runtimeLocation: "in-process"` | In-process runtime |
| omitted runtime + default false | In-process runtime |
| omitted runtime + default true + helper enabled true | Helper runtime |
| omitted runtime + default true + helper enabled false | In-process fallback |
| omitted runtime + default true + helper start/busy failure | In-process fallback with warning |
| explicit helper + helper start/busy failure | Fail clear, no fallback |

Use `runtimeLocation: "in-process"` for legacy scripts that depend on in-process-only behavior. Use `runtimeLocation: "helper"` for scripts that must fail rather than silently run in-process when helper is disabled. Omit `runtimeLocation` only for scripts that are safe under the default experiment.

`device.runtimeInfo()` reports Phase 7 fields: `helperExplicitRequested`, `helperDefaultRequested`, `helperDefaultFallback`, and `helperDefaultFallbackReason`.

Admin RPC remains disabled by default and raw task execution remains blocked from the helper production path.

The default experiment compatibility demo is:

```text
Helper Default Experiment Demo.tl
```

CLI note: `--client-run` invokes the helper daemon directly, so it validates helper compatibility and timing but does not exercise SpringBoard runtime selection. Test the actual default-selection path from the app/script player.

Run Phase 7 helper compatibility baseline:

```sh
/usr/libexec/tlinkauto-jsd --client-run-regression phase7 --repeat 20 --json
```

## Python runtime removal

The iOS package/runtime is JavaScriptCore-first. Python playback has been removed from the iOS runtime and package payload.

- `.py` entries and manifests with `runtime: "python"` fail immediately with a migration message.
- Existing user `.py` scripts are preserved on upgrade, but they are no longer runnable.
- New scripts created in the app use `main.js` plus `manifest.json`.
- The iOS package no longer includes `/usr/lib/python3.7`, `/bin/python3*`, bundled `.py` examples, or the old Python helper test harness.

Python-based PC/dev tooling may remain in the source tree as legacy tooling, but it is not part of the iOS runtime path.
