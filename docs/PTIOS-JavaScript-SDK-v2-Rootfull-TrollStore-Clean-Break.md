# PTIOS — Kế hoạch JavaScript SDK v2 thống nhất Rootfull và TrollStore

**Tiếp cận clean-break: ưu tiên hiệu năng, API duy nhất và giảm mã nguồn lặp.**

- Mốc source audit đã xác minh: `697e76bf250a5a4058f78f2cc485fdcd457da0c1`, nhánh `codex/consolidate-legacy-implementations`.
- Quyết định mới của Phuong: **không có script JavaScript production cần giữ tương thích, chỉ có example. Có thể thay example và thiết kế lại API tối ưu nhất.**
- Tài liệu này thay thế kế hoạch Portable SDK v1 ở tầng JavaScript. Không thay thế contract native, transport, policy hay device qualification độc lập.
- Đây là kế hoạch đề xuất. Lượt này không thay đổi repo, chạy CI hay thiết bị.

## 1. Quyết định kiến trúc

Tôi chọn **một JavaScript SDK version 2 chính thức, sử dụng trực tiếp namespace `device`**. Không thêm namespace `TLinkauto.portable` để bao bọc toàn bộ API legacy. Không phải duy trì hai bộ script hay hai facade.

```text
Một project .tl — manifest v2 + main.js + lib/ + assets/
                         │
                    device SDK v2
       Shared bootstrap / module / capability / result
              Typed operation registry
                         │
          ┌──────────────┼─────────────────┐
          │              │                 │
  Rootfull in-process   TrollStore       Rootfull helper
  JSExport bridge       Typed bridge     Restricted native RPC
          │              │                 │
          └── Existing native backends / ownership ───┘
                       / safety gates

Độc lập, giữ nguyên contract:
External controller / Python / TypeScript / WebTango / TCP / WSS
                         │
                  Wire/task adapters
                         │
                Existing native backends
```

Không hợp nhất thành một tiến trình, không viết lại capture/H.264/OCR/AX/license/scheduler, không thay đổi quyền. Tận dụng typed native implementation và tối ưu hiện có; chỉ thống nhất contract JavaScript và giảm conversion ở đường nóng.

| Kế hoạch trước | Kế hoạch mới |
|---|---|
| Giữ API JS legacy và thêm facade portable | Chỉ một API JS v2 canonical |
| Giữ ngữ nghĩa cũ khác nhau vì tương thích | Chốt quy ước timing/result/coordinates mới |
| Manifest apiVersion 1 kèm portable version | apiVersion 2 chính thức, tất cả loader kiểm tra |
| Giữ wrapper chuỗi legacy trong JS | Typed call trực tiếp đến native; giữ wire adapter riêng |
| Giữ example cũ rồi thêm portable demos | Thay JavaScript examples bằng một suite v2 |
| Cố đạt method-name parity | Đạt behavior/capability parity, không đếm stub |

**Ranh giới quan trọng:** không có script JS production cũ **không đồng nghĩa** không có external TCP consumer. Giữ task IDs, legacy wire bytes, transport, controller Python/TypeScript/WebTango, remote bridge, RAW playback, helper và UI đang sử dụng native backend. Chỉ retire wrapper JS không còn caller. Không xóa native dispatch hay transport vì quyết định bỏ tương thích script.

## 2. Baseline xác minh và các lỗi tương thích cần loại bỏ

| Runtime | Số tên native method `device` | Source |
|---|---:|---|
| Rootfull in-process | 103 | `pccontrol/jsruntime/TLinkautoDeviceBridge.h` |
| TrollStore streamd | 113 | `stream-app/streamd/POCSocketServer.mm:1276–2490` |
| Rootfull helper | 75 | `tlinkauto-jsd/TLinkJSHelperServer.mm:872–1013` |

75 tên helper là tập con của 103 Rootfull, cả 103 nằm trong 113 TrollStore. Tuy nhiên trùng tên không chứng minh trùng ngữ nghĩa, quyền hoặc kết quả.

10 method TS-only: `clearAppData`, `log`, `releaseOwnedFrames`, `shouldStop`, `sleep`, `stopTapMacro`, `tapMacro`, `task`, `taskResult`, `usleep`.

28 method Rootfull + TS nhưng helper chưa expose:

- 7 API read-only mới: screenGeometry, describeScreen, systemStatus, settings, listRunningApps, canHandleURL, clipboardInfo.
- 5 AX: uiTreeCapability, uiTree, uiFind, uiAt, tapElement.
- 4 screenshot: defaultScreenshotPath, screenshot, saveScreenshotToAlbum, clearScreenshotAlbum.
- 4 vision: matchTemplate, findColor, isColors, findMultiColor.
- 4 scheduler: setAutoLaunch, listAutoLaunch, setTimer, removeTimer.
- 4 general/legacy: runTask, connectivityTask, keyboardTask, pathTask.

