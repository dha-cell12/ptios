# TLink TestHost

Current SDK v2 script observations are in `Qualification-JavaScript-v2/`.
The seven historical v1 JS companions have been removed from this directory
and retained only as test data in `test/fixtures/legacy-js-v1/testhost/`.
The native TestHost state protocol is independent of JavaScript API versions.
See [SDK v2 test runbook](../docs/sdk-v2-test-runbook.md) for the executable matrix.

App qualification riêng của ptios, bundle `com.tlinkauto.testhost`, iOS 14+, iPhone/iPad. Dùng UIKit scene/AX công khai, không daemon, mạng, URL scheme, private entitlement hoặc permission manifest mới. Không được embed vào StreamControl production.

Source đã triển khai; **Apple build/package và iPhone thực chưa chạy** trên host Windows. Không xem Q0/fake runner là bằng chứng app hoạt động trên device, và không tự nâng A1 lên VERIFIED.

## App và ground truth

Các nút Controls/Gestures/Vision đổi trang. Reset đưa counter/text/scroll/marker về baseline, vô hiệu delayed callback cũ; reset **không giả vờ nhả finger đang giữ trên pad**. Release input trước khi chuyển trang. App hỗ trợ khai báo bốn orientation; orientation thực đọc từ UIWindowScene, không suy từ aspect ratio. Thiết bị/OS có thể hạn chế orientation; cần chạy matrix thực.

AX identifier bắt đầu `tlink.testhost.`. Element `state` có accessibility value JSON `tlink_testhost_state_v1`: generation/revision, counter, text fixture, delayed state, scroll/drop/touch counters, FRAME A/B, rect UIKit point của các vùng, window scale/orientation, iOS và TestHost build SHA/dirty. Đây là state của chính app; không lấy status trả về từ automation để tạo ground truth. JSON được đọc trên main owner; không có debug endpoint production.

Các identifier chính: `reset`, `controls`, `gestures`, `vision`, `increment`, `counter`, `input`, `unicode`, `copy`, `restore`, `delay`, `hideDelay`, `delayed`, `list`, `touchpad`, `drag`, `drop`, `marker`, `toggleFrame`, `color`, `template`. Màu marker là sRGB (224,32,32); template là lưới bất đối xứng cố định 8×8; OCR marker là chữ đen FRAME A/B trên nền trắng.

## Build và package trên macOS/Xcode

Từ repository root:

```sh
python3 scripts/build_tlink_testhost.py --sdk iphoneos
python3 scripts/build_tlink_testhost.py --sdk iphonesimulator
```

Kết quả nằm trong `test-host/build/<sdk>/`: IPA device hoặc ZIP simulator với `Payload/TLinkTestHost.app`, cùng `TestHostBuildInfo.json`. Build dùng SDK Xcode hiện có, arm64 device, architecture của host cho simulator, minimum iOS 14. Không tải SDK/Theos hay tự install/launch app. Info manifest có source SHA, dirty, SDK/architecture và `device_verified=false`.

Mặc định ký ad-hoc, không entitlement/provisioning profile. IPA này cần môi trường cài phù hợp (ví dụ test device TrollStore/jailbreak); cài developer trên iOS thường cần provisioning/signing riêng được cấp phép. `--sign-identity` chỉ chọn signing identity, không tự tạo provisioning hoặc quyền. Simulator ZIP có thể giải nén và cài bằng công cụ Xcode khi được phép; không dùng simulator để nghiệm thu private backend/TrollStore hay Q3 iPhone.

Workflow `.github/workflows/test-host.yml` là **workflow_dispatch riêng**, tạo artifacts device/simulator sau Q0. Chưa dispatch trong batch này; không thay production workflow/package.

## SDK v2 lab-only read-only observation companions (S5f/g/h)

