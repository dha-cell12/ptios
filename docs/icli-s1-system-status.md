# S1 — Device/System Status: contract và handoff

25/12/2026. **IMPLEMENTED_UNREVIEWED — Apple/build/device outstanding.** Người dùng giao tiếp tục sau D1. Base `57c8356c30b4d19ee3be065d2279961bd26c2d83` trên `codex/consolidate-legacy-implementations`, working tree ban đầu sạch. D1 đã nằm trong base; commit không thay thế review hoặc qualification. Tại handoff: **16 tracked unstaged, 11 untracked, staged rỗng, HEAD không đổi**. Candidate S1 là working tree, chưa commit/push, không chạy lại CI và không thao tác iPhone. Dừng tại S1 để review, chưa triển khai L1.

## API và discovery

```javascript
const reply = device.systemStatus();
if (reply.ok) {
  const status = reply.systemStatus; // schema: system_status_v1, version: 1
  console.log(status.memory.physicalBytes.value); // decimal string, unit: byte
}
```

No-argument API trên Root **in-process** và TrollStore. `runtimeInfo()` có `systemStatusAPI` và `systemStatusSchema`. Helper RPC không được mở allowlist: capability false trên helper, unsupported giữ hành vi runtime hiện hữu. Raw transport additive dùng **task25**, body chính xác **`status_v1`**, trả `0;;<base64 JSON>\r\n`. Không thêm task ID. Numeric device info selectors và `device.info()` giữ nguyên. Không nhận path, shell hoặc option mở rộng.

Top-level `ok` là transport/serialization thành công, không phải mọi dữ liệu đã xác minh. Observation luôn `status:partial`, `atomic:false`, `cache:none`, có `startedMonoMs`/`completedMonoMs` cho cửa sổ **thu thập** trên steady clock process, không UTC/boot ID hoặc bảo đảm freshness lúc client nhận. Mỗi field có status/value/unit/source/supported/verified/reliability; storage và runtime dùng nhóm status riêng. `verified` chỉ nói nguồn native hiện tại trả một giá trị hợp lệ hoặc handler đang thực thi; **không** phải device qualification/đo độc lập, hardware attestation hay service health check.

| Dữ liệu | Nguồn và ngữ nghĩa |
|---|---|
| osVersion | `NSProcessInfo.operatingSystemVersion`, numeric tuple có kiểm miền. |
| hardwareMachine | `uname.machine`, model code ASCII tối đa 64 byte. Không phải tên thiết bị người dùng hoặc serial. |
| cpu.logicalCount / activeCount | `NSProcessInfo` logical/active counts, 1…65536 và active≤total. Không phải CPU load. |
| memory.physicalBytes | Physical RAM từ NSProcessInfo. **Không** phải free/available RAM hoặc RSS. `memory.availableBytes` unsupported/null vì chưa có provider đủ tin cậy. |
| storage | `statfs("/var")`, fixed data volume: total=f_blocks×f_bsize, free=f_bfree×f_bsize, available=f_bavail×f_bsize. Có checked multiplication và available≤free≤total. Không nhận path/listing. `full` khi available=0; `low` khi available≤floor(total/20), còn lại normal. Đây là ngưỡng API 5%, không phải OS storage-pressure signal; APFS/purgeable space có thể khác UI Settings. |
| uptime | `NSProcessInfo.systemUptime`, **second**, finite/nonnegative có trần; không tính lại từ wall clock. Invalid -> unavailable/null. |
| battery | Đọc UIDevice trên main nếu có selector. **Không bật monitoring**: khi đang disabled, level/charging unknown/null. Giá trị -1 hoặc state Unknown cũng unknown; invalid/nonfinite unavailable. Level 0 là 0% hợp lệ khi monitoring đã bật; state Full được coi có trạng thái sạc, không khẳng định có dòng điện đang vào pin. |
| lowPowerMode | Getter `NSProcessInfo.isLowPowerModeEnabled` khi respondsToSelector; unsupported nếu không có, unavailable nếu getter throw. Không setter. |
| runtime | Role do adapter native khai báo: `springboard_bridge` hoặc `streamd`; source native_adapter_target, reliability declared. Runtime không nhận diện được -> unknown/unverified. Không suy runtime từ model/OS. |
| softwareVersion / services[].version | unknown/null, source ptios_version_not_embedded. Không dùng mainBundle SpringBoard version làm phiên bản ptios. |
| services | Danh sách cố định springboard_bridge/streamd/tlinkautod/tlinkauto-jsd. Handler hiện tại running, source executing_native_handler, observedMonoMs hiện tại. Các peer **unknown**, source not_observed, timestamp null, peerProbeSupported=false. Không dựa vào helper busy lane để khẳng định service running/stopped. |

