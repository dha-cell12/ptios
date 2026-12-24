# Hợp nhất lõi dò màu

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `9fcf9c6b`.

`shared/TLinkColorPixels.h` dùng chung công thức so khớp màu và ba vòng duyệt: tìm khoảng RGB, tìm cụm điểm và kiểm tra bảng điểm. Sáu adapter live/frame gọi lõi này thay cho các vòng duyệt riêng. Hàm `TLinkColorMatches` của TrollStore cũng gọi cùng công thức RGB/similarity; các vòng duyệt dùng provider ảnh riêng của TrollStore vẫn ở adapter hiện có.

View chỉ mượn con trỏ pixel, stride theo byte và origin của crop. RGBA/BGRA cùng quy tắc kiểm tra stop cuối được chọn khi biên dịch. Lõi không giữ state giữa request, không cấp phát buffer hay chuyển đổi ảnh. Phép duyệt và cộng skip dùng int64 như đường live hiện có.

## Hợp đồng được giữ

- Live range/multi kiểm tra stop trước mỗi hàng và thêm lần cuối sau hit/miss. Output hit đã được ghi trước lần kiểm tra cuối, kể cả nếu lần này báo stop hoặc ném ngoại lệ. Frame range/multi giữ hành vi không có lần kiểm tra cuối này.
- Kiểm tra tọa độ/scale/ROI, chuẩn bị anchor, đổi offset, byte/table/pixel cap và thứ tự báo lỗi vẫn thuộc adapter. Frame kiểm tra tọa độ từng điểm trước consume; điểm không hợp lệ trả không khớp mà chưa đọc pixel hay tiêu thụ work.
- Thứ tự hàng/cột/điểm, vị trí hit đầu tiên, RGB, stride có padding, crop origin và các trường output không bị ghi khi miss/stop/throw giữ nguyên.
- Budget, deadline, admission, ownership ảnh/frame, task/license, RAW/JS wire và preset thao tác giữ ở các caller hiện có.
- Fixture cũ chỉ là oracle kiểm tra. Lớp khôi phục server đảo đúng include và hàm TrollStore, khôi phục nguyên vẹn file trước thay đổi; các hash audit trước được giữ nguyên.

## Kiểm tra

Runner modern-image biên dịch cả sáu thân adapter hiện tại với request probe xác định, so với sáu thân hàm trước thay đổi. Probe ghi thứ tự stop/consume, work còn lại, cancellation, exhaustion và ngoại lệ. Các bộ kiểm tra hiện có tiếp tục dùng `TLinkColorRequest` production và adapter thực tế.

- 109.948 đối chiếu adapter hoàn chỉnh: kết quả và các trường sentinel, RGBA/BGRA, padded stride, crop khác origin, scale, tọa độ lỗi, signed offset, work/cancel/throw và thứ tự publication.
- 100.000 đối chiếu hàm TrollStore trích từ production với công thức cũ: RGB riêng biệt, hai mode, tolerance thập phân và nhánh similarity mặc định/nonfinite.
- Ca độc lập phân biệt byte màu/alpha, chứng minh live/frame giữ terminal-stop khác nhau, từ chối điểm lỗi trước consume/đọc pixel, INT_MAX skip/origin và đối chiếu budget production.
- Đủ 91 runner Windows pass trong cùng một lượt. MSVC thường và `/O2` pass các ca mới; macro/assert mười file, JS syntax bốn file, whitespace và trigger dependency push/PR pass. Server khôi phục khớp toàn bộ bản đã commit `9fcf9c6b`. Foundation/CoreGraphics/ARC, ASan/UBSan trên Apple và hiệu năng thiết bị cần CI/thiết bị xác nhận.