Không phải sao chép 38 method thiếu vào helper để đạt con số 113. Một số chức năng được thiết kế lại/composition, một số cần quyền riêng, một số phải tiếp tục unsupported.

### 2.1. Những bất đồng sẽ được sửa thẳng trong contract v2

| Hạng mục | Rootfull/helper hiện tại | TrollStore hiện tại | Quyết định mới |
|---|---|---|---|
| Sleep | Global sleep, milliseconds | device.sleep, seconds, playback speed | Chỉ device.sleep(ms), deadline/cancel rõ |
| Swipe/longPress | Duration là ms | Giá trị ≤20 bị coi là sec | durationMs bắt buộc rõ, không heuristic |
| Gesture | options.duration ms | options.duration sec | Chỉ durationMs |
| Batch | Typed tap/swipe/gesture, helper không RAW | Normal JS wrapper tap/swipe, serialization theo wire | Structured typed batch, validate toàn bộ trước effect |
| Manifest/version | Root chỉ accept apiVersion 1; có helper selection | TS chủ yếu đọc entry/fallback main.js | Strict apiVersion 2 ở cả 3 runtime |
| Module/global | Root/helper có manifest, require/include | TS thiếu global loader và manifest | Shared bootstrap + module loader một bản |
| Console | log/info/warn/error, formatter nhiều args | log/error nhận một JSValue | Shared console, giữ sink và quota |
| Smart Wait | Root có; helper chưa install | Có | Shared wait theo capability |
| Response/error | Native result/exception; raw/parts | ok/code/payload/raw/error | Typed result, không wire parsing trong script |
| Coordinates | Typed native numeric | Legacy wrapper làm tròn ở nhiều call | Native pixel contract, conversion rõ |
| Release all frames | Root legacy global; helper owner-only | all/scoped global legacy | Chỉ opaque owned handle |
| Storage | Simple text/JSON cap 512KiB; shared file handle | Text/JSON chưa áp cùng cap | Bounded bundle-local contract duy nhất |
| Stop | Root/helper optional watchdog 100ms | Cooperative, entrypoint chưa cài watchdog tương đương | Truthful hard-stop support, shared deadline/cancel |

Dẫn chiếu source đã audit:

- Timing: `shared/TLinkNativeTouchRequest.h:54–62`; `pccontrol/jsruntime/TLinkInProcessNativeBridge.mm:417–453,504–593`; TS `POCSocketServer.mm:1366–1390,1481–1546`.
- Bootstrap/module: `pccontrol/jsruntime/TLinkJSRuntimeCore.mm:500–546,591–773,804–851`; helper `TLinkJSHelperServer.mm:554–609,849–869,1015–1034`; TS `POCSocketServer.mm:1280–1301,2553–2612`; `shared/TLinkJSConsolePrelude.h`.
- Manifest: `pccontrol/ScriptPlayer.xm:378–407`; TS `POCSocketServer.mm:1054–1116`; `stream-app/app/ScriptsViewController.mm:597–605`.
- Result: `pccontrol/jsruntime/TLinkJSNativeResponse.mm`; `pccontrol/TLinkautoJSRuntime.mm:1188–1200`; TS `POCSocketServer.mm:698–761`. TS parser còn có khả năng để thừa dấu chấm phẩy đầu lỗi vì cắt prefix -1;; bằng offset 3; cần fixture xác minh.
- Geometry: `pccontrol/jsruntime/TLinkInProcessNativeBridge.mm:372–384,408–453`; TS `POCSocketServer.mm:1479–1509,2097–2103`; `shared/TLinkScreenGeometryNative.h:119–127`.
- Ownership: `pccontrol/Image.xm:93–98,540–562`; `pccontrol/TLinkautoJSRuntime.mm:1188–1192`; `stream-app/streamd/TLinkFrameStore.inc:3–112`; TS `POCSocketServer.mm:4535–4550`.
- Runtime selection/timeout: `pccontrol/TLinkautoJSRuntime.mm:903–960,1014–1039`; `pccontrol/jsruntime/TLinkJSRuntimeCore.mm:548–557`; helper `TLinkJSHelperServer.mm:430–431,1018`. Helper mặc định timeout manifest 10s, cap 5 phút; RPC thường 5s, zoom 7s.

## 3. Public API v2

### 3.1. Chỉ một naming scheme, không alias

Các tên dưới đây là **đề xuất contract**, chưa tồn tại ở HEAD audit. Chốt chi tiết trong phase S0.