Separate DeviceSettings/SystemStatus/AppQueries/ScreenGeometry/DescribeScreen/DescribeScreenOCR API v2 projects are prepared offline from `Qualification-JavaScript-v2/`; nothing is automatically installed, imported, run or packaged. The exact typed observation is saved with create-exclusive storage into a fresh manually provisioned project. Review exported reports locally; a valid report remains PARTIAL and is not independent device/Q3 evidence. AppQueries preserves counts only without identities or URL/foreground inference; ScreenGeometry covers only live display, not stored frame/AX/rotation mapping. The two DescribeScreen profiles perform one private frame capture only on an authorized controlled non-sensitive lab screen, one without OCR and one explicitly requiring OCR on a fixed 64x32 ROI. Report is metadata-only; no OCR text or pixels, no app/AX actions/ground truth, and no marker comparison. Keep all seven historical v1 companions for their distinct existing qualification. See [S5f settings/status](../docs/js-sdk-v2-s5-testhost-observations.md), [S5g app/geometry](../docs/js-sdk-v2-s5-app-geometry-observations.md) and [S5h describe](../docs/js-sdk-v2-s5-describe-observations.md).

The S5i unavailable-capability component check runs as part of Q0. Across Rootfull native/helper and TrollStore native it verifies that AX/element waits, clipboard metadata, and other unmigrated SDK v2 operations remain unsupported without any legacy AX or pasteboard call. No new lab scripts/device effects or substitute ground truth for SmartWait/ClipboardInfo. See [S5i](../docs/js-sdk-v2-s5-negative-capability-qualification.md).

The [S5j offline candidate preflight](../docs/js-sdk-v2-s5-qualification-preflight.md) validates a clean exact-SHA checkout, explicit pristine lab/helper input copies, package resource inventory and optional exported helper smoke summary without building/running/importing anything. It cannot verify actual Apple/package/device qualification.

## Offline qualification evidence review

The external BuildInfo sidecar now also records the finished archive byte
length, filename and SHA-256. Use the matching IPA/ZIP, sidecar and independent
full candidate SHA with `scripts/review_tlink_testhost.py` on Windows/macOS/Linux.
This checks consistency only, never installs/launches and cannot verify a
device or release. The standard runner now also records its requested run
plan for offline completeness checking; legacy reports without it remain
historical. See [exact commands and Q2/Q3 checklist](../docs/icli-qualification-evidence-preflight.md).

## S2b2 — target brightness candidate riêng, thao tác thủ công

Target này **có thể đổi brightness của thiết bị lab khi người vận hành xác nhận
trên UI**. Không cài/chạy tự động. TestHost mặc định không có panel này; Root và
streamd vẫn giữ production write gate false, không thêm JS/task setter.

Chỉ build trên macOS/Xcode khi cần target riêng:

```sh
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphoneos
python3 scripts/build_tlink_testhost.py --settings-candidate --sdk iphonesimulator
```

Kết quả nằm ở `test-host/build/settings-candidate/<sdk>/`, executable/app
`TLinkSettingsCandidate`, bundle `com.tlinkauto.testhost.settingscandidate`,
display name **Settings LAB CANDIDATE**. Artifact là `TLinkSettingsCandidate.ipa`
hoặc `TLinkSettingsCandidate-simulator.zip`; không ghi đè artifact mặc định.
Nếu chỉ định `--output`, builder từ chối dùng chung thư mục đã ghi metadata
của variant khác; hãy giữ output riêng cho TestHost mặc định và candidate.
Build manifest có variant, SDK, SHA/dirty và hash source native/copy; vẫn
`installed:false`, `device_verified:false`, `production_write_supported:false`.
Workflow TestHost chỉ build thêm target này nếu input `settings_candidate`
được chọn; mặc định false. Không workflow nào được dispatch trong đợt này.

Panel chỉ hoạt động khi bundle/manifest đúng variant, foreground trên primary
display và người vận hành đã bật xác nhận được phép dùng thiết bị lab. Capture
snapshot chỉ đọc, có xác nhận riêng trước khi thay `latest.json`. Một lần đổi
brightness cần một xác nhận UI khác, với target hiển thị (range UI 0.1–0.9).
App lưu intent journal thành công trước khi gọi candidate; save failure chặn
mutation. Restore là một hành động xác nhận riêng, kiểm tra giá trị đang có với
giá trị cuối mà run sở hữu; original có thể nằm ở biên 0/1 và không bị clamp.

