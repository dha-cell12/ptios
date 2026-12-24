# Rà soát frame OCR và cancellation của TrollStore

Ngày 25/12/2026. Kiểm tra source trong worktree hiện tại, bao gồm thay đổi frame lifecycle chưa commit. Đây là kết luận rà soát tĩnh; chưa chạy Apple runtime hay kiểm thử trên thiết bị.

Lưu ý lịch sử: nội dung dưới đây mô tả source trước đợt [Production Correctness](trollstore-frame-production-correctness.md). Đợt đó sửa cancellation của adapter frame và transaction reservation/publication, đồng thời thay fixture để đi qua session/entry production. Chưa nghiệm thu Apple runtime. Phát hiện task 91 OCR/worker vẫn còn hiệu lực và nằm ngoài phạm vi đợt sửa này.

## P1: OCR không đọc frame được yêu cầu

Đường gọi production:

`device.ocrFrame(frameId, options)` → `TLinkScriptTaskResult(..., 91, body)` → `TLinkHandleTaskLine` → `TLinkHandleTesseractOCRCompat` → `TLinkRunOCRWorkerProcess` → tiến trình mới → `TLinkHandleTesseractOCRCompatInProcess`.

Trong `stream-app/streamd/POCSocketServer.mm`, binding `ocrFrame` gửi đủ 13 trường, gồm frame ID và maxAgeMs. Nhưng handler worker chỉ kiểm tra số trường rồi đọc từ `parts[1]`; không lookup `parts[0]`, không kiểm tra `parts[12]` và không dùng `TLinkFrameForId`. Worker gọi `TLinkCaptureScreenImage`, crop ảnh vừa chụp và gọi `TLinkRunTrueTesseractOCR(..., 0, captureMs)`: tuổi frame đầu vào bị gán bằng 0.

Hệ quả:

- Capture màn hình A, đổi sang B rồi OCR frame A có thể trả chữ của B.
- ID không tồn tại, đã release hoặc hết TTL không bị từ chối vì lý do frame ở đường OCR này; nếu capture/engine thành công, yêu cầu vẫn có thể thành công.
- `device.ocr()` capture một frame trước, nhưng worker không dùng frame đó và lại capture thêm.
- TTL, held-reader charge và compute admission mới của store không bảo vệ nguồn ảnh OCR này. Owner scope quanh task 91 không chuyển frame qua ranh giới tiến trình.

Cần resolve và giữ owning snapshot ở streamd, kiểm tra TTL/maxAge trước dispatch và trước trả thành công, rồi chuyển đúng ảnh/ROI của snapshot sang worker bằng transport có ownership và giới hạn rõ ràng. Worker là tiến trình mới nên chỉ gửi frame ID không thể truy cập store trong RAM của parent. Không fallback sang chụp màn hình mới khi frame không hợp lệ. Giữ wire/metadata công khai, nhưng tính age bằng monotonic timestamp của frame thực sự được dùng.

## P1: Cancellation của script chưa nối vào đường frame production

`TLinkScriptTaskResult` kiểm tra stop trước entry. `TLinkScriptRunOwnedFrameTask` trong `stream-app/streamd/TLinkFrameStore.inc` chỉ bind owner TLS. `TLinkScriptRunTaskForSession` cho các task frame/91 đi thẳng qua fast path; helper stop scope chỉ dành cho các task helper khác. Vòng evaluate script không cài native budget cho các lời gọi frame này.

Trong `shared/TLinkNativeBudget.h`, `TLinkNativeStopped()` chỉ đọc native budget TLS và trả false khi không có budget. Vì vậy các checkpoint mới trong capture/materialization/success không tự thấy `session.stopRequested` trong đường script thông thường. Không thể suy ra cancellation chỉ từ việc handler có gọi hàm này.

Một phần bảo vệ đã có thực tế: publish kiểm tra `session.stopRequested`, `frameRunOpen` và generation dưới session lock; cleanup đóng lượt và gỡ frame. Điều này chặn publication muộn nhưng không dừng compute đang chạy trên snapshot đã giữ, cũng không bảo đảm từ chối kết quả sau stop.

Ngoài ra, `TLinkRunOCRWorkerProcess` chỉ poll `waitpid` tối đa 400 lần, ngủ 50 ms mỗi lần, rồi kill khi hết vòng. Không có kiểm tra stop của caller hay deadline của frame. Các vòng scale/SAD trong `TLinkFindImageResponse` và `TLinkFindTemplateInRGBA` cũng không poll cancellation. Chỉ bind token ở entry vẫn chưa đủ để các vòng đó dừng sớm.

Cần bind context cancellation/deadline từ session/run vào entry thật, giữ parent budget nếu có, propagate qua queue bằng owning context và qua process bằng cơ chế riêng. Parent phải ngừng chờ và thu hồi đúng worker khi bị hủy; child không thừa kế TLS qua `posix_spawn`. Thêm checkpoint giữa các bước và trong vòng compute có thể ngắt; từ chối late success. Cleanup/release phải tiếp tục hoạt động sau cancellation. Không hứa preempt lời gọi UIKit/CoreGraphics/engine opaque; phải phân biệt kiểm tra boundary với khả năng ngắt bên trong.

## Giới hạn của bộ test hiện tại

`test/trollstore-frame-runtime-test.mm` định nghĩa lại `TLinkNativeStopped()` bằng biến `cancelled` của fixture và thay `TLinkScriptRunTaskForSession` bằng dispatcher chỉ chạy capture/release. Runner không extract task-91 handler hay OCR worker. Vì vậy test này kiểm chứng store, timer, owner scope, publication fence và phản ứng với tín hiệu cancellation được tiêm; nó không kiểm chứng cầu nối production từ yêu cầu stop của script tới native budget/worker, cũng không kiểm chứng ảnh đầu vào OCR.

Kết quả pass của portable core/fixture trước đó vẫn có giá trị trong phạm vi đó. Hai P1 trên chưa được nghiệm thu.

## Kiểm thử cần có khi sửa

1. Đi qua binding/dispatcher thật: capture ảnh A, đổi capture provider sang B, OCR ID A và xác nhận bytes/ROI engine nhận là A; không có lần recapture. Kiểm tra cả `device.ocr()`.
2. ID thiếu/released/expired và maxAge vượt hạn phải lỗi trước khởi chạy engine; không capture fallback. Kiểm tra expiry trong hàng đợi, trong worker và trước trả kết quả.
3. Qua session thật: stop trước entry, trong capture/render, giữa scale/SAD, khi worker đang chạy và ngay trước success. Kiểm tra đúng token/run, parent deadline, nested scope và không ảnh hưởng run mới.
4. Dùng tiến trình con thật có thể giữ chờ: cancellation phải retire/reap đúng PID, dọn transport/temp file, không nhận late success; lỗi/NS/C++ unwind không rò FD/slot/charge.
5. Giữ reader qua release/expiry phải giữ payload đến khi xử lý/dọn xong, rồi ledger về 0; release-owned vẫn chạy sau stop.