| Group | API canonical dự kiến | Phạm vi |
|---|---|---|
| runtime | device.runtime.info(), capabilities(), require(), shouldStop() | Context, capability, preflight, cancel |
| time | device.sleep(ms) | Một đơn vị ms |
| touch | device.touch.tap(), swipe(), longPress(), gesture(), batch() | Typed input |
| screen | device.screen.size(), capture(), screenshot(), geometry(), describe() | Core size/capture; Rich geometry/describe |
| image | device.image.open() | Bundle asset, image handle |
| frame/image | handle.pickColor(), findColor(), matchImage(), crop(), ocr(), close() | Bounded owned object |
| app | device.app.frontmost(), state(), info(), list(), running(), open() | Query và capability launch riêng |
| ui | device.ui.snapshot(), find(), at(), tap() | AX context and selector verification |
| wait | device.wait.until(), app(), color(), image(), text(), element(), elementGone() | Bounded shared utility |
| storage | device.storage.readText(), writeText(), readJSON(), writeJSON(), open(), exists(), remove() | Bundle-local |
| system | device.system.info(), battery(), status() | Read-only |
| settings | device.settings.read() | Read-only, không setter mới |
| feedback | device.feedback.toast(), alert(), dialog() | Queued vs completed rõ |
| extensions | device.clipboard.*, device.connectivity.*, device.scheduler.*, device.vpn.*, device.admin.* | Có gate riêng, không Core mặc định |

Không duy trì đồng thời `device.tap()`, `device.touch.tap()` và `device.task(62,...)`.

Global chuẩn: `console.log/info/warn/error` và một `require()` bundle-local. Không cần global sleep, manifest, include hoặc facade `TLinkauto` trùng lặp. Manifest/context đọc qua runtime snapshot. Shared helpers nằm dưới group đúng chức năng.

Giữ JSC synchronous execution model để workflow tuần tự và outcome rõ. Không chuyển toàn bộ sang Promise nếu chưa có use case async cụ thể.

### 3.2. Typed contract

Touch nhận structured input, ví dụ `device.touch.tap({x, y, durationMs})`. All durations/timeouts/intervals là milliseconds. Không NaN, infinity, âm, overflow hay silently coerce thành 0.

Native pixels cho touch/frame/image/color. AX UI points có coordinate provenance riêng. Không tự đổi theo orientation hoặc suy đoán phép map khi geometry không hỗ trợ.

Result:

```js
{ ok: true, code: "ok", value: { /* typed fields */ } }

{
  ok: false,
  code: "unsupported",
  error: "Backend not available",
  retryable: false
}
```

Stable codes: invalid_argument, unsupported, permission_denied, license_required, busy, cancelled, timeout, outcome_uncertain, not_found, expired, owner_mismatch, context_changed, output_limit, backend_unavailable.

Không expose raw/parts/legacy task payload trong JS v2. Native expected failure thành typed Result; programming error hoặc invalid startup contract có thể throw, không nuốt lỗi. ACK/queued không đồng nghĩa effect completed. Không retry thao tác khi outcome chưa rõ.

### 3.3. Ví dụ một script trên cả hai nền tảng

```js
if (typeof device === "undefined" || !device.runtime ||
    device.runtime.apiVersion !== 2) {
  throw new Error("PTIOS JavaScript API v2 is required");
}

function must(result) {
  if (!result || !result.ok)
    throw new Error((result && result.code) || "operation_failed");
  return result.value;
}

must(device.runtime.require([
  "screen.capture",
  "frame.pickColor"
]));

var frame = must(device.screen.capture({
  format: "bgra",
  ttlMs: 1000
}));

try {
  var point = { x: 40, y: 40, space: "native-pixels" };
  var pixel = must(frame.pickColor(point));
  console.log("Observed marker:", pixel);
} finally {
  frame.close();
}
```

Đây là minh họa contract proposed, không phải script đang chạy được tại HEAD audit.

Frame/Image/File handles là opaque native-backed object với close() và metadata read-only. Không lộ arbitrary native ID như cơ chế cấp quyền. Binding native pin owner/session/run/generation, từ chối expired/foreign/stale. Cleanup tự động trên stop/exception/terminal, chỉ đụng tới tài nguyên caller sở hữu.

### 3.4. Một bundle v2 cho cả Rootfull và TrollStore

```text
Demo.tl/
├── manifest.json
├── info.plist       (chỉ nếu UI/loader còn cần metadata hiển thị)
├── main.js
├── lib/
│   ├── workflow.js
│   └── utils.js
├── assets/
└── storage/
```

```json
{
  "name": "Demo",
  "runtime": "javascriptcore",
  "apiVersion": 2,
  "entry": "main.js",
  "coordinateSpace": "native-pixels",
  "execution": "auto",
  "profile": "core",
  "requiredCapabilities": [
    "screen.capture",
    "frame.pickColor"
  ],
  "optionalCapabilities": [
    "ocr.tesseract",
    "ui.find"
  ]
}
```

- Rootfull sửa điều kiện chỉ chấp nhận version 1; TS không ignore version; helper cũng validate v2.
- Một entry truth: manifest. Nếu UI Root còn cần info.plist.Entry thì generator derive cùng value; mismatch bị reject, không có hai entry khác nhau.
- Validate entry, manifest, size, schema trước evaluate; không default main.js khi manifest v2 invalid.
- Module loader JS/JSON bundle-local; strict UTF-8, size limits, descriptor/path containment chống symlink/race; không external network require hoặc node_modules ngoài bundle.
- Context/module cache/handles mới cho từng run. Không leak module state sang run sau.
- Guard đầu main minh họa phía trên còn bảo đảm bản TS cũ bỏ qua apiVersion cũng dừng trước thao tác.
- Không duy trì loader JS v1 production chỉ vì example. Các RAW hoặc thành phần external độc lập là scope audit khác.

