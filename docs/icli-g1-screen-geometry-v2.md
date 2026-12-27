# G1 — Screen Geometry v2: contract và handoff

Ngày 25/12/2026. **IMPLEMENTED_UNREVIEWED; Apple fixture/build và Q3 của candidate G1 chưa chạy.** Người dùng xác nhận build trước đó PASS rồi giao tiếp tục triển khai. Không có run/SHA/target kèm xác nhận mới, nên không dùng nó làm bằng chứng build của diff G1 hoặc nghiệm thu TestHost/iPhone.

## Mốc và phạm vi

- Base `d0c8ef05166cbaf15778cb1375e0f1f2ba684f8e` trên `codex/consolidate-legacy-implementations`, working tree ban đầu sạch. Tại handoff: 27 tracked unstaged, 14 untracked; staged rỗng, HEAD không đổi. Candidate là working tree hiện tại; không commit/push, dispatch/rerun CI, install hoặc thực thi trên thiết bị. Dừng tại G1 để review, chưa bắt đầu D1.
- Triển khai native ptios, không reuse source icli, không thêm dependency, entitlement, backend capture hoặc minimum iOS mới. Legacy numeric task 25, device.info/orientation, task 66 response, touch/AX/OCR/ROI và license/pairing policy giữ nguyên.
- API mới đọc metadata và chuyển đổi trên immutable snapshot. Capture vẫn có memory ledger/compute gate/TTL/owner hiện có. Live query cũng dùng compute gate hai slot; không tạo queue riêng hoặc cache theo thời gian.

## API và wire

```javascript
const live = device.screenGeometry();
const frame = device.captureFrame({gray: false, bgra: true, ttlMs: 5000});
try {
  const stored = device.screenGeometry({frameId: frame.id, maxAgeMs: 0});
  const point = device.screenGeometry({
    frameId: frame.id,
    convert: {from: 'normalized', to: 'capture_pixels', point: [0.5, 0.5]}
  });
  // point.geometry.converted là [width/2, height/2], tọa độ cạnh liên tục.
} finally { device.releaseFrame(frame.id); }
```

- Kết quả typed `{ok:true, geometry:{...}}`; thất bại `{ok:false,error:...}` giữ thêm raw/parts/code của runtime khi có. Thành công geometry vẫn có thể `status:partial/unsupported`; phải đọc verification/capability, không chỉ `ok`.
- Task **25**, body `geometry_v2;;<canonical base64 UTF-8 JSON>`. Success wire `0;;<base64 JSON>\r\n`. Không chọn task ID mới. Các selector số cũ đi nguyên handler cũ. Root dùng task-25 policy/native sink hiện có; TrollStore qua dispatcher/policy hiện có.
- Input JSON tối đa 2048 byte, body tối đa 2800 UTF-16 units; top-level chỉ `frameId`, `maxAgeMs`, `convert`. Reject extra fields/owner/geometry override, bool/string/fractional/zero/overflow frameId, malformed/truncated/noncanonical base64 và nonfinite numbers. `frameId` là integer 1…UINT32_MAX, maxAgeMs là integer 0…5000 và chỉ dùng cùng frameId. `0` tắt **giới hạn tuổi bổ sung** của API mới; TTL bắt buộc. Không thay default max-age của OCR/legacy Rootfull.
- `convert` chỉ dùng cùng frameId, chỉ chứa `from/to`, đúng một `point:[x,y]` hoặc `rect:[x,y,width,height]`, `clamp:boolean`, `round`. Space: `capture_pixels`, `capture_points`, `normalized`, `ui_points`. Live query không capture ngầm và không nhận conversion/override.
- `round` mặc định `none`; point hỗ trợ `nearest` (half away from zero), rect hỗ trợ `outward` (floor min/ceil max). Không round normalized. Reject rect width/height ≤0, overflow/nonfinite, extent không hợp lệ và out-of-bounds; `clamp:true` clip vào extent, reject rect rỗng sau clip. Không cast unchecked sang integer.
- JSON response ≤8192 byte, bounded base64 response; native output budget được kiểm trước trả kết quả. Lỗi mới gồm `geometry_invalid_request`, `geometry_transform_unsupported`, `geometry_out_of_bounds`, `geometry_invalid_rect`, `geometry_invalid_rounding`, `geometry_clock_invalid`, `geometry_response_too_large`, `frame_owner_mismatch`, `frame_not_found`, `frame_too_old`. Busy/stop/license errors có thể theo envelope hiện hữu của runtime.

