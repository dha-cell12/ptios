# D1 — Screen Describe: contract và handoff

25/12/2026. **IMPLEMENTED_UNREVIEWED — Apple fixture/build và Q3 outstanding.** Tiếp tục theo giao việc người dùng sau G1. Base `9be562841cb397ba152a51d3d6e04f7d80bfc06a` trên `codex/consolidate-legacy-implementations`, working tree ban đầu sạch; không coi commit này là bằng chứng review/build/device PASS. Tại handoff: 22 tracked unstaged, 15 untracked, staged rỗng và HEAD không đổi. Candidate là working tree, không commit/push/rerun CI hoặc thực thi trên thiết bị; chưa chuyển S1.

## API

```javascript
const view = device.describeScreen({
  timeoutMs: 3000,
  maxOutputBytes: 65536,
  maxElements: 64,
  ax: true,
  ocr: true,
  ocrLanguage: 'eng',
  ocrTimeoutMs: 1500,
  retainFrame: true
});
if (view.ok && view.capture.retained) {
  try {
    // Đọc view.status, từng component, consistency và verification trước khi dùng.
    // view.capture.sourceFrameId == view.geometry.frameId == view.ocr.sourceFrameId
    // khi OCR thành công. Frame có thể hết TTL/evict/run-stop sau khi trả kết quả.
  } finally { device.releaseFrame(view.capture.sourceFrameId); }
}
```

API typed native trên Root in-process và TrollStore; discovery qua `runtimeInfo().describeScreenAPI/describeScreenSchema`, TrollStore task97. Schema `screen_describe_v1`, version 1. Không có task ID/subcommand mới; không thêm vào helper JS RPC allowlist hoặc mở permission/license/pairing. Helper không expose API này. Không sửa WebTango overlay trong batch này.

| Option | Mặc định / giới hạn |
|---|---|
| `timeoutMs` | 3000, integer 50…4000; cooperative deadline cho toàn observation, min với native parent. |
| `maxOutputBytes` | 65536, integer 8192…131072; final JSON ≤cap. Reuse streaming AX serializer áp dụng thêm giới hạn wire-equivalent base64, vì vậy có thể từ chối sớm hơn cap JSON thô. Parent output limit nhỏ hơn vẫn được tôn trọng. |
| `maxElements` | 64, integer 1…128. AX query timeout 500 ms, maxScannedElements 1024, vẫn bị chặn bởi parent. |
| `ax` | true, boolean thật. |
| `ocr` | false, boolean thật; OCR là component optional, không recapture fallback. |
| `ocrTimeoutMs` | 1500, integer 25…3000, min với thời gian observation còn lại. |
| `ocrLanguage` | `eng`, 1…64 ASCII chars `[A-Za-z0-9_+-]`. Full stored frame, pixel ROI; PSM 3, OEM 1, scaleUp 1. Đây là default của API mới, không đổi default legacy. |
| `retainFrame` | false, boolean thật. Default release trước native return; true chuyển ownership handle sau khi chuẩn bị/admit kết quả. |

Reject unknown keys, caller frame IDs, arbitrary override/path, bool thay integer, fractional/NaN/Inf/overflow, string thay boolean và language chứa delimiter. Không embed base64 ảnh. `inlineImageStatus:unsupported`; caller yêu cầu `retainFrame` nhận handle cho các frame operation hiện có, không được hiểu là PNG transport mới.

## Nội dung và consistency

Kết quả có `ok`, `schema/version/runtime`, `status`, `context.before/after`, `capture`, `geometry`, `ax`, `ocr`, `consistency`, `atomic:false`, `uiStateVerified:false`, timestamps monotonic, `workBytes` (component collection trước handoff), `warnings`, `truncated`. `ok:true` chỉ nói đã tạo được observation có cấu trúc; không có nghĩa mọi component thành công. Candidate này trả `partial` hoặc `context_changed` khi có observation, vì G1 UI mapping chưa được xác minh. Không tuyên bố snapshot atomic hay cùng bundle/PID là cùng UI state.