Execution auto dùng policy thiết bị/runtime hiện hành. Có thể hỗ trợ explicit native (Root in-process hoặc TS streamd) và helper (chỉ Rootfull khi config/license/allowlist cho phép). Manifest không cấp quyền helper. Explicit helper thiếu feature → fail trước evaluate; không tự chuyển sang runtime quyền lớn hơn. Không replay khi start acknowledgement mất và script có thể đã chạy.

## 4. Phân tầng capability và quyền

### Core — ưu tiên phát hành

- Runtime/preflight/cancel; module/console/sleep; storage/FileHandle.
- Exact touch tap/swipe/gesture/batch với ms rõ.
- Capture/screenshot trong scope, stored-frame color/image/owned-resource lifetime.
- Read-only app state/info và device/battery/screen size.
- Smart Wait predicate/visual trên capability hỗ trợ.

Core không bằng cả 75 common names, vì một số names hiện có nhưng quyền hoặc backend không tương đương. Chọn required behavior đã xác minh.

### Rich — mở dần sau Core

Stored-frame Tesseract OCR; G1 geometry/D1 describeScreen; AX snapshot/find/at/tap với context verification; S1 systemStatus; S2a settings read-only; A2 partial running apps; Smart Wait element; optional zoom/visual feedback.

Helper chỉ expose subset mới sau review chính xác owner/auth/deadline. Không dùng raw-task tunnel để "đồng nhất" helper.

### Extensions — giữ quyền hiện hành

Shell, app kill/clear, hardware keys, keyboard/clipboard content, connectivity setters, scheduler writes, VPN profile/control, respring, tap macro và settings mutation candidate không tự động Core. Có thể tổ chức lại namespace rõ ràng, không cấp thêm quyền.

Giữ các giới hạn source hiện tại:

- Settings read-only; production mutation gate đóng. Absolute volume, rotation lock, auto brightness, timezone unsupported nếu không có provider.
- Running apps partial; exact canHandleURL provider chưa có, không launch app để dò.
- Clipboard metadata local contract chưa có trusted foreground access, không acquire clipboard. Không bật đọc clipboard nội dung mới.
- TrollStore keyboard visibility/global SpringBoard touch indicator unsupported; boot wake best-effort.
- Geometry UI mapping và DescribeScreen OCR boxes/inline image unsupported; AX/zoom/Vision cần actual qualification.
- Helper admin mặc định false; raw task bị chặn. Không mở policy để đạt parity.

Nguồn: `shared/TLinkAppQueriesBindings.h`, `TLinkAppQueriesDarwin.mm`, `TLinkClipboardMetadataBindings.h`, `TLinkDeviceSettingsNative.h`, `TLinkSettingMutationNative.mm`, `TLinkScreenGeometryNative.h`, `TLinkScreenDescribeNative.h`. Gate helper: `pccontrol/TLinkautoJSRuntime.mm:110–190`.

### Capability registry

```json
{
  "contractVersion": 2,
  "runtime": "trollstore",
  "execution": "native",
  "features": {
    "clipboard.metadata": {
      "apiAvailable": true,
      "backendAvailable": false,
      "authorized": false,
      "qualification": "not_run",
      "reason": "no_trusted_foreground_metadata_context"
    }
  }
}
```

Registry phân biệt method present/backend available/currently authorized/device-qualified. Required absent → fail trước effect; optional absent → unsupported rõ reason; không fake PASS. Không probe privileged effect để khám phá capability. Manifest không phải grant; native gate vẫn phải kiểm tra license và policy tại admission/while running, kể cả revoke.

## 5. Tối ưu cấu trúc và đường nóng

### 5.1. Shared contract/bootstrap

File mới đề xuất, chốt naming trong S0:

```text
shared/jsruntime/TLinkJSContract.def
shared/jsruntime/TLinkJSContract.h/.mm
shared/jsruntime/TLinkJSSDKBootstrap.h/.mm
shared/jsruntime/TLinkJSModuleLoader.h/.mm
shared/jsruntime/TLinkJSManifest.h/.mm
shared/jsruntime/TLinkJSRunContext.h/.mm
shared/jsruntime/TLinkJSCapabilities.h/.mm
shared/jsruntime/TLinkJSResources.h/.mm
```

