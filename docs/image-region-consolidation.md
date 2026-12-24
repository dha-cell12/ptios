# Hợp nhất cắt vùng ảnh — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `5ed7f3d4`.

## Thay đổi

`shared/TLinkImageRegion.h` dùng chung quy tắc cắt vùng cho native image capture, color ROI, frame search và adapter CGRect của TrollStore. Giữ struct/call site và policy pixel/memory tại từng caller; helper chỉ kiểm tra kích thước dương, origin và extent.

Giữ quy tắc legacy: caller có thể yêu cầu clamp origin hoặc từ chối origin ngoài ảnh; width/height không dương lấy phần ảnh còn lại. Extent lớn được so với `screenWidth - x`/`screenHeight - y`, không tính `x + width` có thể tràn.

Adapter TrollStore giữ phép cắt phần thập phân về phía 0 trước khi clamp. Kiểm tra giá trị sau `trunc()` giúp giữ cả các giá trị có phần thập phân vượt `INT_MAX`/`INT_MIN` nhưng kết quả integer vẫn hợp lệ. NaN/infinity hoặc kết quả ngoài dải int trả CGRectZero trước phép cast; các caller hiện có tiếp tục báo lỗi crop theo đường cũ. Trường hợp input trước đây gây phép cộng tràn được xử lý bằng extent còn lại.

## Tương thích

- Native capture vẫn xóa output khi geometry sai; color ROI vẫn giữ output khi bị từ chối. Ngưỡng 8 Mi pixel của color vẫn được kiểm tra tại wrapper, không áp dụng nhầm sang capture.
- Frame search giữ đổi tọa độ, scan order, RGB, stride, work/cancel và output. Geometry không dương được từ chối trước khi đọc pixel; điều kiện geometry hợp lệ vẫn là trách nhiệm của adapter.
- Phần CGImage/UIImage ownership, capture provider, task/license, deadline, wire, timing và response formatter không đổi.
- Baseline mới khôi phục nguyên vẹn toàn file server trước thay đổi để giữ các audit cũ. Không sửa hash kỳ vọng của baseline trước và không dùng bản cũ làm fallback runtime.

## Kiểm tra

Runner modern-image biên dịch thêm `test/native-image-region-test.cpp` và trích xuất hàm CGRect hiện tại của TrollStore, với các struct CG double trong fixture portable. Oracle giữ nguyên các hàm cũ và toàn bộ frame search trước thay đổi.

- 100.000 ca capture/color: origin trong/ngoài ảnh, clamp bật/tắt, strict ROI thành công, integer cực trị, dimension/cap và trạng thái output khi lỗi.
- 50.000 ca adapter CGRect thực tế so với bản cũ trong miền cast/cộng integer xác định; giữ phần thập phân và quy tắc clamp.
- NaN/infinity, số quá lớn, biên truncation quanh INT_MIN/INT_MAX và extents trước đây có thể cộng tràn. Các miền undefined cũ được kiểm tra bằng kết quả từ chối hoặc oracle capture vốn dùng phép trừ an toàn.
- 10.000 ca frame search hoàn chỉnh: vị trí/RGB, sentinel output, work limit và parent cancellation, kể cả invalid scale và padded stride.

Đủ 91 runner Windows có kết quả pass. Modern-image được chạy lại ở MSVC thường và `/O2` sau khi tăng mẫu origin hợp lệ và strict ROI; cả hai pass. Macro/assert tám file, JS syntax, whitespace và trigger source/fixture push/PR pass. Các fixture dùng source hiện tại; phần khôi phục server và checksum oracle có guard riêng. Build Apple, Foundation/ASan/UBSan, UIKit thực và số đo thiết bị vẫn cần CI/thiết bị xác nhận.
