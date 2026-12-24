# Hợp nhất context scope

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `93adbb8f`.

`shared/TLinkScopedSlot.h` dùng chung bước giữ parent, đặt giá trị mới và khôi phục khi thoát scope. Năm class scope hiện có giữ nguyên tên và constructor; getter TLS vẫn tách riêng và giữ linkage inline bên ngoài để cùng slot qua nhiều translation unit.

| Scope | Getter giữ nguyên | Giá trị |
|---|---|---|
| Native budget | TLinkNativeBudgetSlot | shared_ptr sở hữu |
| Template | TLinkTemplateRequestSlot | shared_ptr sở hữu |
| Modern image | TLinkModernImageSlot | shared_ptr sở hữu |
| Vision | TLinkVisionSlot | shared_ptr sở hữu |
| Capture receiver | TLinkCaptureReceiverSlot | con trỏ mượn |

Getter là template argument khi biên dịch, không thêm con trỏ getter vào từng scope. State vẫn chỉ giữ giá trị parent. Scope tiếp tục không copy/move và gắn với thread thực thi; caller vẫn truyền context tường minh khi sang worker.

## Hợp đồng được giữ

- Copy parent trước khi đặt incoming value, rồi move parent trở lại khi hủy scope. Scope null, cùng giá trị và scope lồng nhau giữ đúng ownership/use count.
- Parent đã nằm trong slot trước khi deleter của giá trị bị thay thế chạy. Deleter có thể tạo scope lồng nhau hoặc thay slot trực tiếp; tác động reentry giữ như trước.
- C++ unwind vẫn chạy restore. Getter của nhánh khác và TLS của worker độc lập; các getter public hiện có không bị thay bằng một slot chung.
- Capture scope chỉ lưu/khôi phục con trỏ; lease/POSIX ownership, file/descriptor cleanup, budget, task/license, queue và wire ở caller giữ nguyên.

## Kiểm tra

Runner native-budget biên dịch nguyên năm class trước thay đổi làm oracle. Mục tiêu portable dùng getter/class capture thực tế trích từ header với lease type kiểm soát để kiểm tra con trỏ mượn; mục tiêu owned-capture macOS vẫn biên dịch toàn bộ header/POSIX thật.

- 4.000 cặp trace shared-owner: nested/null/same-value/unwind, weak expiry, use count và thứ tự deleter nhìn thấy parent.
- Deleter reentry có cả scope lồng nhau lẫn thay slot trực tiếp, đối chiếu đầy đủ với bản cũ.
- 1.000 cặp capture scope qua null/unwind và đọc từ translation unit khác; các con trỏ mượn không bị giải phóng.
- Hai translation unit cùng đọc/đặt cả năm slot, peer callback ném exception và worker không kế thừa/thay TLS của caller.
- sizeof/alignment của shared scopes và sizeof capture scope giữ nguyên; cuối test scratch bytes cân bằng và Vision admission trả đủ slot.

Đủ 91 runner Windows có kết quả pass. Helper-client-admission đã xong runtime nhưng gặp EPERM khi xóa executable tạm; lượt chạy lại nguyên bản pass. MSVC thường và `/O2` pass phần mới cùng kiểm tra native-budget hiện có. Khôi phục năm header khớp commit `93adbb8f`, giữ lớp kiểm tra store/SAD/bitmap cũ. Macro/assert 11 file, JS syntax bốn file, whitespace và dependency push/PR pass. Objective-C++/NSException, Foundation/GCD/POSIX, ASan/UBSan trên Apple và hành vi thiết bị cần CI/thiết bị xác nhận.