Mất foreground/Control Center sẽ disarm và vô hiệu confirmation cũ; quay lại
không tự rearm hoặc restore. Muốn restore phải cấp xác nhận lại và current
value vẫn phải khớp. Giá trị đổi, outcome không chắc chắn hoặc getter disagreement
được giữ để review, không retry/rollback tự động. `Close run` không đổi setting;
trường hợp còn effect cần người vận hành kiểm tra/khôi phục thủ công phù hợp.
Khởi động lại app không nhận quyền restore từ file cũ. Guard UIScreen không phải
atomic compare/exchange: thay đổi ngoài app trong khe giữa read và write vẫn là
hạn chế phải nghiệm thu, không được hứa loại trừ toàn bộ race.

Report local duy nhất: `Documents/SettingsCandidate/latest.json` trong sandbox,
tối đa 32 KiB. Intent được ghi atomic trước attempt, nhưng không có bảo đảm
fsync/power-loss. Export qua nút UI trước khi bắt đầu run mới (sẽ ghi đè latest).
Report lưu receipt, separate UIKit getter observations và declaration của người
vận hành; declaration/đọc cùng getter không phải physical/OS ground truth độc lập.
Ngay cả restored/read-back matched cũng giữ PARTIAL/device_verified=false,
qualification_complete=false và không nghiệm thu SpringBoard/streamd.

Kiểm tra report đã export cục bộ, không kết nối thiết bị:

```sh
python3 scripts/validate_settings_candidate_report.py exported-report.json
```

Validator không xuất PASS hoặc bật production: kết quả hợp lệ vẫn PARTIAL,
eligible_for_production=false, kèm intent/manual-attention/source-match flags.
Schema, false qualification, ownership/restore/observer contradiction, NaN,
duplicate keys và report quá lớn bị từ chối. Source hash khớp chỉ là metadata
consistency, không xác thực binary/deployment hay thiết bị. Xem
[handoff S2b2](../docs/icli-s2b2-settings-candidate-testhost.md).

## Runner cục bộ và thiết bị

Không có `--host` thì chỉ tạo báo cáo SKIP, không kết nối:

```sh
python scripts/qualify_tlink_testhost.py --output test-host/build/not-run.json
```

Runner tạo thư mục output nếu chưa tồn tại. Runner dùng Python 3.10+, standard library và reuse socket setup/touch encoder/percentile từ benchmark có sẵn. Q0 không cần device:

```sh
node scripts/check-testhost-qualification.mjs
```

Chỉ sau khi người vận hành được phép dùng một **test device riêng**, cài/mở TestHost foreground, không có automation khác giữ finger/frame, có thể chạy:

```sh
python scripts/qualify_tlink_testhost.py --host DEVICE_IP --runtime trollstore \
  --device-authorized --runtime-sha FULL_INSTALLED_RUNTIME_SHA \
  --device-label lab-iphone --iterations 10 --duration 600 --idle-seconds 5 \
  --output test-host/build/device-result.json
```

Rootfull/rootless/roothide dùng `--runtime` tương ứng. Rootless/roothide có thể cùng wire runtime `rootfull`; runner không suy từ đó rằng package đúng. Installed runtime SHA là operator-declared, `runtime_sha_verified=false`; TestHost SHA/dirty được đọc từ app, không dùng làm chứng cứ SHA của streamd. Không tự mở/kill app khác hoặc đổi cấu hình hệ thống. Tất cả tác động lên thiết bị đều nằm sau opt-in; batch triển khai này không chạy lệnh device.

JSON phân biệt PASS/FAIL/SKIP theo case và overall PARTIAL nếu còn SKIP. Mỗi PASS phải có ground truth tương ứng, không chỉ task `ok`. Context incomplete/changed, PID thay, lỗi I/O hoặc uncertain action delivery dừng suite; không replay action. Legacy v0 wire giới hạn request 8192 byte, response 1 MiB, deadline monotonic cho mỗi request và toàn run. Cleanup có allowance riêng 2 giây mỗi thao tác, chỉ UP finger 0/1 và release handle đã nhận; không release all hoặc stop script/session của người khác. Lỗi cleanup làm report FAIL, không coi là đã nhả input.

