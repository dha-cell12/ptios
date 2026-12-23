# Hợp nhất bộ dựng bảng điểm native — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `517d4da6`.

## Phạm vi

Ba request typed trước đây tự triển khai cập nhật vector, đếm điểm và saturation kích thước bảng: live color points, frame colors và frame pick-many. Live/frame color còn lặp cả format tọa độ, parse integer và kiểm tra RGB.

- `shared/TLinkNativePointTable.h` dùng chung phần giữ tối đa 512 điểm, đếm input tới sentinel 513 và cộng kích thước có kiểm tra tràn.
- `shared/TLinkNativeColorTable.h` dùng chung bước chuẩn bị điểm màu; các request giữ nguyên field, public method và policy riêng.

Rootfull/rootless/roothide dùng các header typed này. Adapter Foundation riêng của frontend TrollStore tiếp tục giữ hợp đồng hiện có.

## Tương thích

Giữ giới hạn bảng live 131.072 đơn vị ASCII và frame 32.768, cùng sentinel quá hạn tương ứng. Giới hạn ingress 8.192, ngưỡng validation, task/license, cancellation và wire/reply không đổi. Không thêm reserve hoặc đổi cách lưu vector.

Color tables tiếp tục chuẩn hóa tọa độ bằng formatter/strict integer hiện có, kiểm tra RGB và xử lý cả điểm đến sau khi prefix đã đầy. Frame pick-many giữ phép chuyển double và điều kiện bỏ qua sớm khi đồng thời count=513 và tableUnits=32769. Không dùng cutoff của pick-many cho color tables.

Giữ thứ tự cập nhật khi lỗi: validity trước; kích thước bảng trước `push_back`; point count sau khi `push_back` thành công. Nếu allocator ném lỗi, prefix cũ được giữ và phần accounting đã cập nhật vẫn giống mã trước. Helper cho phép allocator tùy chọn để test trực tiếp hành vi này.

## Kiểm tra

Oracle đóng băng ba request đầy đủ và thứ tự append trước thay đổi nằm trong `test/fixtures/native-point-tables-before-consolidation.inc`, có checksum riêng. `test/native-point-tables-test.cpp` được biên dịch cùng executable native-budget hiện có trong cả hai workflow.

- 1.000 chuỗi request live/frame/pick-many, đối chiếu sau mỗi điểm: nội dung prefix, count, units, validity và các metadata của bảng màu.
- Các mốc 0/1/511/512/513/514/800 điểm, fractional/signed-zero, NaN/infinity, integer cực trị và tọa độ lớn gây saturation ở cả hai byte cap.
- Color vẫn từ chối điểm lỗi đến muộn; pick-many giữ đúng điều kiện bỏ qua sớm.
- Mốc chính xác/vượt ngưỡng, `SIZE_MAX`, count/size độc lập và trường hợp cap bằng 0 của helper.
- Allocator từ chối lần cấp phát mới với vector rỗng/đã có điểm và RGB hợp lệ/không hợp lệ: đối chiếu thứ tự mutation với hàm cũ, giữ data pointer khi thất bại, phục hồi lần gọi sau và không còn block test sống.

Cả 91 runner Windows pass trong cùng lượt. Các ca tập trung pass ở MSVC thường và `/O2`; macro/assert trên tám file, cú pháp JS và path filter push/PR cũng pass. CI TrollStore theo dõi source, fixture mới và encoder điểm màu cũ dùng làm oracle. Các baseline audit trước không đổi hash kỳ vọng. Build Apple, Foundation/ASan/UBSan và hiệu quả trên thiết bị vẫn cần CI/thiết bị xác nhận.
