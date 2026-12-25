# A0 — Image Object Transaction: handoff

Cập nhật 25/12/2026 theo reviewer/người dùng: tại `e8f236e`, run [51685496466](https://github.com/dha-cell12/ptios/actions/runs/51685496466) có Native Safety và Apple production fixture PASS, TrollStore enforced PASS và artifact TIPA. Observe CANCELLED do thiếu macOS ARM64 runner; vẫn chưa đủ exit gate. Reviewer xác nhận fixture giữ crop clamping legacy và production không thay đổi. Người dùng giao triển khai A1 ngay, không chạy lại CI. Các câu “chưa chuyển A1” bên dưới là lịch sử handoff; Q3 iPhone thực tiếp tục outstanding. Không tự đánh dấu observe PASS hoặc DEVICE_VERIFIED.

Ngày: 25/12/2026. Trạng thái **REVIEWED_Q0 — EXIT GATE PENDING**, theo cập nhật reviewer trong roadmap. Người dùng yêu cầu chốt riêng candidate A0 và push để lấy Apple CI; chưa chuyển A1. Các kết quả Q0 dưới đây ghi ở thời điểm handoff trước commit; Q1/Q2 chỉ được xác nhận bằng run đúng SHA candidate.

## Mốc và worktree

- Base: `7937e92484533897b5b589319df2aeb2f4a84183`, nhánh `codex/consolidate-legacy-implementations`. Candidate A0 là commit chứa báo cáo này phía trên base; lấy SHA từ Git và đối chiếu Actions, không dùng SHA base cho nghiệm thu candidate.
- Trước triển khai: không staged/unstaged tracked; chỉ có `docs/icli-integration-roadmap.md` untracked do người dùng cung cấp. Giữ file này, cập nhật duy nhất trạng thái A0 và link handoff.
- Tại handoff ban đầu: năm file tracked được sửa, sáu file untracked gồm roadmap có sẵn, báo cáo này, hai file guard A0 và hai fixture A0. Sau đó người dùng yêu cầu chốt riêng A0 để lấy CI; không gộp implementation batch khác.

## Production và contract

Task 48 action 1/2 vẫn capture/crop hoặc resolve/decode ảnh, reserve payload và render ngoài mutex store. `TLinkImageObjectResponse` tạo đúng phản hồi legacy `0;;id;;width;;height` qua callback của `Store::publishIf`. Callback kiểm stop/session/run/generation/native parent budget tại commit; entry cũ chỉ bị eviction sau khi response đã chuẩn bị và candidate được chấp nhận. Formatter NS exception được giữ để ném lại sau rollback, duy trì `frame_processing_failed`; C++ unwind cũng rollback. Nil response là refusal `image_object_store_failed`, không công bố image không có phản hồi.

Request owner ghi `imagePublicationCommitted` chỉ khi publish thành công. Owner scope không đổi kết quả đã commit thành lỗi khi stop/generation thay đổi sau điểm này. Không miễn kiểm tra cho request chưa commit. Commit là điểm tuyến tính hóa của publication với wire response sẵn sàng, không phải cam kết client đã nhận được gói tin hoặc không thể gặp lỗi truyền tải sau đó.

Shared Store, ledger, native budget, TTL và victim policy không đổi: 64 image, 64 MiB image / 128 MiB combined; oldest monotonic creation rồi ID nhỏ hơn. Reserve thất bại không eviction dữ liệu hợp lệ. Reader vẫn giữ charge và pixel sau eviction/release. Image legacy không được tự thêm TTL. Không giữ store mutex quanh capture/decode/render, không tạo backend hay mở entitlement/license/task policy.

### Cleanup và raw aliases

- Typed `releaseImage` qua TaskResult action 3, task 67 cleanup và `releaseOwnedFrames()` giữ cleanup sau stop theo contract đã có. Action 3 `all`/`scoped` tiếp tục global, không tự đổi thành ownership mới.
- `device.task`, `taskResult`, `runTask` giữ nguyên outer stop guard legacy, kể cả khi payload raw là cleanup: đang stop thì bị từ chối ở binding. Raw `device.task` vẫn không tự bind owner từ globally active session. Không mở bypass để làm các alias này tương đương typed cleanup.
- Không đổi API JS, request/result fields, task ID, tọa độ, pairing/license policy. Task 91/OCR worker, H264/VPN consolidation và Rootfull không sửa.

## File thay đổi và lý do

| File | Lý do |
|---|---|
| `stream-app/streamd/POCSocketServer.mm` | Task-48 response và publication cùng transaction; bỏ helper một tham số không còn dùng trong production |
| `stream-app/streamd/TLinkFrameStore.inc` | Ghi nhận image commit theo request, tránh post-commit late error |
| `scripts/check-trollstore-frame-safety.mjs` | Chạy core A0 và extract action 1/2, dispatcher, crop/path/bindings production trực tiếp cho Apple fixture |
| `test/trollstore-frame-runtime-test.mm` | Nối task 48 vào harness; thêm provider UIKit có CG crop/PNG decode thật, JSCore, response/cancel fault points |
| `test/trollstore-frame-image-transaction-runtime-fixture.inc` | Ma trận A0 qua dispatcher/entry/binding thật, store đầy và kiểm tác động |
| `test/trollstore-frame-image-transaction-safety-test.cpp` | Test Store/ledger thật với Image kind, allocation fault, 64-slot và concurrency |
| `scripts/lib/trollstore-image-transaction-baseline.mjs`, `trollstore-image-transaction-specs.json` | Lớp reverse diff A0 chính xác cho các guard lịch sử; không dùng làm implementation trong test mới |
| `scripts/lib/trollstore-frame-correctness-baseline.mjs` | Nối lớp A0 trước guard cũ; các manifest/hash lịch sử giữ nguyên |
| `docs/icli-integration-roadmap.md`, báo cáo này | Candidate tracker và handoff; không tự đánh dấu VERIFIED |

Các link icli pinned ScreenCommands/Capture đã thử đọc nhưng công cụ web không truy cập được. A0 không reuse source/test icli; oracle là source ptios tại base và semantics transaction task 66 đã có, đúng giới hạn tham khảo của roadmap. Không bổ sung dependency upstream.

## Acceptance và bằng chứng

| Case | Q0 portable | Q1 Apple fixture đã viết, **chưa chạy** |
|---|---|---|
| Store 64 image + quota refusal | PASS, toàn bộ handle/pixel cũ giữ nguyên | Cả action 1 và 2, budget thực từ ledger |
| Render/decode/capture/crop/response fail | Commit reject/throw PASS | Provider fail/nil/NS/C++, exact exception error, dispatcher thật |
| Stop trước commit / sau commit | Store transaction + RequestStop suite PASS | Stop capture/render/formatter; sau commit mới stop khi đọc wire response, vẫn trả đúng ID; full-store late-stop không orphan |
| Run đóng/mở khi đang xử lý | Existing generation/core suite PASS | Hai thread, capture hoặc PNG decode đang giữ; cùng numeric run có generation mới; candidate cũ bị từ chối |
| Native parent budget | Existing RequestStop cancel/deadline/output suite PASS | Task 48 parent cancelled/expired, cancel trong render; parent TLS không thay |
| Victim/reader/charge/pixel | PASS, tie-break ID, 10k reject/throw, held pixel/charge | Full store, reader cũ còn byte gốc sau eviction; ledger về 0 sau drain |
| Allocation/unwind/reentry/concurrency | PASS, 10 fault positions, destructor reentry, 80k transactions/8 threads | NS/C++ adapter rollback và 8 concurrent image producers, actual two-slot admission |
| Typed/raw cleanup | Source raw aliases giữ nguyên | JSCore gọi bindings production; typed cleanup sau stop, raw guard tiếp tục từ chối; all/scoped giữ global |

Harness Q1 chỉ dựng parser ngoài nhánh dispatcher và kiểm soát screen/render/response providers; crop, PNG/ImageIO, JSCore, class session, TaskResult/script entry và nhánh task 48 lấy implementation production. Không coi provider UIKit thay thế là camera/screenshot hoặc device qualification. Chưa chạy allocation/RSS/latency trên iPhone.

## Lệnh và kết quả

Môi trường: Windows/PowerShell, Node `v20.20.2`, Visual Studio 2019 BuildTools `vcvars64.bat`, MSVC C++14 `/W4 /WX /EHsc`; thêm `/O2` cho lượt tối ưu. Node dùng `--preserve-symlinks --preserve-symlinks-main` vì workspace OneDrive.

- `& "$env:TEMP/ptios-ts-frame-check.cmd"`: PASS frame core + A0 image core. Lệnh chính là `node scripts/check-trollstore-frame-safety.mjs` sau khi nạp MSVC và env trên.
- `& "$env:TEMP/ptios-a0-optimized.cmd"`: PASS cả hai core với `CL=/O2`; sáu file qua `cl /EP /WX /Zc:preprocessor` để kiểm ranh giới macro/assert. Đây không phải compile ObjC++.
- `& "$env:TEMP/ptios-ts-frame-all-final.cmd"`: auto-discover 92 workflow runner (không chạy public-key validator cần đối số). Lượt này 91/92 PASS; native-budget runner giữ guard đã load của source trung gian trong lúc source được chốt và báo mismatch. Không thay expected hash lịch sử để chữa lỗi.
- Sau khi chốt source: `& "$env:TEMP/ptios-a0-native-budget.cmd"` chạy lại `node scripts/check-native-budget-safety.mjs`: **PASS**, gồm nested touch-profile checks. Như vậy đủ 92 runner có kết quả PASS; không ghi thành một lượt full-suite sạch duy nhất.
- `node --check scripts/check-trollstore-frame-safety.mjs` và guard A0: PASS. So sánh exact source của OCR worker/recognizer, raw aliases và manifest/header lịch sử với base: PASS, không đổi.

Q0 đạt các kiểm tra trên và được reviewer ghi nhận độc lập trong roadmap. Tại handoff, Q1 **NOT RUN — không có Apple SDK/runtime trên host**, Q2 **NOT RUN — chưa có run candidate**, Q3 **OUTSTANDING — không có thiết bị được cấp cho batch**. Bước tiếp theo là đối chiếu Apple production fixture và hai build TrollStore observe/enforced trên cùng SHA candidate. Apple CI xanh của base không được dùng cho candidate này. Không công bố device-ready hoặc hoàn tất exit gate A0 trước bằng chứng mới.

SHA-256 normalized LF của production candidate:

- `POCSocketServer.mm`: `5b8fe7da9de6a8b47339989af045ea859d8a471d534a5d4525c40192b342a7f6`
- `TLinkFrameStore.inc`: `004fd31cbf55a274fb9e6299aeb91b43fdfe1e94bcd961c8eb0fc2f861822d63`

## Recommendation / rollback

Chuyển reviewer kiểm diff A0 và acceptance; chờ Q1/Q2 đúng candidate, Q3 ghi outstanding tới khi có thiết bị. Chưa chuyển A1 và không tự đánh dấu VERIFIED. Finding task 91 recapture/worker cancellation vẫn OPEN, Worker CI riêng không xử lý trong A0. Rollback chỉ diff/file A0 được liệt kê và khôi phục tracker của A0; không reset consolidation/frame correctness của base hoặc xóa roadmap người dùng cung cấp.

## Q1 lần đầu và sửa fixture crop

Run [51677161362](https://github.com/dha-cell12/ptios/actions/runs/51677161362), SHA `2a36e48ddce3b7797d94a7875fdb6ef67a578f64`: Apple fixture compile và chạy đến A0 nhưng fail `a0AssertFailure`; build matrix bị skipped. Đây chưa phải Q1/Q2 PASS.

Nguyên nhân xác định từ source production/shared policy: ca `1;;9;;9;;1;;1` trên ảnh 2×2 bị fixture kỳ vọng từ chối, trong khi `TLinkClampRectToImage` gọi `TLinkImageClipRegion(..., clamp=true)` và hợp lệ hóa thành `(1,1,1,1)`. Không sửa production để chiều theo kỳ vọng sai này.

Bản sửa chỉ test/tài liệu: portable core đóng băng kết quả clamp, Apple binding phải trả success với width/height 1; ca rollback crop dùng fault tại đúng lời gọi `CGImageCreateWithImageInRect` trong adapter crop production và đòi lỗi `crop_failed`, giữ kiểm tra handle/charge cũ. Assertion thất bại nay in caller line, biểu thức và phản hồi trước khi abort. Không thay hay nới oracle/hash lịch sử.

Kiểm tra Windows sau sửa: frame/A0 core thường và `/O2` PASS; `check-image-storage-safety.mjs`, `check-frame-vision-safety.mjs` và sáu file qua preprocessor giữ nguyên định nghĩa macro/assert cũng PASS (`ptios-a0-crop-regressions.cmd`). Q1 mới vẫn chờ CI đúng SHA bản sửa. Production source, ledger/cancellation, wire/API và task 91 giữ nguyên so với `2a36e48d`. Q3 tiếp tục outstanding, chưa giao A1.
