# Q1 — TLinkTestHost / Qualification: handoff

Ngày 25/12/2026. **IMPLEMENTED_UNREVIEWED — APPLE BUILD / DEVICE OUTSTANDING**. Đây là batch TestHost Q1 trong roadmap, khác tên tầng nghiệm thu Q1 Apple fixture.

## Mốc và phạm vi

- Base HEAD `ff56f208c92f015e1d78f099bfa4d131252d954c` trên `codex/consolidate-legacy-implementations`; trước triển khai staged/unstaged/untracked rỗng. Tại handoff: 1 file tracked unstaged (tracker), 14 file untracked; staged rỗng, HEAD không đổi. Lệnh “Tiếp tục triển khai” được thực hiện với batch TestHost độc lập, theo quyền triển khai song song được ghi ở §Q1 của roadmap. Không đánh dấu A0 observe hoặc A1 review/build đã qua gate chỉ vì chuyển sang TestHost.
- Chỉ app/test/runner/build workflow riêng và tracker/handoff. Không sửa production `stream-app/`, `shared/`, `pccontrol/`, JS/wire/task/license/pairing policy. Không commit/push, dispatch/rerun CI, install hoặc chạy trên thiết bị thật.
- Không reuse source icli hoặc thêm dependency upstream. Oracle là contract roadmap, UI-tree/frame/OCR/touch wire ptios và Smart Wait prelude hiện có.

## Candidate

`test-host/main.mm` là app UIKit/UIScene độc lập `com.tlinkauto.testhost`, iOS 14+, iPhone/iPad, không mạng/debug endpoint/URL scheme/private entitlement. Các trang Controls/Gestures/Vision có counter, text field/Vietnamese/emoji, delayed element 500 ms, 30-row scroll list, native pan drag/drop, touch pad nhiều finger, lưới template cố định, màu và FRAME A/B. AX state JSON của chính app công bố actual counters, capture-reference regions/window scale/orientation source, source SHA/dirty, OS và self-process metrics. Ground truth không lấy từ ack của automation. Orientation không suy bằng aspect ratio; bốn orientation mới chỉ được khai báo, chưa nghiệm thu device.

`TLinkTestHostState.h` là C++14 core **được app dùng trực tiếp** cho counter/input/scroll/drop/generation. Reset không xóa active-touch mask khi UIKit còn giữ touch; callback delay cũ bị token/generation fence và không publish state. UI callbacks main-owned; accessor AX chuyển vào main nếu cần. Không always-on collector hoặc background service.

Runner Python reuse benchmark client setup/touch encoder/percentile, giới hạn legacy v0 request/response/deadline và kiểm TestHost foreground/PID/runtime/completeness trước action. Tap counter/gesture/text/marker/OCR phải khớp ground truth. DOWN được nhớ trước delivery; mất ack vẫn thử cleanup UP, không replay action. Frame/image cleanup chỉ theo ID nhận hợp lệ, không global release/stop. Clipboard cần opt-in riêng, snapshot text bounded trong app, changeCount guard + read-back khi restore; external change không bị ghi đè. Case unsupported/non-authorized giữ SKIP, không fake success.

`SmartWait.js` chạy qua script runtime hiện hữu, dùng Smart Wait native facade thật và state app để kiểm appearance/disappearance/reset fencing; kết quả file thuộc script project riêng. Host không tự nạp/start/stop một script trên device. Trường hợp native stop/boxes/rotation full matrix/store/streamd metrics chưa có transport evidence được SKIP rõ.

Builder dùng Xcode SDK/xcrun, compile main.mm thật với ARC/C++14/`-Wall -Wextra -Werror`, device arm64 hoặc simulator host arch, ký ad-hoc mặc định, kiểm codesign, tạo IPA/ZIP và build manifest. Không provisioning/entitlement/install/launch tự động. Workflow `test-host.yml` chỉ workflow_dispatch, không trộn TestHost vào TIPA production.