- Registry duy nhất cho operation ID, canonical name, typed args/options, response/error schema, capability, permission category, deadline và owner scope. Derive binding map, docs, static coverage; không copy 100+ signatures rồi tự định nghĩa default ở mỗi backend.
- Install method tree một lần per JSContext. Operation có mapping cố định; không scan method strings và shape động hoặc tạo object lớn mỗi hot call.
- Shared JS utilities chỉ làm composition cần thiết; native chịu trách nhiệm access validation, admission, lifecycle/stop. Console sink vẫn riêng, giữ quota/redaction/retention.
- Native FileHandle dùng chung hiện có: 32 handles, 512KiB/transfer, UTF-8/base64/line/seek/tell/flush/close. Không viết một filesystem API native thứ hai. Shared bundle resolver có cap cho simple text/JSON và module.
- Không làm lại license, event channel, capture, H.264, AX, OCR, task dispatcher hoặc scheduler đã tối ưu trong các tranche trước.

### 5.2. Direct native fast path

Rootfull đã có typed bridge, reuse:

```text
pccontrol/jsruntime/TLinkInProcessNativeBridge.mm
pccontrol/jsruntime/TLinkJSNativeRequest.mm
pccontrol/jsruntime/TLinkJSNativeResponse.mm
pccontrol/TLinkautoJSRuntime.mm
pccontrol/Task.xm
pccontrol/Image.xm
shared/TLinkNativeTouch*.h
shared/TLinkNativeFrame*.h
shared/TLinkFrameLifecycle.h
shared/TLinkNativeBudget.h
```

TrollStore hiện nhiều JS wrapper tạo legacy task string, gọi TaskLine và parse string result. Đây là phần có cơ hội bỏ conversion nhiều nhất.

```text
stream-app/streamd/POCSocketServer.mm
stream-app/streamd/TLinkFrameStore.inc
stream-app/streamd/TLinkFrameOCR.inc
stream-app/streamd/TouchProfileTask.inc
stream-app/streamd/TLinkScriptNativeBridge.h/.mm  (đề xuất tách)
```

Tách từng typed operation có fixture, không chia lại file POCSocketServer hơn 11k dòng một lần:

1. Native operation nhận typed data, trả result/value trực tiếp.
2. JS v2 gọi trực tiếp operation trong đúng runtime owner/context.
3. External task adapter gọi operation phù hợp và serialize wire theo contract legacy hiện tại.
4. Nếu một task external cần behavior legacy riêng, giữ behavior đó ở wire adapter; không ép external theo v2.

Không thêm IPC roundtrip hoặc stringify JSON/base64/text cho hot JS calls. Capture/frame/image giữ native buffer, JS nhận opaque handle nhỏ; color/OCR/match truy vấn đúng frame. Lazily prepare BGRA/gray representation, reuse shared storage/compute gate, tránh copy không cần thiết.

Helper có RPC boundary bắt buộc: giữ một RPC/operation hoặc batch, native allowlist/replay/session ID/deadline. Không chia typed batch thành N RPC, không mở raw task tunnel để giảm latency.

### 5.3. Ownership và frame/storage hiệu năng

Root max frame 3, TS max 4, cả hai max images 64; default TTL 1000ms/hard 5000ms. Portable cap không hứa vượt nhỏ nhất, script thường chỉ giữ một frame.

- Frame, image, file handle native owner-bound; JS chỉ cầm opaque object, close theo identity/run/generation.
- Match/ocr dựa trên frame retained đúng ID. Không fallback recapture khi frame stale.
- Không release-all toàn cục trong SDK v2. Stop/exception/license revoke cleanup của đúng caller, không tài nguyên phiên khác.
- Không copy full image vào JS. Reuse một frame cho nhiều query, typed batch.
- Descriptor-bounded module/storage reader; no symlink escape/races; strict regular files, bounded caps, no filesystem auto-discovery.
- Bộ simple text/JSON cap 512KiB theo contract nhỏ nhất; dữ liệu lớn dùng FileHandle chunking đã có.

Nguồn frame limits/TTL: `pccontrol/Image.xm:93–98` và `stream-app/streamd/TLinkFrameStore.inc:3–112`. FileHandle: `shared/TLinkJSFileHandle.mm`.

### 5.4. Retirement có kiểm soát

| Legacy JS surface | Canonical v2 |
|---|---|
| task/taskResult/runTask | Named typed operation, không generic raw JS task trong Core |
| device.log, global sleep, usleep | console, device.sleep(ms) |
| defaultScreenshotPath/screenshot/screenshotTo alias | screen.screenshot scoped canonical |
| releaseAllFrames/releaseOwnedFrames/releaseFrame ID public | Owned handle.close() |
| frame* helpers trùng | FrameHandle methods typed |
| keyboardTask/connectivityTask/pathTask generic | Named operations có capability, hoặc không expose |
| TLinkauto helper facade/include | device duy nhất, shared require/wait |
| Hai module loaders / console formatter lặp | Shared bootstrap |
| Global vpnconf | Optional device.vpn extension đúng scope/gate, hoặc chưa expose |

Xóa JS alias khi phase đã migrate example và traced caller chứng minh không production consumer. Không xóa native function còn được external task, UI, scheduler, helper/service sử dụng.

