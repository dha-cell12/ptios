# A1 — OCR Frame Parity: handoff

Ngày 25/12/2026. **IMPLEMENTED_UNREVIEWED**, gồm A1a và A1b. Chưa commit/push; không chạy hoặc rerun CI. Q1/Q2 của candidate này chưa chạy, Q3 iPhone thực outstanding. Không tự đánh dấu VERIFIED hoặc chuyển batch tiếp theo.

## Cập nhật sau lỗi static check của workflow

Base của lần sửa này: local HEAD `d431fdd63d37e21348000dac68c3f281f70b4f2d`, working tree sạch lúc nhận log. Log người dùng đính kèm dừng tại `grep -q 'TLinkRunTesseractOCRWorker' stream-app/streamd/POCSocketServer.mm`: A1 đã chuyển definition sang `TLinkFrameOCR.inc`. Audit toàn bộ static source checks của validate job còn tìm thấy check cũ `tesseract_region_too_large`, marker thuộc đường recapture đã bỏ.

Chỉ cập nhật `.github/workflows/stream-app.yml` và tài liệu: kiểm worker definition trong `.inc`, thay marker bằng `ocr_scaled_image_too_large` của adapter A1; thêm test file tồn tại, include từ server và handler definition. Giữ check dispatch task 91 ở server, runner A1/Apple và các gate còn lại. Không thêm marker giả vào production hoặc bỏ qua check lỗi.

Tái hiện bằng shell/GNU grep cục bộ: **685 checks = 521 grep + 164 test -f, đúng 2 failures** trước sửa. Sau sửa: **688 checks = 523 grep + 165 test -f, 0 failures**. Lệnh: gọi `usr/bin/sh.exe` của Git runtime với `$env:TEMP/ptios-a1-workflow-static.sh`, script trích nguyên các lệnh grep/test -f trong validate job, giữ quoting của shell và kiểm exit status từng lệnh; check version có nhánh báo lỗi vẫn phải grep thành công. Không chạy node runners/macOS build trong lệnh static này. `git diff --check` PASS; diff `stream-app/`, `shared/`, `test/`, `scripts/` so với HEAD rỗng. Chưa chạy lại CI, không commit/push; Q1/Q2 của bản sửa vẫn chưa được xác nhận và Q3 outstanding. Các kết quả trước đó bên dưới là lịch sử.

## Cập nhật sau lỗi Apple fixture tại reserve quota

Base của bản sửa cục bộ: `e38c7dec` (HEAD đã chứa implementation A1). Log người dùng cung cấp xác nhận frame/A0 Foundation PASS, A1 portable PASS và Apple fixture A1 đã compile/chạy đến `ocrFrameCases`, rồi abort tại assertion `full` ở dòng 71 của fixture cũ. Excerpt không kèm run ID/SHA nên không gán thêm bằng chứng CI ngoài log này. Q1 của lần chạy đó **FAIL/PARTIAL**, chưa đủ exit gate; các mục NOT RUN bên dưới là lịch sử handoff ban đầu.

Fixture cũ reserve nguyên 64 MiB Image ngay khi request trước trả về. `TLinkVPNHelperChild::Owner` đã reap child vẫn có thể còn giữ Resources/charge qua event-handler của dispatch source trong lúc GCD hoàn tất teardown bất đồng bộ. Vì thế không được giả định Image usage đã bằng 0 ngay sau request; assertion quota và các so sánh baseline sau crash/stop cũng có cùng race.

Bản sửa chỉ `test/trollstore-ocr-frame-runtime-fixture.inc` và hai tài liệu tracker/handoff: thêm checkpoint retirement dùng deadline monotonic 5 giây, yêu cầu **đồng thời** helper count về baseline và Image charge bằng 0, in phase/helpers/images/frames/total rồi abort nếu không đạt. Chỉ lấy baseline sau checkpoint. Vẫn reserve đủ **64 MiB**, yêu cầu OCR bị `image_memory_limit` và frame cũ còn nguyên; không trừ usage đang giữ, bỏ assertion hoặc tăng quota. Các ca spawn failure, malformed/crashed worker, cancel/deadline, eviction và cuối suite cũng kiểm retirement trước khi đòi tài nguyên về baseline.

Thêm regression trên chính GCD Owner/reaper và ledger: dùng child observation/signal có kiểm soát, không probe/signal PID hệ thống; giữ 4096 byte charge khi child chưa được báo reaped. Full-quota reservation phải thất bại trong trạng thái đó, và chỉ thành công sau retirement thật. Regression này chưa được chạy trên Apple tại host Windows.