## Files

| File | Lý do |
|---|---|
| `test-host/main.mm`, `Info.plist`, `.gitignore` | UIKit app/scene, AX ground truth, public clipboard/self metrics, platform declarations và loại output build khỏi Git. |
| `test-host/TLinkTestHostState.h` | State/generation/input core dùng thật trong app và portable tests. |
| `test-host/SmartWait.js`, `README.md` | Companion native Smart Wait và cách build/chạy/đọc evidence, matrix/giới hạn rõ. |
| `scripts/build_tlink_testhost.py` | Compile/sign/package standalone, source SHA/dirty/SDK manifest, không device action. |
| `scripts/qualify_tlink_testhost.py` | Runner bounded/opt-in, actual task routing và app ground truth/report/cleanup/soak. |
| `scripts/check-testhost-qualification.mjs` | Q0 state compile + Python runner/transport/package fixtures + shared-prelude integration. |
| `test/testhost-state-test.cpp` | 100k input state transitions, reset-held touches, stale delay, boundary/token exhaustion. |
| `test/test_testhost_qualification.py` | 25 functional/error tests, actual runner against independent app observations; real fragmented loopback socket/deadline; mock compiler only for package assembly. |
| `test/testhost-smart-wait-test.mjs` | Actual shared prelude + companion, ack-only/partial/late callback negative cases. |
| `.github/workflows/test-host.yml` | Historical fixture; source/syntax validation only since 2027-01-01, no artifact builds. |
| Roadmap và báo cáo này | Tracker/evidence/handoff, không tự mark VERIFIED. |

## Contract và failure modes

- Không task/API mới cho production; raw tasks 24/48/61/66–69/77–81/91 dùng contract sẵn. Rootless/roothide wire runtime không chứng minh package identity; report giữ `package_runtime_verified=false`, installed runtime SHA do operator khai báo, không nhầm TestHost source SHA thành runtime SHA.
- Report schema `tlink_testhost_qualification_v1`; per-case PASS/FAIL/SKIP/reason, overall PARTIAL nếu có SKIP, `qualification_complete=false`. Một report không nghiệm thu cả runtime/device/orientation matrix. Actual iOS/build/viewport lấy từ TestHost; kết quả Q0 ghi fixture, không gắn nhãn iPhone.
- Socket timeout, total monotonic deadline, bounded payload, UTF-8/framing/base64/JSON/nonfinite validation, context/incomplete/unknown PID và uncertain ack đều fail closed. Cleanup có budget riêng bounded; thất bại được ghi, không hứa luôn nhả được input khi transport/device hỏng. Ctrl-C chạy cleanup và ghi report failure/cancelled.
- Clipboard snapshot tối đa 8 text items/64 KiB retained payload, không log/serialize clipboard gốc. Public API materialization và external race giữa changeCount check/write không atomic; không tuyên bố RSS cap hoặc compare-and-set. Unsupported formats SKIP trước ghi. Background thật thử guarded restore, permission-alert resign-active không tự restore.
- Metrics scope TestHost self, sampled maxima/host RTT/cancel-cleanup, không đại diện streamd hoặc high-water RSS; store/CPU/FPS/drop của streamd chưa có scoped evidence thì SKIP. Không claim performance/device gain.
- Rootfull/TS OCR còn backend differences như A1 handoff. Task 91 boxes/emoji glyph recognition không được quảng bá nên không bịa tolerance/PASS. Native script stop cần owned run/device evidence riêng. Rotation khác setting setter, G1 chưa triển khai ở batch này.

## Acceptance và kiểm tra