**Điều không thuộc scope retirement:** POCSocketServer, task10–81/90–99 wire trong TS, Root task parser, TCP/WS remote bridge, H.264 ports, IPC, controller Python/TypeScript/WebTango, RAW playback, security/permission/license contracts và native optimizations. Nếu muốn retire Python/controller/transport về sau, audit độc lập và version protocol riêng.

---

## 6. Rollout clean-break theo vertical tranche

### S0 — Contract freeze và consumer audit (0,5–1 ngày)

Files:

```text
docs/js-sdk-v2-contract.md
shared/jsruntime/TLinkJSContract.def
test/js-sdk-v2-baseline.json
scripts/check-js-sdk-contract.mjs
```

- Map 103/113/75 names đến canonical capability, extension hoặc retire-candidate.
- Phân loại JS binding, native provider, external wire, UI/service/helper consumers.
- Chốt schema/naming, timing, coords, result, ownership; freeze external wire, safety/native regression, **không freeze JS v1 compatibility**.
- Audit call graph/oracle trước xóa aliases.
- Existing 108 checkers là baseline tại source audit; nếu HEAD thay đổi, cập nhật.

**Exit:** 100% native names mapped đến destination hoặc retirement reason; external interface retain list; contract version/permission rõ, no raw-task expansion.

### S1 — Shared runtime core và strict bundle v2 (1–1,5 ngày)

Files:

```text
shared/jsruntime/TLinkJSSDKBootstrap.h/.mm
shared/jsruntime/TLinkJSModuleLoader.h/.mm
shared/jsruntime/TLinkJSManifest.h/.mm
shared/jsruntime/TLinkJSRunContext.h/.mm
pccontrol/ScriptPlayer.xm
pccontrol/jsruntime/TLinkJSRuntimeCore.mm
pccontrol/TLinkautoJSRuntime.mm
tlinkauto-jsd/TLinkJSHelperServer.mm
stream-app/streamd/POCSocketServer.mm
stream-app/app/ScriptsViewController.mm
```

- Shared bootstrap tại ba actual runners; one canonical device tree.
- Version 2 manifest, strict entry, required capability preflight, global console và module loader một bản.
- Context per run, bounded file read, no escape/symlink/race. Generator same project format.
- Remove duplicated legacy preludes sau verify.
- Unified sleep ms, cooperative cancellation; root/helper JSC watchdog truthful, TS hard-stop capability chỉ sau actual qualification.

**Exit:** một bundle JS/JSON modules/cache/Unicode chạy trên ba actual JSCore context; malformed/unsupported manifest fail trước effects; no new permission; không giữ v1 compatibility facade.

### S2 — Typed direct touch, app/device và result (1,5–2,5 ngày)

Files:

```text
shared/jsruntime/TLinkJSContract.h/.mm
shared/TLinkNativeTouchRequest.h
shared/TLinkNativeTouchInput.h
pccontrol/jsruntime/TLinkInProcessNativeBridge.mm
pccontrol/jsruntime/TLinkautoDeviceBridge.h
pccontrol/Task.xm
stream-app/streamd/TLinkScriptNativeBridge.h/.mm
stream-app/streamd/POCSocketServer.mm
tlinkauto-jsd/TLinkJSHelperServer.mm
```

- Typed tap/swipe/longPress/gesture/batch explicit ms, valid coordinates.
- Direct typed call TrollStore, remove JS stringify/parse loop hot path.
- Typed read-only app/device fields; standardized result/errors/admission.
- Deadline/cancel/outcome uncertain, no automatic action replay.
- Existing external task/wire behavior remains; migrate corresponding JS examples rồi retire orphan wrapper.

**Exit:** 1/10/20/21/100/300/1000ms same intended duration; invalid NaN/overflow/negative fail before dispatch; typed batch validates trước effect; no additional RPC or duplicate effect; external TCP fixtures unchanged.

### S3 — Owned handles, capture/vision/storage Core (1,5–2,5 ngày)

Files:

```text
shared/jsruntime/TLinkJSResources.h/.mm
shared/TLinkFrameLifecycle.h
shared/TLinkNativeFrameCapture.h
shared/TLinkNativeFrameRelease.h
shared/TLinkOCRFrameTransport.h
shared/TLinkJSFileHandle.mm
pccontrol/Image.xm
pccontrol/jsruntime/TLinkInProcessNativeBridge.mm
pccontrol/TLinkautoJSRuntime.mm
stream-app/streamd/TLinkFrameStore.inc
stream-app/streamd/TLinkScriptNativeBridge.h/.mm
stream-app/streamd/TLinkFrameOCR.inc
```

- Native run-owned Frame/Image/FileHandle objects. No global release in v2.
- Typed screenshot/frame/color/image, stored-frame OCR where capability available, bounded storage/FileHandle.
- Reuse retained frame, avoid pixel transfer/copy. TTL, owner, generation and native budget.
- Cleanup correct on close/stop/timeout/exception/revoke. Shared wait predicate/visual, bounded.
- Migrate screenshot/color/image/storage demos rồi retire duplicate JS wrapper.