Các byte counts đều là **chuỗi thập phân uint64** (`byteEncoding:uint64_decimal_string`), kể cả 0, tránh làm mất chính xác trên JavaScript Number. Field không có giá trị dùng JSON null. Nguồn unsupported/unknown/unavailable phân biệt rõ; không thay null bằng 0.

**Service missing/stale:** S1 không có nguồn supervisor cache/health observation chỉ đọc đủ tin cậy. Vì vậy không phát hiện hoặc phân biệt an toàn missing với stale/unobserved, không refresh dữ liệu cũ thành running. Tất cả peer giữ unknown với capability false; version cũng unknown. Đây là giới hạn acceptance còn mở cho reviewer/device/M1, không có mock được tính là phát hiện service thực. Không probe helper/network, gọi ensure/restart/install hay tạo collector. Mọi request lấy observation mới, không có cached success.

## Safety và production routing

- Bốn observation đang chạy/đợi trong mỗi process, vượt trả status_busy; RAII giải phóng admission cả C++/ObjC exception. Không mở queue mới hoặc giữ frame/image payload.
- Task-local deadline tối đa 2 giây **và** native parent deadline/cancellation/output sink hiện tại. Dùng shared-parent constructor, không tạo sink thành công tách khỏi caller. Child không reset timeout parent. Native serializer hiện hữu có stop/output checks; JSON S1≤8192 byte, wire≤10929 byte, parent có thể từ chối sớm hơn. Fixed keys/counts và bounded model code giữ response nhỏ; không tuyên bố đây là hard cap mọi Foundation/provider allocation hoặc RSS.
- Root typed request đi qua existing bounded raw task dispatcher và task25 license/native parent gate. Không sửa task allowlist, pairing, entitlement, deployment target, legacy metrics hoặc các subtask cũ.
- TrollStore typed/raw script routes latch **caller session/run/generation** qua existing owned task scope. S1 đi trực tiếp vào native dispatch để không recursion; kiểm stop trước/sau thu thập, encode và trước final handoff. Không suy owner từ global active session, không allocate image. Raw TCP vẫn theo policy native hiện hữu, không tự có script identity.
- Battery getters main-thread dùng existing native dispatch forwarding; queue residence dùng cùng parent budget. Đồng bộ vẫn phải đợi noncooperative work trước nó: không hứa hard preemption statfs/Foundation/GCD hoặc 2 giây wall-clock tuyệt đối.
- Errors gồm status_busy/status_timeout/status_cancelled/status_response_too_large/status_clock_invalid/status_failed/status_invalid_response; existing license/native/session errors (kể cả frame_cancelled do owner scope) giữ machine code. Không trả partial JSON prefix hoặc late success sau observed stop.
- Không lấy IDFV/serial/UDID/IMEI/account/hostName/userName/device name; không log raw system data. Không thêm permission, shell, process enumeration, setter battery/Low Power hoặc service control.

## File và lý do