- Context trước/sau lấy foreground probe/context từ **task77 hiện có**, giữ resolver/source/PID/generation. Compatibility fallback của resolver có thể capture fingerprint nội bộ như trước; “một frame” ở đây là một stored frame task66 cho screenshot/OCR, không hứa toàn backend AX chỉ đọc màn hình một lần. Root probe không có generation thì để chuỗi rỗng, không tự tạo generation frontend. Task78 AX độc lập, so bundle/PID và cờ context_changed của nó với observation. Geometry live trước/sau kiểm observed generation; generation/rotation không xác minh được không được đổi thành success.
- `consistency`: `context_changed` khi thấy đổi app/PID/generation/geometry hoặc backend báo changed; `endpoints_equal_unverified` chỉ so các endpoint quan sát được; `unknown` khi thiếu bằng chứng. A→B→A hoặc UI thay đổi trong cùng app có thể không quan sát được. `atomic` và `uiStateVerified` vẫn false trong mọi trường hợp.
- `startedMonoMs` và `componentsFinishedMonoMs` giới hạn cửa sổ thu thập component; không phải UTC, không phải một thời điểm atomic, không bao gồm toàn bộ thời gian cleanup/serialization sau đó. Geometry giữ timestamp/scale/provenance của **frame**, không lấy current scale để giải thích ảnh cũ.
- `capture`: sourceFrameId, width/height actual pixels, retained, TTL 5000 ms **tính từ capture**, lifetime. Khi retained=false, ID chỉ là historical correlation; không dùng để gọi lại frame API. Khi retained=true, vẫn có thể bị eviction/expiry/run-stop theo store hiện có; không pin entry hoặc hứa giữ đủ 5 giây sau response.
- Root vẫn dùng capture semantics hiện hữu, gồm Screen Keep: pixels có thể thuộc kept image cũ. Khi capture context chưa được xác minh, G1 contextStable=false, có warning capture_context_unverified và consistency không được nâng thành verified/equal-frame context. Không suy tuổi pixel thực từ timestamp observation/TTL entry.
- `geometry` là G1 stored-frame snapshot. Phải có pixelsVerified và frame ID/kích thước khớp capture. Mapping UIKit↔capture vẫn unsupported; không suy orientation từ aspect ratio.
- `ax` giữ flat rows có label/value/identifier/role và frame UIKit points. Mỗi text field ≤1024 UTF-16 units; bỏ cả row quá giới hạn và đánh dấu partial/truncated, không repair/silent-cut text. Giữ tối đa maxElements; thiếu completeness flags được coi là partial. AX không được gắn nhãn là cùng pixel với screenshot. Hierarchy unsupported.
- `ocr` dùng **đúng sourceFrameId** qua A1/native task91; trả text/confidence và sourceFrameId, boxesStatus unsupported. Text >16384 UTF-16 units bị loại và ghi partial/truncated; backend có thể từ chối sớm hơn bởi output cap. Không reconstruct boxes hoặc capture ảnh mới khi frame/worker lỗi. OCR timeout con không poison parent, nên capture/AX còn có thể trả partial. Parent stop/deadline/expiry thì không trả late success.

Failure có `ok:false`, machine `status/error` như invalid_options, describe_busy, cancelled, timeout, response_too_large, work_limit, capture_failed, frame_geometry_unavailable, expired, cleanup_failed, retain_failed, describe_failed. Component có status riêng; legacy license/unsupported/output errors được map sang taxonomy ngắn, không đưa raw app text/diagnostics vào error/log.

## Budget, snapshot và rollback