| Case | Cách kiểm |
|---|---|
| Counter | Native tap qua task 81; counter app tăng đúng một lần. |
| AX/Unicode | Identifier/role/button bounds, fixed Vietnamese/emoji string và value app. |
| Delay/reset | Poll AX ground truth xuất hiện/biến mất; reset khiến delayed work cũ không sửa revision/state. |
| Scroll/drag/multitouch | Task 61 theo wire touch có sẵn; app nhận scroll offset, drop hoặc 2 finger thật; sau UP phải về 0. |
| Runner cancel | Hủy có kiểm soát khi đang giữ hai finger, cleanup UP và đọc lại active touches=0. Đây không phải chứng cứ native script stop. |
| Capture/marker | Frame 66 có kích thước theo window/scale, task 69 đọc đúng màu fixture với tolerance 6. |
| Template | Task 48 lấy template fixture, task 68 tìm đúng vùng trong stored frame; luôn release frame/image. |
| OCR A/B | Capture A, đổi app sang B; task 91 trên frame cũ phải đọc FRAME A, frame mới phải đọc FRAME B. Không fallback recapture. |

### Clipboard opt-in và khôi phục

Case clipboard/input mặc định SKIP. Thêm `--clipboard-authorized` mới chạm clipboard: Copy fixture trong TestHost giữ snapshot original trong memory, runner focus field và dùng **paste task 24/5 hiện có**, rồi kiểm text bằng ground truth. Không dùng task 24/1 ghi đè clipboard qua daemon.

App chỉ nhận snapshot plain text đã biết, tối đa 8 items/64 KiB bytes; format khác/ảnh/rich clipboard bị SKIP trước khi ghi. Không log hoặc đưa original clipboard vào JSON/file. Restore chỉ thực hiện nếu changeCount còn đúng lần ghi của fixture, rồi đọc lại đối chiếu. External change được giữ nguyên và case SKIP; restore không xác minh được thì FAIL. Reset/đi vào background thật cũng thử cleanup guarded; alert/paste permission tạm resign-active không tự restore. Đây là guard best effort giữa các lời gọi public API, không phải atomic compare-and-set với app khác; không chạy trên clipboard quan trọng chưa được phép.

### Smart Wait, stop và orientation

`SmartWait.js` là companion ES5: import bằng UI script hiện có, để TestHost foreground và chạy từ runtime cần qualification. Nó dùng `device.waitForElement`/`waitUntilElementGone` thật và đối chiếu state của app; ghi `qualification/testhost-smart-wait.json` trong script project. Đây là bước thủ công riêng, không task ID/endpoint mới; host runner đánh dấu case này SKIP cho tới khi có evidence riêng. Không start/stop script khác để tạo chứng cứ giả.

Native script-stop/late callback, OCR boxes/emoji recognition, bốn orientation đầy đủ, streamd store charges/CPU/FPS/drops là SKIP có lý do khi transport hiện tại không cung cấp evidence tương ứng. Emoji AX/clipboard round-trip khác OCR emoji glyph recognition; task 91 không hứa boxes. Có thể xoay thiết bị test thủ công và chạy report riêng cho từng orientation; không đổi rotation lock/setting để lách unsupported.

## Soak và giới hạn evidence

`--iterations` 1..1000, `--duration` 5..3600 giây, `--idle-seconds` 0..300. Workload là cùng các case ở bảng, reset trước mỗi nhóm, tuần tự và không retry action. Báo cáo p50/p95/p99 RTT theo task (capture 66, OCR 91, AX 78/81...), latency host từ cleanup UP tới app thấy zero touches, idle before/after và max-observed resident/physical-footprint bytes của **TestHost tự đọc bằng mach_task_info**. Sampled maximum không phải OS high-water peak; không gán memory/CPU của TestHost cho streamd, không áp ngưỡng icli hoặc tự claim gain/performance PASS. Timeout/interruption là failure/cancelled, không tự promotion từ một report.

