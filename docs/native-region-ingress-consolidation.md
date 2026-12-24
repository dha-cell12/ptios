# Hợp nhất ROI và kiểm tra đầu vào native — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `19f5e9a0`.

## Phạm vi

`shared/TLinkNativeRegion.h` dùng chung cách chuẩn hóa vùng x/y/width/height của bốn request typed: live color range/multi và frame search/multi. `shared/TLinkNativeIngress.h` dùng chung phép kiểm tra kích thước của 11 hàm InputFits thuộc color, frame, gesture, image-capture và OCR.

Các adapter vẫn tính overhead và độ dài từng trường theo hợp đồng riêng, rồi truyền chúng vào helper. Helper trừ dần dung lượng còn lại, từ chối trước phép trừ nếu không đủ, thay cho các bản sao cộng tổng hoặc trừ offset. Không cấp phát heap hay giữ state giữa request.

Đây là các header typed dùng cho rootfull/rootless/roothide. Frontend Foundation của TrollStore tiếp tục giữ adapter hiện có; bộ kiểm tra native của workflow TrollStore cũng biên dịch các test chung này.

## Tương thích

- Live color giữ formatter `%.0f` và strict integer parser. Trường integer không đổi khi chuyển đổi thất bại; cờ validity được tính mới cho mỗi lần setRegion. Multi vẫn đếm cả text đã format nhưng vượt dải int.
- Frame giữ double đã làm tròn và byte count của formatter, gồm số 0 âm và NaN khi input không hữu hạn. Không chuyển ROI của frame qua integer parser.
- Giữ các ngưỡng/overhead 8.192 tại adapter, giới hạn tùy chọn của image-capture, thứ tự và giá trị độ dài field. Helper xử lý cả fixed/field/limit gần `SIZE_MAX` mà không cộng tràn.
- Đơn vị độ dài tiếp tục do caller cung cấp; các kiểm tra UTF8 byte riêng vẫn ở đường hiện có. Không gộp giới hạn ký tự và byte thành một chính sách mới.
- Struct/public method, validation theo từng API, pixel scaling/clamping, scan order, capture backend, task/license, deadline/cancellation và wire/reply giữ nguyên.

## Kiểm tra

Oracle đóng băng từ commit nền gồm bốn request ROI đầy đủ, các parameter check và 11 phép kiểm tra đầu vào. Fixture có checksum riêng trong runner native-budget; các baseline audit cũ không đổi hash.

- 10.000 lần cập nhật ROI trên các request được tái sử dụng: so từng field, validity, region units và kết quả parameter validation với mã cũ. Bao gồm fractional/half-tie, số 0 âm, nonfinite, cực trị integer và double/subnormal.
- 100.000 ca đối chiếu cả 11 InputFits với phiên bản cũ và kiểm tra helper chung bằng một oracle cộng tổng có chặn tràn độc lập.
- Biên vừa đủ/vượt 8.192 được xác định từ oracle cũ cho từng API; thử ID âm/0/cực trị, `SIZE_MAX`, custom limit 0/1/10/11/8192/max và tổng max+1.
- Các bộ kiểm tra codec số, bảng điểm, native budget, typed bridge, toast và touch profile hiện có tiếp tục chạy.

Cả 91 runner Windows pass trong cùng lượt. Các kiểm tra tập trung pass ở MSVC thường và `/O2`; macro/assert 16 file, JavaScript syntax, whitespace và bộ lọc source/fixture push/PR đều pass. Native-budget biên dịch thêm translation unit test ROI/ingress trên cả hai workflow. Build Apple, Foundation/ASan/UBSan và hiệu quả thực tế trên thiết bị vẫn cần CI/thiết bị xác nhận.