## Hệ tọa độ và provenance

Schema `screen_geometry_v2`, version 2. Origin `top_left`, quy ước `continuous_edges`: pixel extent `[0,width] × [0,height]`, normalized `[0,1]²`. Right/bottom edge **không phải pixel index cuối**; caller muốn đọc pixel phải dùng index hợp lệ theo API legacy riêng. Scale và nativeScale tách biệt; không dùng nativeScale thay UIScreen.scale.

| Field | Ý nghĩa |
|---|---|
| `source`, `runtime`, `frameId` | Live `UIScreen.mainScreen` hoặc metadata từ `stored_frame`; runtime `springboard` (các flavor jailbreak dùng cùng adapter) hoặc `trollstore`. |
| `uiPoints`, `referencePoints`, `nativeDisplayPixels` | Giá trị UIScreen.bounds/fixedCoordinateSpace.bounds/nativeBounds, origin zero và kích thước/scale đã validate; **không khẳng định là frontmost-app viewport**. Null nếu provider không đủ dữ liệu. |
| `scale`, `nativeScale`, các `*Source` | Giá trị UIScreen tương ứng tại observation. Null nếu sample không hợp lệ. Legacy `frame.scale` giữ nguyên cách gán cũ. |
| `capturePixels`, `pixelsVerified` | Width/height CGImage/CaptureOutcome thực của frame, giới hạn mỗi chiều 32768 và 16 Mi pixels; live là null/false. Không lấy pixel extent từ override hoặc scale nhân reference. |
| `capturePoints` | Capture pixel extent chia **stored observed scale** khi hai endpoint samples hợp lệ/bằng nhau và không dùng kept capture; không đồng nghĩa UIKit points. Null nếu chưa đủ căn cứ. |
| `generation`, `generationSource` | Counter process/adapter-local tăng khi các trường đã quan sát đổi, không TTL cache. `observed_screen_fields`; không so counter giữa process/lần khởi động. |
| `observedMonoMs`, `ageMs` | Steady clock của observation trước capture hoặc live sample. Kiểm clock rollback/fault, TTL frame dùng clock/store hiện có riêng. Không đổi legacy wall timestamp. |
| `contextStable`, `consistency` | Hai endpoint sample bằng nhau, không chứng minh capture atomic hay không có A→B→A giữa hai mẫu. Live là `live_sample_only`. Kept Root screenshot không được gắn scale hiện tại làm mapping đã xác minh. |
| `orientation`, `orientationSource`, `verified`, `uiMapping`, `rotationTracked` | Candidate này luôn `unknown`, `unavailable`, false, `unsupported`, false. Không suy orientation từ width/height, không lựa UIWindowScene tùy tiện, không lấy orientation hiện tại để gán frame cũ. |
| `status`, `reliability`, `sampleVerified` | Partial khi có pixel/sample hữu ích nhưng UI mapping chưa xác minh; unsupported/unavailable khi không có cả hai. `sampleVerified` chỉ xác nhận selector/value UIScreen hợp lệ. |

Cả capture backend hiện có đều chưa cung cấp orientation của pixel đã được xác minh với UI foreground. Vì thế `ui_points` conversion trả `geometry_transform_unsupported` ở **cả hai runtime**. Không tuyên bố đã hỗ trợ bốn orientation trên device. Core có bốn phép quay với oracle tổng hợp: portrait `(u,v)`, upside-down `(1-u,1-v)`, left `(1-v,u)`, right `(v,1-u)` từ UI normalized sang capture normalized, cùng inverse; chưa gắn chúng vào backend khi thiếu chứng cứ.

## Snapshot, owner và cancellation

