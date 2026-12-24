# Kết thúc đợt hợp nhất mã trùng

Ngày: 24/12/2026. Nhánh: `codex/consolidate-legacy-implementations`. Nền gói cuối: `9823743d`.

Đã triển khai các nhóm còn có thể hợp nhất mà giữ hợp đồng hiện tại. Đợt rà soát này kết thúc ở phạm vi hợp nhất nguồn; nghiệm thu thiết bị và các mục performance cần số đo trong audit vẫn được theo dõi riêng.

## Gói cuối

| Nhóm | Nguồn dùng chung | Ranh giới được giữ |
|---|---|---|
| H264 root/TrollStore | Năm `shared/TLinkH264*.inc`: profiles, frame pipeline, encoder properties, tables và access unit | Capture/pixel buffer, license, RTC, recovery và từng listener/slot vẫn ở frontend |
| VPN broker root/app/agent | `shared/TLinkVPNBrokerWaitFinish.inc` | Mã timeout riêng, preflight, lazy owner và admission trước khi tạo completion |
| OCR app/UI service | `shared/TLinkVisionImageDecode.inc` | Selector/signature, retained CGImage, dimension/error/release order và caller routes |
| Diagnostic app/tweak | `shared/TLinkDiagnosticBody.inc` | Hai API variadic, prefix app, fallback path, giới hạn buffer, một lần write và close |

Năm fragment H264 giữ nguyên 595 dòng từ hai backend. Khi mở rộng include, toàn bộ hai translation unit khớp byte với bản trước. Static pool, semaphore, callback và counter vẫn thuộc từng translation unit/process; không thêm singleton chung giữa backend.

Ba VPN broker giữ phần policy/admission tại chỗ và dùng chung đúng phần completion/wait/retirement. OCR chỉ chuẩn hóa khoảng trắng và viết tường minh phép chuyển `CGFloat` vốn được `CGRectMake` thực hiện. Diagnostic tiếp tục `va_start`/`va_end` trong chính hàm variadic cũ; chỉ đưa format cố định của từng frontend vào biến local trước thân chung. Không thêm hop queue hoặc frame hàm cho các fragment này.

Tổng chín source/header và tám fragment production giảm từ 5.179 xuống 4.475 dòng: **giảm ròng 704 dòng**. Số này không gồm test, script hay tài liệu; không phải số đo CPU/RSS/latency.

## Bằng chứng tương thích

- Hai source H264 khôi phục đầy đủ, giữ nguyên hash trước thay đổi. Các source check và runtime extraction cũ mở rộng include thật trước khi kiểm tra.
- Bảy source/header còn lại có hash toàn file, hash từng fragment, kiểm tra token của thân cũ và phép khôi phục toàn file. Chỉ cho phép khác biệt khoảng trắng/comment, cast `CGFloat` tương đương và cách cấp format cố định đã nêu.
- Cả chín bản trước được đối chiếu trực tiếp với commit `9823743d`. Các lớp audit cũ vẫn nhận source trước gói hợp nhất này.
- Giữ bộ 3.000 H264 TS golden cases cho cả root/TrollStore, raw ZXH2, active-slot retirement, deadline/pacing và socket fault tests.
- Thêm 2.000 cặp diagnostic trace cũ/mới: byte đầy đủ, prefix, varargs, Unicode/NUL/truncation, fallback/fd 0, không format khi cả hai open lỗi, lỗi formatter, short/zero/failing write và close. Chỉ thay selector main-thread và syscall/clock boundary bằng doubles trong mục tiêu portable.
- Workflow TrollStore theo dõi test mới; các fragment đều nằm dưới `shared/**` ở push và pull request.

Đủ 91 runner Windows có kết quả pass. Trong lượt toàn bộ cuối, OCR phát hiện lớp restore cũ chưa mở rộng fragment decode mới; đã nối lớp mới trước so hash gốc và chạy lại OCR thành công. Image storage hoàn tất assertion nhưng gặp `ENOTEMPTY` khi dọn thư mục tạm; chạy lại nguyên bản thành công. H264 và console/diagnostic pass MSVC thường và `/O2`; kiểm tra macro/assert 13 file, syntax 20 module JS, predecessor và dependency push/PR pass. Test diagnostic không áp đặt thứ tự đánh giá hai đối số PID/main-thread mà C/C++ không quy định; vẫn kiểm tra đầy đủ số lần gọi và thứ tự I/O. Apple/Objective-C++/Foundation/GCD/ImageIO/VideoToolbox, sanitizer và thiết bị vẫn cần CI/thiết bị xác nhận; Windows không thay thế các bước đó.

## Những phần còn giống nhau và lý do giữ

Rà lại 494 file native trong `shared`, `pccontrol`, `stream-app`, `tlinkauto-jsd`, `tlinkauto-binary`, `TLinkauto`, `appdelegate`, `license-authority`, `vpn-broker`. Loại SDK headers, vendor/framework/reference và TouchPOC khỏi kết luận triển khai. Tìm đoạn trùng liên file theo cửa sổ 18 dòng có nội dung, ít nhất 350 ký tự, sau khi bỏ comment; đọc thủ công các nhóm còn lại và các adapter có policy khác nhau. Đây là công cụ tìm ứng viên, không phải bằng chứng toán học rằng mọi dòng trong repository đều duy nhất.

| Còn lại | Quyết định |
|---|---|
| Hai `NSTask.h` | Khai báo private SDK/class, không phải hai runtime implementation. Giữ snapshot/header path tương thích |
| Footer alert của Add/Rename folder | Boilerplate UIKit; thao tác tạo/di chuyển và ownership của controller khác nhau. Không tạo abstraction mới chỉ để gom footer |
| Khởi tạo stream và release adapter ngắn | Orchestration theo backend và local state; phần thuật toán/payload/pacing thực sự đã dùng chung |
| In-process/helper/TrollStore entry points | Khác process, quyền, routing, thời hạn và lifetime; giữ adapter thay vì chọn một frontend làm fallback ngầm |
| RAW/typed, TS/Annex-B, protocol v1/v2 | Hợp đồng còn phục vụ client hiện tại; tên version không đồng nghĩa implementation thừa |
| Rootfull/rootless/roothide/TrollStore builds | Deployment/entitlement/package khác nhau, không phải phiên bản cũ để xóa |
| OpenCV/Vision/Tesseract và capture backend | Capability/chất lượng/nền tảng khác nhau; đổi engine cần quyết định sản phẩm và đo trên thiết bị |
| `test/fixtures/*legacy*`, `*before*` | Oracle đóng băng dùng kiểm tra tương thích, không được liên kết làm fallback production |
| UI mẫu trong comment, archive, SDK/vendor/TouchPOC | Không phải thuật toán production cần hợp nhất trong phạm vi đã thống nhất |

Sau các thay đổi trên, không còn nhóm trùng có lợi ích và điều kiện an toàn rõ ràng để tự động hợp nhất trong đợt này. Dừng triển khai nguồn tại đây. Các hạng mục đo đạc/thiết bị, thay đổi protocol hoặc policy trong performance audit vẫn giữ trạng thái riêng; không được coi là đã hoàn thành bởi việc gom mã.