**Exit:** same physical/native pixel fixture expected color/image, stale/foreign handles fail, no silent recapture, no global resource release, all owned handles zero at terminal, storage bounded to project.

### S4 — Capability registry + Rich subset đã chứng minh (1–2 ngày)

Files:

```text
shared/jsruntime/TLinkJSCapabilities.h/.mm
shared/TLinkSmartWaitPrelude.h
shared/TLinkScreenGeometryNative.h
shared/TLinkScreenDescribeNative.h
shared/TLinkAppQueriesBindings.h
shared/TLinkClipboardMetadataBindings.h
pccontrol/jsruntime/TLinkInProcessNativeBridge.mm
pccontrol/TLinkautoJSRuntime.mm
stream-app/streamd/TLinkScriptNativeBridge.h/.mm
tlinkauto-jsd/TLinkJSHelperServer.mm
```

- Capability truthfulness và optional availability.
- Reuse actual geometry/describe/AX/system/settings/app-query/OCR adapters theo scope.
- Helper Rich expansion từng operation qua audit riêng (khoảng 2–4 ngày tiếp nếu có đủ authorization/provider); không phụ thuộc để phát hành Core.
- Không bật settings mutation, clipboard metadata access chưa qualified, raw-task helper hoặc quyền mới.
- De-dup orphan aliases/prelude từng group đã verified, giữ independent backend.

**Exit:** required capability thiếu reject trước evaluation; optional báo unsupported reason; device-qualified flags không tự bật; helper gate không hồi quy.

### S5 — Common examples, full regression và Q2/Q3 readiness (1–2 ngày source/test wiring)

Files đề xuất:

```text
Examples-JavaScript-v2/                  (canonical suite, chốt path trong S0)
test/fixtures/js-sdk-v2/
test/js-sdk-v2-contract-test.mjs
test/js-sdk-v2-runtime-test.mm
test/js-sdk-v2-helper-policy-test.mm
scripts/check-js-sdk-contract.mjs
scripts/check-js-sdk-runtime.mjs
docs/js-sdk-v2-qualification.md
.github/workflows/build.yml
.github/workflows/stream-app.yml
```

Thay bộ **example JavaScript** bằng v2; đóng gói Root/TS từ một nguồn canonical. Không xóa example RAW/Python vì lý do JS v1.

Demo suite: runtime/module; storage/FileHandle; touch/timing/batch; capture/color/image; stored-frame OCR A/B; wait; errors/capability deny; cancellation/ownership. Helper Core suite admin=false.

**Exit:** examples v2 no legacy alias; full portable regression, actual Apple JSC/Foundation/native checks, exact-SHA Root/TrollStore observe/enforced build; device Q3 TBD riêng nếu chưa thử lab.

---

## 7. Hiệu năng và acceptance

### Performance proposal

| Metric | Tiêu chí |
|---|---|
| Root in-process / TS local calls | Không thêm IPC; không tăng native dispatch |
| TS touch/color/frame v2 | Direct operation, không serialize legacy string rồi parse response, chứng minh counters/test |
| Native frame/image | Không chuyển full pixel buffer qua JS/RPC; handle nhỏ |
| Helper | Một RPC/operation hoặc batch, không N-RPC expansion; giữ replay/deadline |
| Bootstrap/module | Tạo binding tree/module cache một lần per run, console/prelude không duplicate |
| p95 facade overhead | Target không hồi quy vượt max(1ms, 10% baseline), đo matched runtime/device trước chốt |
| TS improvement | p50/p95/p99 old-vs-new cùng device, settings và ROI; không hứa tỉ lệ trước benchmark |
| Memory/resources | RSS/footprint, handle counts, zero owned leak sau 20 vòng; giữ native caps |

Không bỏ authorization/validation/cleanup để giảm latency. Không reuse cache qua session/run sai owner. Không tuyên bố native device performance dựa vào Node fixture.

### Điều kiện Core hoàn thành

1. Một artifact .tl có cùng SHA-256 chạy Rootfull native và TrollStore; helper Core cùng artifact khi được phép.
2. Required cases 100% PASS trên runtime/profile tuyên bố; optional UNSUPPORTED/GATED/NOT RUN ghi riêng.
3. apiVersion=2 preflight trước effect; manifest malformed/missing/version mismatch fail.
4. Module/storage bundle-only bounded, safe descriptor/identity, strict JSON/UTF-8.
5. Duration ms và coordinate schema đúng; invalid input rejected trước dispatch.
6. Helper admin=false baseline, raw RPC không mở, license/per-capability gates giữ.
7. Stop/timeout không action replay; cleanup owned, no stuck fingers; outcome uncertain ghi rõ.
8. Expired/stale/foreign handle không thao tác được; 20 vòng demo không owned leakage.
9. External TCP/controller/wire/RAW regressions còn PASS; không thay permission/entitlement do migration.
10. Examples chỉ dùng canonical namespace v2; JS v1 aliases orphan đã retire có evidence, không thêm facade thứ hai.
11. Actual Apple/device evidence theo exact SHA, không coi Windows/compile là device PASS.
12. Q0/Q1/Q2 và Q3 tách biệt, không promote nếu còn thiếu evidence.