- Root và TrollStore lấy sample trước/sau capture, copy fixed-size metadata vào object trước publication; actual pixel extent đến từ ảnh thực. Snapshot/scale không đổi khi live screen đổi, reader vẫn giữ payload charge sau eviction như trước. Không sửa legacy ROI/touch/AX/OCR để tự dùng v2.
- Root lookup so chính xác stored session/run/runtime với context task hiện tại, unowned raw chỉ thấy unowned frame. Run ID/cancellation là scope hiện có; không tự thêm global active owner. TrollStore so owner và ownerGeneration; typed API lẫn raw task25 geometry aliases đều bind caller cụ thể, có final generation/stop check và scoped restoration.
- Reuse native parent cancellation/deadline/output; main sampling chuyển đúng native budget, chạy inline nếu đã trên main, không giữ store mutex quanh UIKit. Queue residence tiêu budget; synchronous dispatch/opaque API không được hứa preempt. Trả prepared response chỉ khi TTL/max-age/stop/output còn hợp lệ. Không publish handle mới trong query.
- Internal conversion scope là TLS/RAII, nested/fault/thread restore được test; real sampler không consult scope nên không thể relabel capture qua synthetic geometry. Không expose override qua JS/wire.
- Root helper JS RPC allowlist không mở rộng. Capability `runtimeInfo().screenGeometryAPI` ở in-process/TrollStore, schema/UI mapping flags; helper chưa có API này. TrollStore task97 quảng bá schema/task/command. Geometry live không đồng nghĩa capture permission hay device qualification.

## File thay đổi và lý do

| Nhóm | File |
|---|---|
| Shared contract, sampler, strict codec | `shared/TLinkScreenGeometry.h`, `shared/TLinkScreenGeometryNative.h`. |
| Root frame snapshot, task25 và JS binding | `pccontrol/Image.h`, `Image.xm`, `Task.xm`, `TLinkScreenGeometryRoot.inc`, `TLinkautoJSRuntime.mm`, `jsruntime/TLinkautoDeviceBridge.h`, `TLinkJSNativeRequest.h/.mm`, `TLinkInProcessNativeBridge.mm`. |
| TrollStore frame snapshot/caller routing/capability | `stream-app/streamd/POCSocketServer.mm`, `TLinkFrameStore.inc`, `TLinkScreenGeometryTroll.inc`. |
| G1 Q0/Foundation/production adapters | `scripts/check-screen-geometry-safety.mjs`, `test/screen-geometry-safety-test.cpp`, `screen-geometry-runtime-test.mm`, `screen-geometry-root-runtime-fixture.inc`, `screen-geometry-troll-runtime-fixture.inc`, `testhost-screen-geometry-test.mjs`. |
| Existing production harness dependencies | `test/frame-capture-runtime-fixture.inc`, `image-storage-fixture.h`, `image-storage-runtime-test.mm`, `modern-image-fixture.h`, `trollstore-frame-runtime-test.mm`, `vision-runtime-test.mm`; `scripts/check-image-storage-safety.mjs` link actual task context; `check-vpn-helper-child-safety.mjs` thêm dependency/probe cho raw geometry branch. |
| Frozen guard layering | `scripts/lib/screen-geometry-baseline.mjs`, `screen-geometry-specs.json`, hook ở `image-store-ops`, `native-zoom`, `touch-profile`, `trollstore-ocr-frame` baseline loaders. Exact reverse diff chỉ cho historical guards; Apple fixtures compile **current source**. Không sửa các hash/oracle cũ. |
| Qualification và wiring | `test-host/ScreenGeometry.js`, `test-host/README.md`, hai workflow production thêm checker, tracker/handoff. Không tự chạy workflow. |

## Kiểm tra và handoff

Host Windows x64, PowerShell, Node 20.20.2, MSVC 19.29 (`vcvars64.bat`, `CXX=cl`), `NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main` cho workspace OneDrive.

