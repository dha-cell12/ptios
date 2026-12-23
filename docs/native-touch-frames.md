# Hợp nhất native touch frame — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `af0116a2`.

## Thay đổi

Trước đây root đã phát frame số; TrollStore vẫn format từng frame thành `NSString`, chuyển UTF8 rồi parse lại bằng định dạng RAW task10. TrollStore hiện có entry `POCPerformTouchFrame` dùng trực tiếp mảng `TLinkTouchPoint` trên stack. Entry RAW parse và gọi cùng phần phát HID này, giữ một transaction cấp phát/commit trạng thái ngón tay cho cả hai đường.

`shared/TLinkNativeTouchFrames.h` dùng chung quy tắc tọa độ và dựng frame nhiều ngón giữa root và TrollStore. Tọa độ vẫn làm tròn về đơn vị 1/10 trước khi cắt về pixel nguyên như RAW cũ; không đổi sang độ chính xác subpixel mới. Giữ clamp tọa độ âm về 0, mức tối đa 9999 pixel, tối đa 9 điểm/frame và ID ngón 0..19. Entry single-touch TrollStore giữ clamp ID cũ 0..99 trước bước kiểm tra; ID 20..99 vẫn bị từ chối. Root giữ chính sách ID nghiêm ngặt.

Tất cả điểm được kiểm tra trước khi tạo HID. Khi cấp phát parent/child hoặc ngón đang giữ thất bại, các tài nguyên tạm được nhả và trạng thái cũ không bị commit một phần. Thứ tự child, ngón đang giữ, UP/MOVE/DOWN và chẩn đoán indicator/zoom được giữ. NaN/infinity bị từ chối trước phép cast sang int; tọa độ hữu hạn rất lớn được chặn trước cast. Base finger cực trị bị từ chối trước phép cộng chỉ số.

## Tương thích

- Tap, swipe, gesture, zoom, batch và preset tự nhiên nhẹ tiếp tục qua các handler hiện có, với cổng task/license, thời gian, caller stop và cleanup hiện có.
- RAW task10, recording/playback và wire công khai vẫn dùng định dạng cũ. Không cần sửa script hoặc ghi lại bản ghi.
- Rootfull/rootless/roothide dùng cùng `pccontrol/Task.xm`; TrollStore dùng entry số mới trong `streamd`.
- Giữ các implementation đóng băng phục vụ test hồi quy. Lớp baseline mới khôi phục chính xác cả bốn file production trước thay đổi, thay vì thay hash kỳ vọng của các audit cũ.

## Kiểm tra

`node scripts/check-touch-safety.mjs` biên dịch các hàm injector và producer thực tế của cả hai backend với HID test double có đếm retain/release. Trên mỗi backend:

- 7.000 ca đối chiếu helper với formatter/RAW parser cũ: tọa độ biên, ID hợp lệ/không hợp lệ, thứ tự HID, ngón đã giữ và toàn bộ trạng thái sau thao tác.
- 3.000 ca frame số so với wire/HID, gồm cả ID lặp và quantization.
- Allocation rollback, NaN/infinity, ID cực trị, indicator gốc và bộ đếm zoom.
- 100.000 frame số và 100.000 frame RAW, kiểm tra không còn HID test resource sống sau mỗi frame; kiểm tra malformed/truncation sát trang nhớ bảo vệ.

Đã có kết quả pass cho cả 91 runner Windows: 90 pass ở lượt tổng, check Zoom P1 được cập nhật từ giả định formatter RAW sang builder số và chạy lại pass. Mười runner đầu được chạy lại sau thay đổi cuối ở builder, đều pass. Kiểm tra cú pháp JavaScript, macro/assert trên sáu file và whitespace cũng pass.

Runner touch có sẵn trong cả workflow root và TrollStore; macOS chạy cùng test với ASan/UBSan. Build Apple, private HID và chuyển động thực tế trên thiết bị vẫn cần CI/thiết bị xác nhận. Thay đổi loại bỏ bước format/UTF8/parse của frame native TrollStore; chưa có số đo allocation, latency hay RSS trên thiết bị.