### Test matrix

| Gate | Environment | Kiểm tra |
|---|---|---|
| Q0 | Windows/Linux Node/C++ | Registry, args, units, result, modules, owner/deadline, counters |
| Q1 | macOS Foundation/JSCore | Actual 3 adapter fixtures, strict Clang/sanitizers, watchdog availability |
| Q2 R | Exact-SHA Rootfull observe/enforced + helper package | Packaging, registered API2, example content |
| Q2 TS | Exact-SHA TrollStore observe/enforced + TestHost artifact | Package & metadata, standalone TestHost |
| Q3 R native | Authorized iPhone lab | Same bundle, actual ground truth, timing/cleanup |
| Q3 R helper | Authorized iPhone + current helper policy | Same Core, deny, RPC timeout/stop, resource cleanup |
| Q3 TS | Authorized iPhone | Same bundle, actual foreground/background qualification |
| Q3 comparison | Reports đúng SHA | Result, error, timings, resource counts; unsupported vs NOT RUN |

Existing local checker reuse:

```sh
node scripts/check-smart-wait-v1.mjs
node scripts/check-touch-profile-safety.mjs
node scripts/check-file-handle-safety.mjs
node scripts/check-frame-vision-safety.mjs
node scripts/check-helper-config-safety.mjs
node scripts/check-helper-replay-safety.mjs
node scripts/check-helper-transport-safety.mjs
node scripts/check-native-budget-safety.mjs
node scripts/check-testhost-qualification.mjs
node scripts/run-apple-native-diagnostics.mjs --list
```

New proposed checkers:

```sh
node scripts/check-js-sdk-contract.mjs
node scripts/check-js-sdk-runtime.mjs
```

Baseline audit có 108 existing independent checkers; nếu đăng ký thêm, cập nhật manifest count rõ, không giảm test để qua CI. Không có lệnh nào được chạy trong lượt lập kế hoạch.

Device-only harness ở `docs/helper-runtime-test-checklist.md`: chỉ khi đã được cấp quyền lab, và không thay thế test actual Rootfull ScriptPlayer. Dùng existing TestHost builder/reviewer/report tooling trước qualification. Không tự cài app, bật admin/shell, điền credentials, thay clipboard thật hoặc production settings.

## 8. Dự báo tiến độ

Đây là **ước tính kỹ thuật**, không phải thời gian đã cam kết:

| Tranche | Thời gian |
|---|---:|
| S0 — Contract và consumer mapping | 0,5–1 ngày |
| S1 — Shared runtime/bundle | 1–1,5 ngày |
| S2 — Typed touch/app/direct path | 1,5–2,5 ngày |
| S3 — Owned resources/vision Core | 1,5–2,5 ngày |
| S4 — Capability và subset Rich proven | 1–2 ngày |
| S5 — Common examples/regression/build wiring | 1–2 ngày |
| Q3 — Device matrix nếu đủ lab/runner | 1–3 ngày tiếp theo |

**MVP Core source:** khoảng 4,5–7,5 ngày theo thứ tự S0–S3; khoảng 4–6 ngày nếu có phần việc độc lập chạy song song thành công. **Core hoàn chỉnh source + test/build readiness:** khoảng 6,5–11,5 ngày nếu thực hiện tuần tự S0–S5, sau đó actual Q3. Clean-break giảm gánh nặng giữ facade cũ nhưng TrollStore typed hot path, ownership và Apple qualification vẫn phải làm thật. Rich/helper optional extension thêm khoảng 2–4 ngày tùy provider và quyền; unsupported không có thời hạn giả định.

Có thể làm parallel S1 module/storage và một phần S2 typed preparation qua registry chung; không cùng sửa central task/owner file nếu chưa phân công rõ. Merge checkpoint có review/test, không chạy demo bằng cách giảm gate.

**Thứ tự khuyến nghị: S0 → S1 → S2 → S3 → S4 → S5 → actual device qualification.**

Kết luận: không cần gánh hai bộ API, nhưng cũng không nên bỏ những native foundation đã tối ưu. Thiết kế v2 sạch ở JS bootstrap, direct typed binding và resource contract. Dùng một bộ example mới trên cả Rootfull/TrollStore, helper least privilege. Đích cuối là cùng script hoàn thành đúng ground truth và đo được hiệu năng, không phải cố đủ 113 tên method.

External TCP/controller/Python/TS vẫn là phạm vi độc lập. Chỉ retire khi có audit và quyết định riêng, không suy ra từ việc hiện không có scripts JS cũ.