| Nhóm | File |
|---|---|
| Shared policy/provider/codec | `shared/TLinkSystemStatus.h`, `TLinkSystemStatusNative.h`: checked metrics, admission, read-only native sources, status/schema/bounded transport. |
| Root binding/current task25 | `pccontrol/Task.xm`, `pccontrol/TLinkautoJSRuntime.mm`, `pccontrol/jsruntime/TLinkInProcessNativeBridge.mm`, `TLinkJSNativeRequest.h/.mm`, `TLinkautoDeviceBridge.h`. |
| TrollStore binding/current task25/owner | `stream-app/streamd/POCSocketServer.mm`, `TLinkFrameStore.inc`: exact command, JS export/discovery, caller scope/final stop. |
| Current-source tests | `scripts/check-system-status-safety.mjs`, `test/system-status-safety-test.cpp`, `system-status-runtime-test.mm`, `system-status-troll-runtime-fixture.inc`. Existing TrollStore frame runner/harness extracts and compiles **current** S1 task branch; VPN helper scope probe supplies the additional predicate. |
| Historical guards | New exact reverse layer `scripts/lib/system-status-baseline.mjs` + `system-status-specs.json` for eight modified production files on base57c8356c. D1 loader hooks this layer before predecessors. Full current-source hash before reversal, full predecessor hash after; unrelated mutations rejected. **Không sửa predecessor specs/hashes/oracles**. Đây là historical guard, không thay current Apple runtime fixture bằng old source. |
| Qualification/docs/CI | `test-host/SystemStatus.js`, `test/testhost-system-status-test.mjs`, README, tracker/handoff; hai workflows thêm checker command. Không dispatch workflow. |

## Validation và giới hạn nghiệm thu

Host Windows x64/PowerShell, MSVC 19.29, Node 20.20.2. Dùng vcvars64.bat, CXX=cl và NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main` để tránh OneDrive lstat restriction.

- `& "$env:TEMP/ptios-s1-check.cmd"`: Q0 S1 PASS — `node scripts/check-system-status-safety.mjs`: 100k checked disk cases, full/low/overflow, uptime NaN/Inf/negative, CPU range, unknown/disabled/invalid battery, runtime unknown, bốn admission và 80k concurrent attempts, zero final admission. TestHost JS companion PASS boundary/fabricated freshness/privacy/precision faults. Eight exact reverse layers + mutation rejection và current source checks PASS.
- `& "$env:TEMP/ptios-s1-final-check.cmd"`: PASS JS syntax (bảy file), macro/assert preprocess bốn native files (không Apple compilation) và S1 `CL=/O2`.
- `& "$env:TEMP/ptios-a1-all.cmd"`: 97 workflow-discovered local checkers; full run 96 process PASS, riêng image-storage đã PASS toàn assertion rồi lỗi Windows unlink EPERM khi xóa .exe tạm. `& "$env:TEMP/ptios-s1-image-retry.cmd"` chạy lại riêng image-storage PASS. Kết quả gộp **97/97**; không gọi là một full run không retry. Log full run `%TEMP%/ptios-a1-all.log`. `& "$env:TEMP/ptios-s1-last.cmd"` PASS probe routing bổ sung cho S1 và macro fixture final sau sweep.
- `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep, 165 file existence). Workflow chỉ thêm một node command vào run block hiện hữu; không có YAML parser, không tuyên bố YAML parse hoặc workflow execution.
- `git diff --check` và whitespace/EOF của toàn bộ untracked PASS. `python %TEMP%/ptios-s1-worktree.py` xác nhận counts/HEAD/branch/staged rỗng và predecessor specs không đổi.
- **Q1 Apple NOT RUN:** checker nối standalone Foundation test dùng actual shared provider + streaming serializer, extracted current Root task25 S1 branch; UIDevice getter double kiểm never-set/disabled/0%/Full/throw. Injected metrics kiểm uint64 max/disk low/full/invalid uptime/unknown runtime/unknown service, parent cancel/deadline/output/final actor stop/admission/exception/TLS unwind. Existing TrollStore harness compile current TaskResult/session entry/status branch + owner scope, final-response stop/closed-run/parent deadline/response faults/no image charges. Các assertion này chưa được thực thi trên Apple host; native source preprocess không thay compile/runtime evidence.
- **Q2 build/package NOT RUN:** Rootfull/rootless/roothide/TrollStore observe/enforced chưa có bằng chứng cho S1 working tree. Không rerun CI, không gán build PASS trước đó cho candidate này.
- **Q3 OUTSTANDING:** companion opt-in chỉ lưu PARTIAL/device_verified=false/qualification_complete=false. Không chạy device, không đo RSS/latency/soak hay chứng minh OS battery/volume behavior thực. Cần đối chiếu nguồn độc lập trên runtime/OS/SHA cụ thể và xác minh không thay monitoring/settings. Peers missing/stale/version probing còn unsupported như trên.