- `node scripts/check-screen-geometry-safety.mjs`: PASS Q0 thường và `/O2`: 1,92 triệu bidirectional transforms, bốn orientation tổng hợp × 1x/2x/3x, independent corner oracle, clipping/rounding/edge bounds, malformed geometry/clock/mismatch/kept capture, immutable scale, nested TLS unwind/thread isolation và 80k concurrent observations. TestHost companion fault cases PASS; test double không phải device evidence.
- `& "$env:TEMP/ptios-g1-focused.cmd"`: PASS với `/O2` cho G1, image storage, template, touch ở hai runtime, A1 OCR portable, VPN helper child và event channel. Vòng đầu bắt được fixture dependency/error-label cần nối G1; một lần cleanup `.exe` tạm EPERM trên Windows, rerun event channel PASS; không sửa production event code.
- `& "$env:TEMP/ptios-a1-all.cmd"` → `ptios-a1-all.py` đọc các `node scripts/check-*.mjs` từ workflow hiện tại: **95/95 PASS**, gồm G1/TestHost, native budget, frame/image/OCR/touch/AX và các subsystem hiện có. Public-key validator yêu cầu arguments riêng không nằm trong 95 runner này; không tự chạy deployment. Log cục bộ `%TEMP%/ptios-a1-all.log`. Không dùng source restoration thay cho production execution.
- `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 static checks PASS** (523 GNU grep + 165 file existence). `& "$env:TEMP/ptios-g1-final-check.cmd"`: JS syntax, macro/assert preprocessing sáu file ObjC++/header/adapter mới PASS; `git diff --check` và whitespace untracked PASS. Preprocessing **không phải** Apple compilation. PyYAML không có trên host; không tuyên bố đã parse YAML. Hai workflow chỉ thêm cùng một command trong run block hiện hữu.
- **Q1 Apple NOT RUN tại host này:** runner macOS đã nối standalone sampler/codec thực với provider double, production Root capture/store/query/context và production TrollStore capture/entry/TaskResult/query. Cases gồm owner/run/generation/stop, snapshot pixels, max-age/TTL/clock, output refusal và exception/TLS restore. Actual UIKit/capture hardware không nằm trong fixture double.
- **Q2 G1 build/package NOT RUN; Q3 OUTSTANDING.** Xác nhận build PASS của người dùng là trước diff G1, không có run/SHA mới để gán cho candidate này. Không có Q3 iPhone/rotation/marker/OCR/latency/RSS/soak evidence.

### Sửa lỗi Apple SDK name lookup — 2026-12-25

Log người dùng cung cấp báo `reference to 'Size' is ambiguous` và tương tự
`Rect` khi compile `trollstore-frame-runtime-test.mm` qua geometry adapter.
Apple `MacTypes.h` có các kiểu global `Size`, `Rect`, `Point`; dùng
`using namespace TLinkScreenGeometry` không phân giải được các tên trùng này.
Trên working tree sạch tại HEAD `6f97118885c3810af65164f89479319c521383a9`,
bản sửa chỉ qualify các geometry type thành `TLinkScreenGeometry::Size`,
`::Rect`, `::Point` trong shared native adapter và standalone Apple fixture.
Không đổi phép tính, crop, schema, wire format hoặc frozen baseline/hash.

`check-screen-geometry-safety.mjs` thêm guard chống tên kiểu chưa qualify ở
hai file này; kiểm tra guard từ source thực xác nhận HEAD trước sửa bị từ chối
và candidate được chấp nhận. Các command sau PASS trên Windows/MSVC thường
(`CXX=cl`, cùng `NODE_OPTIONS` nêu trên), qua
`& "$env:TEMP/ptios-geometry-build-fix.cmd"`:

- `node --check scripts/check-screen-geometry-safety.mjs`
- `node scripts/check-screen-geometry-safety.mjs`
- `node scripts/check-trollstore-frame-safety.mjs`
- `node scripts/check-image-storage-safety.mjs`

`git diff --check` PASS. Apple Foundation/Objective-C++ compile/runtime và
package build vẫn **NOT RUN** trên host Windows; không suy ra CI đã PASS.
Không rerun CI, commit/push hoặc thao tác trên thiết bị cho bản sửa này.

Đề nghị reviewer đọc toàn bộ tracked/untracked diff, kiểm exact reverse layer, chạy Apple checker/build đúng candidate và TestHost matrix khi có thiết bị được phép. Duy trì trạng thái IMPLEMENTED_UNREVIEWED; không tự đánh dấu VERIFIED hoặc chuyển D1. UI mapping là capability unsupported có chủ đích cho đến khi provider có evidence, không phải inferred success.

### Sửa SIGABRT Apple Q1 do detached main queue - 2026-12-26

CI được người dùng báo: D1/S1/S2a và TrollStore frame đã PASS; G1 portable
và TestHost companion cũng PASS. Tiếp theo Foundation fixture abort tại
`+[UIScreen mainScreen]` với `[NSThread isMainThread]` false, và Node báo
`status=null`/SIGABRT thay vì exit 0. Đây là lỗi lifecycle của fixture sau
khi biên dịch, không phải lỗi phép biến đổi geometry hoặc cú pháp JavaScript.

**Root cause:** `test/screen-geometry-runtime-test.mm` khởi công việc từ
worker rồi gọi `dispatch_main` ở process main thread. Trên Darwin, libdispatch
có thể drain công việc đã chờ, kết thúc main thread và bỏ cờ thread-bound của
main queue; callback sau đó chạy trên thread khác. Main queue không còn đủ
để đảm bảo điều kiện UIKit thật sự chạy trên main thread. Xem [Apple
libdispatch implementation](https://github.com/apple-oss-distributions/libdispatch/blob/main/src/queue.c#L7845-L7911)
và [Apple dispatch_main documentation](https://developer.apple.com/documentation/dispatch/dispatchmain%28%29?language=objc).
Việc một fixture tương tự có thể PASS trước đó không loại bỏ race lifecycle.

Bản sửa trên HEAD `3c0035af5bf26075378788d08ce82a34d7f6d209`, branch
`codex/consolidate-legacy-implementations`:

- Fixture giữ process main thread sống, chạy CFRunLoop ở default mode, dùng
  worker C++ riêng và atomic completion release/acquire. Main chỉ join sau
  khi worker hoàn thành; giới hạn 30 giây làm timeout thành lỗi test. Không
  đổi worker thành caller main để làm test dễ PASS.
- Giữ nguyên oracle `[NSThread isMainThread]` và đúng native budget trong
  fake UIScreen, thêm kiểm tra identity lúc vào worker, block main, lúc
  hoàn thành, budget restoration, cancellation và deadline không gọi provider.
  Marker PASS chỉ được in sau worker join. Link CoreFoundation trực tiếp,
  giữ assertion bằng `-UNDEBUG` và sanitizer không recover khi có lỗi.
- Checker có static guard từ chối fixture gọi detached `dispatch_main()`,
  giữ oracle provider, caller off-main, bounded main-run-loop pump, thứ tự
  completion trước join và dispatch policy thực của sampler. Guard đã
  chứng minh từ chối fixture cũ và chấp nhận candidate hiện tại trên Windows.

Call-site audit: G1 live task25 Root/Troll cùng pre/post frame capture gọi
`TLinkGeometryObserve`, dùng inline khi trên main, còn worker dùng
`TLinkNativeDispatchSync` với TLS budget kế thừa, không giữ frame-store mutex
quanh main queue; compute gate là admission atomic. Production streamd
`main.mm` giữ main thread qua CFRunLoopRun; Root chạy trong SpringBoard.
Các đường legacy Root `Screen getScale`/capture và TrollStore `frame.scale`
có lời gọi UIScreen độc lập và không được thay thế bằng G1 ở batch này.
Không khẳng định mọi UIKit legacy call đã được main-thread-audit/qualified.
Không thêm dispatch_sync hoặc thay native helper/production để tránh thay đổi
legacy behavior hay gây deadlock. Các fixture C1 Apple Q1 và các frozen
contract/hash giữ nguyên. Một số fixture S2/L2 cũng dùng dispatch_main; chúng
không thuộc bản sửa G1 này và không được coi là đã sửa/qualified.

**Kiểm thử cục bộ:** VS2019 cl, Windows, Node 20.20.2 với NODE_OPTIONS như
trên. Node syntax và guard old/new PASS. G1 portable/TestHost,
TrollStore frame (bao gồm A0 image transaction) và image-storage PASS cả
thường và CL=/O2, exit 0, không retry. Diff whitespace PASS. Apple Foundation
bản sửa **NOT RUN**; cần chạy lại `node scripts/check-screen-geometry-safety.mjs`
trên macOS và thấy marker G1 Foundation cùng exit 0. Q2/Q3 không tự suy ra
PASS. Không rerun CI, commit, push hoặc thao tác thiết bị; source production
không đổi.

## SDK v2 manual subset (S5g)

The separate v2 ScreenGeometry lab project observes typed live display only. It does not capture, convert coordinates, query stored frames, observe AX markers, infer rotation or claim device mapping. The historical companion and qualification gates remain intact. See [S5g](js-sdk-v2-s5-app-geometry-observations.md).