- Tối đa **hai D1 observation** chạy/đợi trong mỗi process; vượt trả describe_busy. Không có queue/backend mới. Các image/AX/OCR admission, frame count, pixel cap, retained/pending payload ledger và worker isolation hiện hữu vẫn áp dụng. Một capture có thể eviction entry cũ như task66 hiện có; cancellation D1 không hoàn tác eviction đã commit của capture.
- Native `IsolatedOutput` child giữ **chính parent budget** để truyền cancellation/deadline/output-stop, kể cả khi không có ObjC cancellation token. Chỉ output sink component được tách để optional OCR timeout/oversize không hồi tố component khác. Root context fork chỉ dùng nhánh mới khi parent tagged D1; ordinary calls và stop-safe cleanup giữ nhánh cũ. Không đặt lại timeout cho từng component độc lập.
- Tổng JSON component được admit ≤512 KiB, component và final reply chịu output cap. Scope/autorelease pool không giữ raw/base64 transport graph sau khi decode. Bounded streaming serializer không trả partial prefix. Final output tối đa ba lần encoding: thử đầy đủ, bỏ AX rows, rồi bỏ OCR text; có cờ truncated/status cụ thể. Nếu core metadata vẫn không vừa, fail và rollback. Foundation/provider internal allocations không được tuyên bố là hard RSS cap.
- Capture hook adopt ID và **actual object snapshot** vào RAII lease, trước các bước response có thể lỗi; Scope chỉ áp dụng một capture, nested calls không ghi đè parent lease. Snapshot giữ pixels/ledger charge qua observation và sau eviction. Store entry không pin: OCR lookup/final freshness có thể fail nếu entry bị evict; không fallback recapture.
- Cleanup budget được tạo **trước capture**. Rollback đi trực tiếp vào numeric/store primitive cho đúng object đã adopt, không tạo task context/response trước khi xoá. So object identity bảo vệ trường hợp ID được tái sử dụng; không release frame khác hoặc release-all. Snapshot ref được thả sau cleanup, tôn trọng reader/worker còn giữ charge.
- Default cleanup retry khi acknowledgement thất bại; không báo success nếu cleanup chưa xác minh. Persistent backend/queue failure có thể cần TTL/run cleanup backstop, không hứa khôi phục được mọi lỗi hệ thống/OOM tuyệt đối. Retained handle chỉ chuyển tại boundary native result đã prepare/admit; sau commit tuân lifecycle/runtime cleanup/TTL như frame API.
- TrollStore latch caller session/run/generation cho toàn observation, kiểm trước mỗi component/final handoff, cleanup vẫn chạy sau stop. Root dùng exact task context/native cancellation và owner fields hiện có khi có; in-process legacy thiếu owner tuple vẫn dùng runtime handle tracking/run cleanup, không tự suy globally active owner hoặc tuyên bố raw Root frame isolation mới.
- Root bật `-fobjc-arc-exceptions` để release ARC component temporaries khi native exception; đồng bộ yêu cầu cleanup với TrollStore. Đây là thay đổi compiler cleanup policy, không nâng minimum iOS/entitlement và không đổi JS/wire/error/coordinate legacy.

## File và trách nhiệm

| Nhóm | File |
|---|---|
| Core/budget/serializer orchestration | `shared/TLinkScreenDescribe.h`, `TLinkScreenDescribeNative.h`, additive branch ở `TLinkNativeBudget.h`, `pccontrol/TLinkTaskContext.mm`. |
| Root native entry/binding/adoption | `pccontrol/jsruntime/TLinkScreenDescribeRoot.inc`, `TLinkInProcessNativeBridge.mm`, `TLinkJSNativeRequest.h/.mm`, `TLinkautoDeviceBridge.h`, `pccontrol/TLinkautoJSRuntime.mm`, `Image.xm`, `Makefile`. |
| Internal rollback identity | `shared/TLinkNativeFrameRelease.h`, `pccontrol/TLinkScreenDescribeCleanup.inc`; current Root numeric/store primitive, không expose thêm wire task. |
| TrollStore native entry/binding/adoption | `stream-app/streamd/TLinkScreenDescribeTroll.inc`, `POCSocketServer.mm`. |
| Q0/Q1 current-source fixtures | `scripts/check-screen-describe-safety.mjs`, `test/screen-describe-safety-test.cpp`, `screen-describe-runtime-test.mm`, `screen-describe-root-runtime-fixture.inc`, `screen-describe-troll-runtime-fixture.inc`; dependency/wiring ở hai existing frame/image harness và checker. |
| Historical guards | New exact reverse layer `scripts/lib/screen-describe-baseline.mjs` + `screen-describe-specs.json`, hooks ở G1/scoped-slot/rootless-makefile loaders. Chỉ restore cho old guards; **không** sửa predecessor specs/oracle hashes. Native fixtures compile current code. |
| Qualification/docs/CI wiring | `test-host/DescribeScreen.js`, `test/testhost-screen-describe-test.mjs`, README, tracker/handoff, hai workflow thêm checker. Không chạy workflow. |

## Kiểm tra và gate