### Sửa lỗi machine code từ TrollStore TaskResult — 2026-12-25

Log Apple người dùng cung cấp đã qua A0/G1/D1 adapter nhưng dừng ở assertion
`frame_cancelled` trong `trollSystemStatusCases`. Source tại HEAD
`f60ed87eff32a1c0f850273c7d88d7e36ffa1846` cho thấy shared TaskResult cũ lấy
substring index 3 cho cả prefix `0;;` và `-1;;`: wire `-1;;frame_cancelled`
trở thành `error: ";frame_cancelled"`. S1 decoder trước đó ưu tiên error có
sẵn, nên không dùng fallback tách wire để trả machine code đúng.

Candidate sửa riêng `TLinkSystemStatusDecode`: với bounded raw failure có
prefix `-1;;`, chỉ chuẩn hóa khi error khớp chính xác substring index 3 của
wire đã trim newline. Bỏ delimiter dư ở typed `systemStatus().error`; giữ
nguyên raw/payload/code, không mutate input, không đổi shared TaskResult,
frame ownership/cancellation, legacy JS/raw APIs hoặc frozen hash/oracle.
Explicit error khác wire và error thiếu raw vẫn giữ nguyên. Mã rỗng sau
chuẩn hóa trả `status_failed`.

Fixture standalone bổ sung regression cho lỗi thực, newline, response-failure
codes, preservation và explicit/mismatched/missing-wire errors. Fixture
TrollStore vẫn giữ assertion `frame_cancelled`, đồng thời kiểm raw TaskResult
thực còn `;frame_cancelled` và không bị decoder mutate. Các regression này
được nối vào Apple runtime fixture hiện có, **chưa chạy trên host Windows**.

Local Windows/MSVC thường PASS qua
`& "$env:TEMP/ptios-status-build-fix.cmd"`:

- `node --check scripts/check-system-status-safety.mjs`
- `node scripts/check-system-status-safety.mjs` — Q0 core, companion và guards.
- `node scripts/check-trollstore-frame-safety.mjs` — frame/A0 portable và guards.

`& "$env:TEMP/ptios-status-fix-preprocess.cmd"` kiểm macro/assert ba file
native/fixture thay đổi PASS; đây không phải Objective-C++ compilation.
`git diff --check` PASS. Apple runtime/build vẫn cần xác nhận trên candidate;
không rerun CI, commit/push hoặc thao tác thiết bị trong lần sửa này.

Đề nghị reviewer kiểm toàn bộ tracked/untracked diff, native provider privacy/byte units, bounded output và session/final stop; chạy Apple fixtures/build đúng candidate. Không tự đánh dấu VERIFIED hoặc chuyển L1.

## SDK v2 manual observation companion (S5f)

A separately prepared v2 SystemStatus project now observes the typed v2 native payload and creates a versioned PARTIAL/FAIL report using create-exclusive managed storage. The historical v1 script and qualification remain intact; no independent device comparison or production promotion is claimed. See [S5f](js-sdk-v2-s5-testhost-observations.md).