Q0 dùng state core hiện tại, app observations có kiểm soát, loopback TCP thật và Smart Wait prelude thật. Packaging unit test dùng compiler/sign stub để kiểm assembly; không tạo app Apple thật. UIKit rendering/input/AX/capture/engine và artifact build chỉ có chứng cứ khi chạy đúng candidate trên Apple/device. Q3 của các runtime vẫn outstanding.

## G1 — Screen Geometry v2 companion

`ScreenGeometry.js` là script opt-in riêng, dùng `device.screenGeometry()` trên Root in-process hoặc TrollStore và yêu cầu TestHost đang foreground. Script chỉ đọc AX ground truth/capture, ghi `qualification/testhost-screen-geometry.json` trong project, release đúng frame của nó; không rotate, đổi settings hay tự cài/chạy thiết bị. Helper RPC chưa expose API này, script sẽ báo unsupported qua lỗi rõ ràng.

Chạy thủ công từng orientation thiết bị hỗ trợ (portrait/upside-down/left/right) và ghi runtime, model/iOS, SHA/dirty, viewport orientation/scale, report/artifact. Thực hiện riêng matrix 1x/2x/3x có thể cung cấp và rotation giữa capture/OCR/touch; không suy orientation từ tỷ lệ ảnh. Companion kiểm actual pixel extent, normalized center, snapshot immutability và từ chối UI mapping chưa xác minh. Hiện cả hai backend v2 trả `unknown/unsupported`; case UI marker/rotation parity được ghi SKIP, report **PARTIAL**, `device_verified:false`, `qualification_complete:false`. Chưa được tính là bốn orientation đã hỗ trợ trên iPhone. Core test tổng hợp không thay thế matrix này.

Xem [contract/handoff G1](../docs/icli-g1-screen-geometry-v2.md). Người dùng báo build trước đó PASS ngày 25/12/2026, không kèm SDK/artifact TestHost; không coi xác nhận này là nghiệm thu app hoặc Q3, cũng không áp dụng cho diff G1 mới.

## D1 — Screen Describe companion

`DeviceSettings.js` là companion S2a opt-in cho Root in-process/TrollStore.
Chỉ gọi `device.settings()` và ghi `qualification/testhost-device-settings.json`;
không đổi brightness/volume/rotation lock/Low Power, bật audio session hoặc
thay timezone. Brightness và Low Power là getter observation với provenance;
volume tuyệt đối/rotation lock/auto-brightness/timezone hiện unsupported.
Report giữ PARTIAL/device_verified=false/qualification_complete=false.
Cần người kiểm thử đối chiếu giá trị với nguồn độc lập trên runtime/OS/SHA
được phép; script không tự thao tác thiết lập hay xác nhận Q3.

`DescribeScreen.js` là script opt-in riêng cho Root in-process/TrollStore. Yêu cầu TestHost đang foreground, không có touch đang giữ. Script reset/chuyển Vision, gọi native `device.describeScreen` với OCR/retained frame, kiểm per-component status và binding ID, đổi marker A→B rồi OCR lại **cùng** frame trước TTL. Luôn release đúng handle của nó; không release-all, không thay settings, không cài/chạy thiết bị tự động. Kết quả ghi `qualification/testhost-screen-describe.json` trong project. Helper chưa expose API.

`SystemStatus.js` là companion S1 opt-in cho Root in-process/TrollStore, gọi `device.systemStatus()` và ghi `qualification/testhost-system-status.json`. Chỉ đọc system metrics; không bật battery monitoring, gọi shell, restart service hoặc đổi settings. Byte counts dùng chuỗi thập phân uint64; RAM khả dụng unsupported, peer services/version unknown khi chưa có nguồn quan sát. Script kiểm schema/unit/unknown/privacy, giữ `PARTIAL`, `device_verified=false`, `qualification_complete=false`. Cần người kiểm thử đối chiếu OS/model/RAM/disk/uptime/pin với nguồn độc lập, ghi SHA/runtime/OS và xác nhận không có side effects. Chưa tự chạy trên thiết bị; xem [handoff S1](../docs/icli-s1-system-status.md).