Host Windows x64/PowerShell, MSVC 19.29, Node 20.20.2. Native shell dùng vcvars64.bat, CXX=cl, NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main` cho OneDrive.

- `node scripts/check-screen-describe-safety.mjs`, thường và `CL=/O2`: portable PASS — tagged parent cancellation/deadline/output isolation, cleanup after stop, 100k adoption/rollback/transfer lifecycles, snapshot lifetime, nested TLS unwind/thread isolation, bounded admission under 80k concurrent attempts, 80k context comparisons. Đây là policy/lifetime test, **không** chạy full Foundation orchestrator trên Windows.
- `node test/testhost-screen-describe-test.mjs`: PASS marker identity/recapture/atomic/context/cleanup faults và optional timeout/partial bằng fixture JS. Không thiết bị được chạy.
- `& "$env:TEMP/ptios-d1-final-check.cmd"`: PASS JS syntax và macro/assert preprocess các native adapter/fixture; không phải compile Objective-C++/Apple SDK.
- `& "$env:TEMP/ptios-a1-all.cmd"`: 96 workflow-discovered checkers đã được kiểm tra trên candidate. Full run cuối 94 process PASS, hai checker helper-change-wait/VPN client đã PASS assertions rồi lỗi Windows unlink EPERM ở cleanup; `& "$env:TEMP/ptios-d1-last.cmd"` rerun hai checker đó PASS, đồng thời image storage/A1 OCR/native budget PASS. Kết quả gộp 96/96 checker PASS; không gọi đây là một full run không có retry. Log full run `%TEMP%/ptios-a1-all.log`.
- `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: 688/688 PASS (523 GNU grep, 165 file existence). `git diff --check`, JS syntax và whitespace untracked PASS. Native macro/assert preprocess bảy file PASS, **không** Apple compile. Không có YAML parser trên host, không tuyên bố YAML parse; workflow chỉ thêm một command trong run block hiện hữu. Vòng đầu bắt Makefile guard cần nối reverse layer D1; không sửa hash cũ. Các lượt trước cũng gặp Windows cleanup EPERM `.exe` tạm sau khi capture assertions đã PASS; rerun checker PASS. Optional sweep `/O2` rộng dừng tại C4702 unreachable code của `TLinkHistoryRecoveryCompare.h` không thay đổi/không include D1; checker history thường PASS, không sửa code/warning policy ngoài scope để làm xanh.
- **Q1 Apple NOT RUN:** đã nối standalone Foundation orchestrator + real streaming serializer và current Root/TrollStore native adapters vào Apple branches. Providers AX/policy/vendor OCR có doubles; current capture/store/G1/context, task entry và A1 worker transport được dùng tại các fixture tương ứng. Cases A→B pixel identity, OCR timeout, AX partial/unavailable, switch bundle/PID/observed rotation, run-generation/stop/final response faults, expired frame, output bounds/pruning, snapshot identity/ABA và retained/default cleanup. Các case này vẫn cần Apple execution; Windows preprocess không thay thế.
- **Q2 build/package NOT RUN, Q3 OUTSTANDING.** Không reuse build PASS trước G1 làm bằng chứng candidate D1. Rootfull/rootless/roothide/TrollStore observe/enforced chưa có matrix cho diff này; không chạy CI theo yêu cầu người dùng.

`test-host/DescribeScreen.js` là companion opt-in riêng: foreground TestHost, lấy ground truth, describe với retained frame, đổi marker A→B rồi OCR lại cùng handle, ghi per-component status và release đúng own frame. TTL có thể khiến case chậm fail; không recapture để che lỗi. Report giữ PARTIAL/device_verified=false/qualification_complete=false khi G1/atomicity/Q3 matrix chưa nghiệm thu. Không được tự install/run script trên iPhone.

Đề nghị reviewer đọc toàn bộ tracked/untracked diff, đặc biệt stop-parent forks, capture adoption/object-identity cleanup, retained handoff và exception flags. Chạy Apple fixtures/build đúng candidate, sau đó qualification có mục tiêu được phép. Dừng ở D1, chưa tự đánh dấu VERIFIED hoặc chuyển S1.

## SDK v2 manual observation subset (S5h)

The separate lab-only DescribeScreen and DescribeScreenOCR projects run the existing typed private-frame description, without OCR by default or explicitly requesting a fixed small ROI in a separate native project. They save only exact partial metadata and OCR status, no content/identifiers/markers/AX or independent device claim. Historical TestHost D1 companion and qualification remain unchanged. See [S5h](js-sdk-v2-s5-describe-observations.md).
