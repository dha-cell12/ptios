# Hợp nhất parser touch và hình học zoom — 24/12/2026

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `bcd6c623`.

## Phạm vi

Root và TrollStore trước đây có hai bản sao của parser gesture/zoom, công thức xếp ngón tay trên vòng tròn, nội suy bán kính, thứ tự kiểm tra tham số và vòng preflight toàn quỹ đạo. Hai bản hiện dùng chung:

- `shared/TLinkNativeTouchInput.h`: parser gesture và các parser số/integer của zoom bằng Foundation.
- `shared/TLinkNativeZoom.h`: plan, lỗi tham số, hình học, nội suy và preflight giới hạn 120 bước × 3 ngón.

Các tên helper tại frontend còn là adapter mỏng. Rootfull/rootless/roothide dùng cùng `pccontrol/Task.xm`; TrollStore dùng `streamd`. Mã tham chiếu đóng băng chỉ nằm trong test, không phải backend thứ hai được chọn khi chạy.

## Tương thích

Gesture tiếp tục dùng `floatValue`, kể cả quy tắc chuyển chuỗi không nghiêm ngặt hiện có. Zoom tiếp tục dùng `NSScanner`, yêu cầu đọc hết trường, số hữu hạn và integer trong dải `int`. Không chuyển gesture sang parser nghiêm ngặt của zoom.

Giữ nguyên thứ tự/thông điệp lỗi, defaults, giới hạn, thứ tự ngón và phép tính double, kể cả nội suy bán kính ở bước cuối. Preflight vẫn kiểm tra toàn bộ điểm trước DOWN và trả đúng bước/ID ngón đầu tiên vượt biên. Kích thước màn hình, timer, task/license, stop/deadline, counter và finally/catch nhả ngón vẫn do adapter hiện có quản lý. Root giữ timeline tuyệt đối; TrollStore giữ quy tắc sleep hiện tại. Preset tự nhiên nhẹ, JS, RAW task64 và recording không đổi giao thức.

Sửa một trường hợp input không hợp lệ: TrollStore kiểm tra `baseFinger > 20 - fingerCount` thay cho phép cộng có thể tràn khi ID gần `INT_MAX`. Input cực trị bị từ chối trước thao tác. Shared preflight cũng từ chối plan sai giới hạn hoặc mảng scratch quá nhỏ trước khi ghi điểm.

## Kiểm tra

Runner `scripts/check-touch-safety.mjs` biên dịch các helper geometry thực tế của root và TrollStore. Mỗi backend pass:

- 100.000 đối chiếu validation/thứ tự lỗi với mã đóng băng trước thay đổi.
- 10.000 đối chiếu vị trí từng ngón, nội suy bán kính, preflight và bước/ID lỗi đầu tiên; kiểm tra bit của các tọa độ và nội suy.
- ID cực trị, plan lỗi và mảng scratch thiếu dung lượng không bị ghi.
- Bộ kiểm tra touch trước đó: 7.000 helper/wire/state, 3.000 frame/HID, allocation rollback và 100.000 frame số cùng 100.000 RAW.

Cả bản MSVC thông thường và `/O2` đều pass. Baseline mới khôi phục chính xác hai file production trước thay đổi; hash các baseline cũ được giữ. JavaScript syntax, macro/assert trên tám file và hai bộ path filter push/PR cũng pass.

Đủ 91 runner Windows có kết quả pass: 90 pass trong lượt chạy song song; helper-change-wait chạy xong test nhưng gặp `EPERM` khi Windows xóa executable tạm, sau đó chạy lại nguyên runner thành công, không đổi mã helper.

macOS CI được bổ sung test Foundation với wrapper thực tế của hai frontend và parser cũ: 10.000 input sinh thêm, biên integer/float/Unicode/NUL/khoảng trắng, out pointer tùy chọn, input mutable và exception. Workflow TrollStore theo dõi cả test/fixture mới. Chưa chạy Foundation/ASan/UBSan hay build Apple tại máy Windows này; thao tác thực tế, phân bổ bộ nhớ và latency trên thiết bị còn cần xác nhận.
