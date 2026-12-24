# Hợp nhất SAD ảnh xám

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `1765af43`.

`shared/TLinkGraySAD.h` chứa một lõi dùng chung cho hai hàm `zx_sad_match_region` ở Image và TemplateMatch. Lõi mượn các hàng ảnh xám qua giao diện Mat hiện có, duyệt candidate theo thứ tự hàng/cột, tính tổng chênh lệch tuyệt đối và cắt nhánh khi SAD đã bằng hoặc vượt điểm tốt nhất. OpenCV capture/decode/resize, cache, scale planner và task entry vẫn do các adapter hiện có xử lý.

## Hợp đồng được giữ

- Image kiểm tra native stop ở đầu hàng candidate và mỗi 32 hàng template, rồi consume toàn bộ chiều rộng trước khi lấy con trỏ hàng.
- TemplateMatch kiểm tra cả native và template request ở hai mốc trên; bên trong hàng, mỗi 4.096 pixel kiểm tra native stop rồi consume đúng phần còn lại của khối. Lõi nhận ba policy đồng bộ để giữ nguyên thứ tự này.
- Hàm chỉ thay vị trí tốt nhất khi điểm mới nhỏ hơn, giữ hit đầu tiên khi hòa điểm. Cắt nhánh theo hàng vẫn giữ nguyên, kể cả khi điểm bằng điểm tốt nhất.
- Cửa sổ không hợp lệ trả LLONG_MAX và ghi tọa độ 0. Stop hoặc ngoại lệ trước khi hoàn tất giữ nguyên các con trỏ output; con trỏ null hoặc hai output trỏ cùng ô nhớ giữ thứ tự ghi cũ.
- Các policy mượn owner request trong phạm vi lời gọi; không escape hay giữ thêm shared_ptr qua từng lần scan. Không cấp phát buffer trong lõi.
- Bộ đếm candidate dùng int64 để bước lớn không gây tràn `x += step`/`y += step`. Miền cũ có hành vi xác định được đối chiếu nguyên vẹn; trường hợp bước INT_MAX dùng kết quả độc lập, không chạy oracle cũ gây tràn.

## Kiểm tra

Runner template biên dịch trực tiếp hai thân adapter hiện tại và hai thân đầy đủ trước thay đổi, chỉ thay provider budget bằng probe. Ma trận 24.114 lượt so sánh cả điểm/vị trí, trạng thái output và toàn bộ trace lấy con trỏ hàng, stop, consume, budget còn lại, cancellation và ngoại lệ.

Các ca gồm stride có padding, dữ liệu ngẫu nhiên/đồng nhất, cửa sổ âm/rỗng/ngoài ảnh, template lớn hơn ảnh, kích thước suy biến, bước âm/0, nullable/aliased outputs, lỗi provider và các biên 32 hàng/4.095/4.096/4.097/8.191/8.192 pixel. Weak owner phải hết sau lời gọi thường và unwind. Các runner template/modern-image/native-budget hiện có vẫn kiểm tra golden SAD, orchestration, budget thật và cancellation.

Lớp khôi phục mới đảo chính xác hai thân hàm để trả toàn bộ source đã commit `1765af43`; lớp bitmap và các hash audit trước giữ nguyên. Fixture mới có checksum và trigger push/PR riêng. MSVC thường và `/O2`, macro/assert sáu file, JS syntax bốn file, whitespace và trigger dependency pass. Đủ 91 runner Windows có kết quả pass: helper-change-wait phải chạy lại một lần do Windows từ chối xóa executable tạm sau khi kiểm tra runtime đã xong; lượt chạy lại nguyên bản pass. Foundation/OpenCV thực, ASan/UBSan trên Apple và hiệu năng thiết bị cần CI/thiết bị xác nhận.
