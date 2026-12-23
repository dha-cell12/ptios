# Hợp nhất codec số native — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `e5101c36`.

## Thay đổi

Gom phần đọc số theo locale C, format/parse tương thích và đếm độ dài integer về `shared/TLinkNativeNumber.h`. Các helper touch/frame hiện gọi cùng codec; các phép tính kích thước request color, frame-image và OCR dùng chung bộ đếm integer.

Các header được cập nhật: `TLinkNativeTouchRequest.h`, `TLinkNativeFramePick.h`, `TLinkNativeColorPoints.h`, `TLinkNativeColorMulti.h`, `TLinkNativeFrameImage.h`, `TLinkNativeOCRInput.h` và codec chung. Đây là các đường typed native của rootfull/rootless/roothide. Frontend TrollStore tiếp tục dùng các adapter Foundation hiện có.

Mỗi điểm trong bảng màu live trước đây gọi `snprintf` ba lần chỉ để đếm ký tự RGB. Bước này hiện tính trực tiếp từ integer, xử lý đúng cả `INT_MIN` bằng magnitude unsigned. Cùng bộ đếm thay các bản sao touch/frame và các format chỉ để đếm mode/skip, bốn field frame-image, sáu field OCR. Không tạo chuỗi tạm cho các phép đếm này.

## Tương thích

- Touch giữ format hai chữ số thập phân, lựa chọn đọc float rồi mở rộng double hoặc đọc double trực tiếp. NaN/infinity được giữ cho gate tham số hiện có; số byte trả ra vẫn bằng 0 khi input không hữu hạn.
- Frame giữ format không có chữ số thập phân, đọc double, trả NaN cho input không hữu hạn. Giữ dấu của số 0, cách xử lý half-tie và byte count của chuỗi đã format.
- Locale C bất biến dùng chung vẫn được tạo một lần mỗi process trên Darwin/Windows. Không đổi locale của process hay thread trong production.
- Giữ giới hạn ingress 8.192 byte, giới hạn/saturation bảng điểm, thứ tự validation, task/license, cancellation và kết quả structured/RAW hiện có.
- Các biến thể có semantics riêng vẫn giữ adapter: integer strict của color, duration clamp, parser Foundation zoom/gesture và phép chuyển image-capture. Không thay format/parse bằng `round()`.

## Kiểm tra

`test/native-number-codec-test.cpp` được biên dịch cùng executable native-budget trong cả hai workflow. Oracle đóng băng từ commit nền nằm tại `test/fixtures/native-number-before-consolidation.inc`, có checksum riêng trong runner; không thay hash của các baseline audit trước.

- 100.000 input double hữu hạn sinh từ bit pattern và integer đầy đủ dải: đối chiếu touch/frame, narrow/wide, byte count và các alias đếm độ dài.
- Số 0 âm, NaN/infinity, overflow khi đọc float, cực trị/subnormal và các giá trị sát half-tie; kết quả hữu hạn/zero/infinity được so từng bit.
- Năm numeric locale khả dụng trên Windows cùng các chế độ làm tròn được hỗ trợ; test khôi phục locale/rounding trước các nhóm kiểm tra tiếp theo.
- 10.000 ca bảng màu và input size: đủ field/request, điểm 512/513, dữ liệu không hợp lệ, saturation, `SIZE_MAX`, biên đúng/vượt 8.192 byte cho image/OCR.
- Native-budget, touch-profile, toast và các nhóm kiểm tra typed có sẵn tiếp tục chạy.

Toàn bộ 91 runner Windows pass trong cùng lượt chạy, không có failure. Các kiểm tra tập trung cũng pass trên MSVC thường và `/O2`; macro/assert trên mười file, JavaScript syntax và bộ lọc push/PR đều pass. Workflow TrollStore đã theo dõi cả source và fixture numeric mới, tránh bỏ sót commit chỉ sửa test. Build Apple, Foundation/sanitizer và số đo latency/allocation trên thiết bị vẫn cần CI/thiết bị xác nhận.