Kiểm tra bản sửa: `& "$env:TEMP/ptios-a1-retirement-check.cmd"` PASS, gồm `node scripts/check-trollstore-ocr-frame-safety.mjs`, `node scripts/check-trollstore-frame-safety.mjs`, `node scripts/check-vpn-helper-child-safety.mjs` và preprocess 13 file bằng MSVC, bật A1/giữ macro assert. `git diff --check` PASS. Apple runtime của bản sửa **NOT RUN**, không rerun CI; Q2 chưa xác nhận và Q3 vẫn outstanding. Production `stream-app/` và `shared/`, giới hạn quota, reaper implementation và oracle/hash lịch sử không đổi so với `e38c7dec`. Không commit/push.

## Mốc, chỉ đạo và worktree

- Base/HEAD: `e8f236e0`, branch `codex/consolidate-legacy-implementations`; HEAD không thay đổi trong đợt này. Trước triển khai: staged/unstaged/untracked đều rỗng.
- Người dùng xác nhận run A0 [51685496466](https://github.com/dha-cell12/ptios/actions/runs/51685496466): Native Safety + Apple production fixture PASS, enforced PASS/có TIPA, observe CANCELLED do thiếu runner. Người dùng giao triển khai A1 ngay và yêu cầu không chạy lại CI. Đây là quyền tiến hành A1 khi observe còn pending, không phải bằng chứng observe PASS hay A0 đủ exit gate.
- Handoff: 12 file tracked unstaged và 11 file untracked, gồm báo cáo này; staged rỗng. Không chạm Rootfull production, Vision task 27/90, protocols 2/3/4, entitlement, build floor, license/session/pairing allowlist hoặc prototype.

## Luồng production

Task 91 ở streamd kiểm request, lấy snapshot từ frame store, kiểm owner/runtime/run/generation và tuổi monotonic, tính ROI bằng **scale lưu trong frame**, rồi crop/draw Gray8 từ CGImage đã lưu. Không capture lại hoặc fallback khi frame/worker lỗi. Reader giữ frame và payload charge qua eviction/release; không giữ mutex store/main quanh render, I/O hoặc worker wait.

`TLinkFrameOCR.inc` giữ engine Tesseract trong child streamd. Parent tạo hai file 0600 bằng mkstemp, unlink ngay và chỉ truyền descriptor qua posix_spawn file actions. argv chỉ chứa executable + `--tesseract-ocr-worker`; không có ảnh/base64 hay đường dẫn từ caller. Child nhận input FD 198 và output FD 199, đọc bằng pread nên không phụ thuộc shared seek offset. Descriptor nguồn parent dùng CLOEXEC, child dùng CLOEXEC_DEFAULT khi SDK cung cấp.

Internal transport v1 là header 48 byte little endian: magic OCF1, version, width/height/stride, format Gray8, metadata length, pixel length, frame age và prepare ns. Metadata UTF-8 tối đa 8192 byte; raw packed pixels tối đa 4.000.000; file length phải đúng header + metadata + pixels, stride bằng width. Child kiểm lại metadata/options/scaled pixel plan trước engine. Chỉ chấp nhận descriptor regular file đã unlink; không mở đường dẫn payload arbitrary.

Response UTF-8 tối đa 1 MiB, gồm CRLF, không NUL/newline nội bộ, đúng status/error hoặc bảy cột success. Kiểm base64/UTF-8 text, số hữu hạn, confidence -1..100, age nguyên không âm và init-source. Child đặt RLIMIT_FSIZE 1 MiB; giới hạn text trước base64. Parent kiểm size trước allocation/read và kiểm native output allowance trước trả kết quả. Malformed/truncated/oversized result không trở thành success.

## Contract, intentional changes và bất đồng legacy

Giữ task ID, 13 request fields, thứ tự/codec bảy response fields TrollStore và JS mappings text/confidence/ageMs/ocrMs/preprocessMs/totalMs/initSource. `check_langs` giữ reply `check_langs;;base64(sorted languages)`, chạy enumeration tại parent, không cần frame hoặc engine. Không dùng dữ liệu từ session hoạt động toàn cục.

| Mục | Contract candidate / so với baseline |
|---|---|
| Source | Frame ID thực sự được dùng; invalid/missing/expired không recapture. Đây là sửa correctness chủ đích so với TS cũ bỏ qua frame ID. |
| Owner | Typed và raw task 91 đều bind session được truyền vào. Frame owned yêu cầu cùng session/run/runtime và generation capture; frame unowned chỉ đọc từ raw ingress unowned. Không tự adopt frame của caller khác. Raw TCP chưa có namespace connection owner; unowned frames giữ contract raw chung hiện hữu. |
| Tuổi | `maxAgeMs=0`/empty là mặc định OCR 1000 ms như Rootfull, positive là giới hạn bổ sung; TTL vẫn bắt buộc ở prepare/wait/final. TS cũ bỏ qua tuổi, nên có lỗi mới đúng contract. Generic frame API 0 không đổi. |
| ROI | Pixel dùng pixel; point dùng stored scale, không UIScreen hiện tại. Origin clamp về [0, extent-1], w/h không dương hoặc vượt mép dùng phần còn lại, theo Rootfull OCR. Tính nhân/cộng/round có bounds; không giữ phép cộng int overflow của baseline. |
| Defaults | TS giữ lang `eng`, OEM 1, PSM 7, scaleUp 2, threshold 0, coord pixel. Rootfull mặc định lang `vie`; không âm thầm đồng nhất. Scale clamp 1..4. |
| Options | Giữ whitelist Unicode/base64; threshold 1 Otsu và 2 adaptive Gaussian/C=7 nay được xử lý thay vì bị TS bỏ qua. `eng+vie` kiểm từng traineddata, thay vì đòi file tên `eng+vie.traineddata`. |
| Invalid input | Từ chối overflow/trailing junk/NUL, frame ID không dương, OEM ngoài 0..3, PSM ngoài 0..13, threshold ngoài 0..2, coord ngoài pixel/point, lang chứa path/delimiter, whitelist không hợp lệ hoặc quá 4096 byte. Đây là validation chủ đích thay cho intValue truncate và whitelist lỗi thành rỗng; trả status lỗi hiện hữu, không task/permission mới. |
| Backend | TS vẫn dùng TessBaseAPI/OEM retry và PSM 3 auto; Rootfull dùng G8 wrapper, PSM 3 rơi về single-line. CG grayscale/UIKit resize và adaptive Gaussian rounding của TS không phải lời hứa bit-exact với OpenCV Rootfull. Không cam kết cùng text/confidence trên mọi ảnh từ source/fixture. |
| Timing | Cùng đơn vị ms và cột. Age đo từ capture monotonic sau prepare. Preprocess gồm parent crop/Gray8 + worker scale/PNG/threshold; total gồm parent prepare + worker elapsed qua kết quả, không gồm spawn/transport/wait. Chuyển đo OCR/total sang monotonic. TS cũ field 4 là capture/crop và total bỏ qua preprocessing; thay đổi semantics này được công khai để reviewer duyệt. |
| Errors | Giữ status/legacy error wire; thêm frame_not_found/frame_too_old/frame_owner_mismatch, validation/resource/transport/worker errors. NS/C++ adapter exceptions dùng frame_processing_failed qua guard hiện có. Không giữ error text của đường recapture đã loại bỏ. |

## Deadline, tài nguyên và failure modes

Một `TLinkOCRRequestBudget` 3 giây bắt đầu khi vào handler và giữ parent native budget. Kiểm stop trước/sau prepare và mỗi chunk transport/read, trước spawn, trong wait và trước final success. RequestStop theo đúng session/run/generation; stop không đổi TLS parent budget/sink.

Tái dùng `TLinkVPNHelperChild::Owner`/reaper hiện có: adopt exact positive PID ngay sau spawn, poll 10 ms, TERM/KILL grace 25 ms mỗi phase, không blocking waitpid sau kill. Nếu child còn chưa reap được, reaper giữ snapshot, fd, memory charge và compute admission đến khi retirement. Không có borrowed Stop/session predicate trên deferred reaper. Local timeout 3 giây thay cho TS wait cũ 20 giây; parent deadline và frame freshness có thể kết thúc sớm hơn.

Tái dùng hai-slot image compute gate và ledger 96/64/128 MiB. OCR temporary được charge Image kind: `3 * sourcePixels + 20 * scaledPixels + 8192 + 48 + 2 * 1048576 + 65536` byte, ngoài source frame charge. Bao gồm các representation Gray8/backing/worker, scaled image/PNG/PIX, threshold scratch và response copies conservatively. **4 triệu scaled pixels là trần hình học, không phải cam kết mọi ROI dưới trần đều được quota nhận**; 64 MiB Image quota có thể từ chối sớm hơn, không eviction hợp lệ để tài trợ request. Opaque engine/codec allocations, allocator/framework overhead và kernel accounting bổ sung; không tuyên bố RSS ceiling.

Render/codec opaque ở parent chỉ có cooperative checkpoints trước/sau. Engine ở child có thể bị signal, nhưng kernel/opaque call không có đảm bảo preempt tức thời. Reaper giữ charges/admission trong trường hợp đó. Allocation/NS/C++ unwind trước spawn đóng anonymous fds; sau spawn Owner thu hồi child. Không claim atomic screenshot+UI state hoặc device-ready.

## File và lý do

| File/nhóm | Lý do |
|---|---|
| `stream-app/streamd/POCSocketServer.mm` | Lưu capture generation, bind raw task 91, thay handler recapture bằng include A1; threshold/language/options/timing/output cap của engine adapter. |
| `stream-app/streamd/TLinkFrameOCR.inc` | Production snapshot/prepare/descriptor/spawn/wait/response và child decoder. |
| `stream-app/streamd/TLinkFrameStore.inc` | Task 91 có owner scope rồi gọi task entry trực tiếp, tránh recursion khi bind raw alias. Các task khác giữ đường cũ. |
| `stream-app/streamd/main.mm`, `POCSocketServer.h` | Private worker mode nay dùng descriptor, không payload argv/output path. Vision worker mode không đổi. |
| `shared/TLinkOCRFrameTransport.h`, `TLinkOCRFrameIO.h`, `TLinkOCRThreshold.h` | Checked header/integer/ROI, anonymous FD/chunk I/O RAII, grayscale preprocessing; không thêm OCR backend/dependency. |
| `scripts/check-trollstore-ocr-frame-safety.mjs`, `test/trollstore-ocr-frame-*` | Portable cases và Apple support/cases cho current production adapter/worker. Chỉ opaque engine là controlled provider. |
| `scripts/check-trollstore-frame-safety.mjs`, `test/trollstore-frame-runtime-test.mm` | Extract task-91 dispatcher/include và bật A1 trên fixture frame/session/TaskResult/entry hiện có. |
| `scripts/check-vpn-helper-child-safety.mjs`, `test/streamd-privhelper-runtime-test.mm` | Fixture helper cần dependency owner task mới của wrapper; stub trong suite helper, A1 chạy owner thật ở suite riêng. Không sửa helper production/oracle. |
| `scripts/lib/trollstore-ocr-frame-baseline.mjs`, `trollstore-ocr-frame-specs.json`, A0 baseline loader | Exact reverse diff A1 cho guard lịch sử; tất cả historical expected hashes giữ nguyên. Test A1 extract/compile source hiện tại, không chạy reconstruction. |
| `.github/workflows/stream-app.yml` | Thêm runner và paths cho fixture A1 khi CI được chạy sau này; không dispatch/rerun trong đợt này. |
| Roadmap, handoff A0 và báo cáo này | Ghi evidence người dùng cung cấp, observe pending, quyền tiến hành A1 và handoff candidate. |

Không reuse source icli; oracle là source Rootfull/TS trong repository và fixtures hiện có. Không fetch CI hoặc upstream để suy diễn kết quả.

## Acceptance và kết quả

| Case | Q0 đã chạy | Q1 fixture đã viết, **chưa chạy** |
|---|---|---|
| Frame A sau đổi B; không fallback | Source assertion adapter không capture | Real CG source/crop/draw → descriptor → exec child → parsed result, engine double đọc pixel marker A |
| Stored scale/ROI, overflow | 100k ROI cases, independent integer oracle; INT_MIN/MAX, nonfinite/overflow | Đổi UIScreen scale 2→3 sau capture, ROI point vẫn 2×2; defaults/options/Unicode giữ qua worker |
| Ownership/generation/raw/typed | Source wiring + existing lifecycle suite | Sai owner, raw đọc owned, typed đọc unowned; cùng numeric run/generation mới; đổi generation lúc child sống |
| Tuổi/TTL | Existing monotonic lifecycle suite | 0→1000 ms, positive maxAge, expiry trước/during prepare và lookup sau TTL |
| Transport/result faults | Version/format/length/stride/overflow/truncation core | Real unlinked files, header cắt cụt/version sai/metadata lỗi, result malformed/empty/oversized, worker crash, spawn failure |
| Cancel/deadline | Existing request budget, helper/reaper cores | Parent cancellation ở prepare/transport/wait/final, NS/C++/render failure, parent deadline và local 3-second timeout |
| Ledger/reader | Actual Store/ledger held reader, existing frame/A0 allocation/concurrency | Release và eviction lúc prepare vẫn giữ A; quota refusal giữ frame; resources/child slots về baseline sau retirement |
| Legacy regressions | Rootfull OCR, Vision protocols 2/3/4, frame, helper và các runner bên dưới | Existing Apple fixtures tiếp tục được compile khi có Apple host |

Environment: Windows/PowerShell, Node v20.20.2, VS2019 BuildTools MSVC C++14 `/W4 /WX /EHsc`; thêm `/O2` cho lượt A1 tối ưu. Node dùng `--preserve-symlinks --preserve-symlinks-main` vì OneDrive. Không có Apple SDK/runtime hoặc iPhone được cấp.

Lệnh chuẩn bị shell: `vcvars64.bat`, `CXX=cl`, `NODE_OPTIONS=--preserve-symlinks --preserve-symlinks-main`.

- `node scripts/check-trollstore-ocr-frame-safety.mjs`: PASS core/source; cả thường và `/O2`. 100k checked ROI/header round trips, strict integer/malformed/overflow, Otsu/adaptive options và held Store/ledger. Apple fixture báo NOT RUN trên Windows. Lượt đầu core đã pass nhưng xóa EXE gặp EPERM tạm thời; runner đã thêm bounded cleanup retry theo suite frame và chạy lại pass.
- `node scripts/check-trollstore-frame-safety.mjs`: PASS frame + A0 portable cores; Apple NOT RUN.
- `node scripts/check-ocr-safety.mjs`: PASS Rootfull policy/ingress/LRU/budget/admission và Vision wire core/source; Apple NOT RUN.
- `node scripts/check-native-budget-safety.mjs`: PASS ở lượt 93 runner và PASS khi chạy lại sau khi chốt source để xác nhận guard/layer hiện tại.
- `& "$env:TEMP/ptios-a1-all.cmd"`: tự tìm `node scripts/check-*.mjs` trong workflows, bỏ public-key validator cần argument; 92/93 PASS trong một lượt. Một lỗi tại helper scope fixture thiếu khai báo dependency owner A1, không phải production helper failure. Sau sửa fixture, `& "$env:TEMP/ptios-a1-helper-check.cmd"` / `node scripts/check-vpn-helper-child-safety.mjs`: PASS, bao gồm actual wrapper scope C++ probe. Như vậy 93 runner có kết quả PASS qua lượt tổng và lượt sửa, không gọi là một lượt 93/93 sạch.
- `& "$env:TEMP/ptios-a1-final-check.cmd"`: PASS A1 `/O2`, frame, OCR, native budget và macro checks sau khi chốt source. Macro checks dùng `cl /EP /WX /utf-8 /Zc:preprocessor` trên 13 file current shared/adapter/fixtures, giữ định nghĩa macro/assert và bật A1. Đây chỉ là preprocess, **không phải compile Objective-C++**.
- `node --check` năm `.mjs` mới/sửa, JSON parse và `git diff --check`: PASS cuối handoff.

Fingerprint normalized LF tại handoff; candidate vẫn là working tree, không phải commit mới:

- HEAD: `e8f236e00dbd28cdd5930bc884e88ee9ed8d3529`.
- `POCSocketServer.mm`: `182ecbe5a8846e77c33212698658cf0bc95310f4643c7b3b870b060a86283739`.
- `TLinkFrameStore.inc`: `0edb731f5e503689d39f902788b897908fdde40c255a0f955dd71bd012e94982`.
- `TLinkFrameOCR.inc`: `979efb0e2992bde85cb6a26773bfc0d2d1c3cc31a5d05656954d9933bd803e73`.

## Gate, open issues và recommendation

- **Q0:** kết quả cục bộ như trên; chưa có review độc lập cho A1.
- **Q1:** NOT RUN. Fixture đã nối vào runner/CI, chưa xác nhận compile/runtime Foundation/ARC/CG/posix_spawn/GCD trên Apple. Vendor engine là controlled provider trong fixture; actual Tesseract recognition còn cần build/device.
- **Q2:** NOT RUN theo yêu cầu không chạy lại CI; không lấy build A0 làm bằng chứng candidate A1. Rootfull/rootless/roothide/TrollStore build ở candidate mới đều chưa xác nhận; chỉ TS production thay đổi.
- **Q3:** OUTSTANDING, chưa TestHost/iPhone, chưa nghiệm thu Unicode recognition/ROI/orientation thực, RSS/footprint/cancel latency/soak. Không tự tuyên bố device-ready.

Reviewer cần kiểm toàn bộ diff và untracked, duyệt các intentional semantics nêu trên, chạy Q1/Q2 khi được giao và đối chiếu Q3 thực tế. A0 observe còn pending riêng. Không chuyển Q1/G1/D1 hoặc tự commit/push. Rollback giới hạn diff/file A1 và tracker updates; không reset A0/consolidation hoặc sửa oracle lịch sử để che lỗi.