OCR timeout/unavailable/truncated được ghi SKIP/partial, không biến thành PASS toàn bộ. Trả ảnh cũ qua snapshot/geometry, UIKit mapping và atomic UI chưa được nghiệm thu nên report giữ `PARTIAL`, `device_verified:false`, `qualification_complete:false`. TTL 5 giây bắt đầu từ capture; trên thiết bị chậm, lần OCR kiểm chứng thứ hai có thể fail expired, script không recapture để che lỗi. Chạy theo matrix runtime/model/iOS/SHA/orientation được phép, giữ report cùng build artifact; tiếp tục cần Q3 rotation/marker/RSS/latency/cancel/soak thực.

Xem [contract/handoff D1](../docs/icli-d1-screen-describe.md). Chưa có kết quả Apple build hoặc iPhone của diff D1 tại host Windows.

## A2 — App Queries companion, chỉ đọc qua script cục bộ

`AppQueries.js` là companion opt-in cho Root in-process/TrollStore. API mới
`device.listRunningApps({limit: 64})` trả inventory partial với identity được
đối chiếu; thiếu dữ liệu không có nghĩa không có app. Foreground hiện unknown.
`device.canHandleURL('example:', {limit: 1})` chỉ query scheme, không mở app;
provider hiện unsupported/canHandle=null. Helper/raw/remote không expose API này.

Script ghi `qualification/testhost-app-queries.json` chỉ gồm counts/status và
false qualification flags; không lưu bundle names/PIDs/paths hoặc raw inventory.
Không launch/kill app, đổi settings, fallback listBundles hoặc tự chạy trên device.
Report luôn PARTIAL nếu còn qualification thiếu. Q0/Node không thay Apple/device
evidence; cần đối chiếu độc lập trên runtime/OS/SHA và thiết bị được phép.

Xem [handoff A2b2](../docs/icli-a2b2-local-app-query-bindings.md). Source đang
IMPLEMENTED_UNREVIEWED; Apple fixture/build và Q3 chưa được nghiệm thu.

## C1 — Clipboard Info companion, quyền đọc metadata chưa mở

`ClipboardInfo.js` là companion opt-in cho Root in-process/TrollStore. Nó kiểm
capability rồi gọi `device.clipboardInfo()`; context runtime hiện trả
`unsupported`, không acquire pasteboard và không fallback đọc text/ảnh qua
clipboardd. Không có tùy chọn JS để cấp quyền đọc metadata.

Script chỉ ghi status/boolean vào `qualification/testhost-clipboard-info.json`
trong project; không lưu raw reply, type names, counters hoặc nội dung. Report
giữ PARTIAL và các cờ device/independent verification đều false; capability hoặc
dữ liệu trái contract hiện tại làm report FAIL. Không đọc/ghi clipboard hoặc
thực hiện owned-write verification. Helper/raw/remote chưa expose API này.

Xem [handoff C1b](../docs/icli-c1b-local-clipboard-info-binding.md). Q0 cục bộ
không thay thế Foundation/JSCore, Apple build hoặc Q3 privacy/foreground/device;
script chưa được chạy trên thiết bị trong batch này.


## S4g2 local own-app UI readiness panel

The Controls page has a separate **UI readiness (local lab)** button after
the list. Open it and explicitly press **Run local UI checks** on a controlled
TestHost. The provider is an actual in-process own-app UIKit registry bound to
the current scene, checking scoped snapshot/find/point candidate, appearance/
disappearance, secure/private/unknown omission and refused tap. The visible
PASS is local evidence only, not SDK cross-app support or physical Q3. Closing,
backgrounding or context/layout loss revokes the local session; no automatic
execution, transport, clipboard access or input effect. The existing TestHost
builder includes the panel in the ordinary standalone app (not production or
settings candidate). Apple compile-only entry: --sdk iphoneos --syntax-only
or --sdk iphonesimulator --syntax-only. See the
[local provider and operator checklist](../docs/js-sdk-v2-s4g2-local-ui-testhost.md).