| Nhóm | Evidence Q0 | Chưa chạy |
|---|---|---|
| Counter/AX/text/gesture/scroll/drag/multitouch | Runner thực chạy trên observations fixture; ack-only không effect bị FAIL; layout bounds/context sai không action. Core input chạy 100k transitions. | UIKit/AX/HID trên từng device/runtime. |
| Delay/Smart Wait/reset/cleanup | C++ core fencing; shared Smart Wait prelude + companion thực; late callback/incomplete/false ack negative; lost ack vẫn gửi UP, cleanup fail không PASS. | Native script stop, callback sau cancel trên iPhone. |
| Capture/template/OCR frame A/B | Runner positive và recapture/bad-color negative; giữ và release đúng handle; không đánh đồng screenshot status với pixel. | Capture/engine glyph/color/template thực, orientation/scale matrix. |
| Wire/limits/report | Loopback TCP fragmented/truncated/oversized/invalid UTF-8/status/NUL và slow trickle deadline; NaN rejected; device opt-in không có thì không connect. | Runtime/pairing/license thực ngoài fixture. |
| Clipboard | Opt-in/default SKIP, unsupported SKIP, external-change preserved, cleanup/report classifications. | UIPasteboard UI permission/format/change race/read-back thực. |
| Build/package | Plist/schema checks và actual ZIP assembly với compiler/sign stubs, không tạo fake Apple PASS khi host không hỗ trợ. | UIKit compile/link/sign, IPA/ZIP usable trên Apple. |

Môi trường Q0: Windows/PowerShell, Node 20.20.2, Python 3.14, VS2019 BuildTools MSVC C++14 `/W4 /WX /EHsc`; thêm `/O2` cho core tối ưu. Node dùng `--preserve-symlinks --preserve-symlinks-main` trong OneDrive.

- `& "$env:TEMP/ptios-q1-check.cmd"` → `node scripts/check-testhost-qualification.mjs`: PASS 100k native state transitions, 25 Python tests, Smart Wait prelude/companion integration. Native host shell cần `vcvars64.bat`, `CXX=cl`; Unix dùng clang++ + ASan/UBSan khi chạy checker sau này.
- Một test package assembly từng fail do stub subprocess ảnh hưởng `platform.machine()` trên Windows; đã cố định architecture trong fixture, chạy lại PASS. Không sửa production để chiều theo test.
- `& "$env:TEMP/ptios-q1-final-check.cmd"`: PASS checker với `CL=/O2`, Python/JS syntax, plist parse và macro/assert preprocess ba file main/state/test. Preprocess không phải compile Objective-C++ hoặc Apple SDK. `git diff --check` và kiểm whitespace các file untracked PASS; production diff rỗng.
- Apple app compile/package, CI và device không chạy trong lượt này. Các lệnh build và manual device runner trong [README](../test-host/README.md) là hướng dẫn opt-in, không phải chứng cứ đã chạy.

## Gate và handoff

**Q0 PASS cục bộ, IMPLEMENTED_UNREVIEWED. Q1 Apple compile/runtime NOT RUN; Q2 TestHost package NOT RUN; Q3 real-device OUTSTANDING.** Exit gate của batch còn thiếu Q2 và device evidence; không tự đánh dấu qualification hoàn tất. App/script/runner đều đã chuẩn bị để review và build bằng Xcode, không để các mục chưa chạy thành success.

Tiếp theo: reviewer đọc toàn bộ diff/untracked, kiểm public-only TestHost/clipboard/reset/cleanup, build app đúng candidate và đối chiếu từng runtime/device/orientation theo README khi được phép. A0 observe và A1 review/build chưa được cập nhật thành PASS. Không tự bắt đầu G1/D1 hoặc commit/push.

## Cập nhật giao việc 25/12/2026

Sau handoff này, người dùng xác nhận build PASS và giao tiếp tục. Xác nhận không kèm run/SHA/SDK/artifact TestHost nên không tự đổi các gate Apple/package/device ở báo cáo lịch sử thành VERIFIED. Candidate G1 tiếp theo nằm trong [handoff riêng](icli-g1-screen-geometry-v2.md); có companion TestHost geometry opt-in, chưa chạy thiết bị hoặc CI trong lượt triển khai.
