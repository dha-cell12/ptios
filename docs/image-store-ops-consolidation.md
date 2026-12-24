# Hợp nhất thao tác kho ảnh và cache

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `f11bf90a`.

`shared/TLinkImageStoreOps.h` cung cấp ba thao tác dùng chung: release single/all/scoped, xóa theo điều kiện và chọn phần tử cũ nhất. Image dùng chúng cho release ảnh/frame, dọn frame hết hạn và trim frame; template LRU dùng cùng bước chọn phần tử để loại khỏi cache.

## Hợp đồng được giữ

- Release scoped-all thu thập toàn bộ ID phù hợp trước khi xóa. Lỗi cấp phát ID hoặc predicate ở bước này giữ nguyên kho. Single và global-all giữ short circuit: không gọi predicate khi scope không yêu cầu, ID không tồn tại hoặc đã chọn xóa toàn bộ.
- Release frame vẫn đặt lại expiry timer đúng một lần; release image giữ nguyên frame/timer. Lỗi timer sau khi đã xóa giữ tác động đã hoàn tất như trước.
- Dọn expiry giữ thứ tự iterator và xóa từng phần tử khi duyệt. Nếu predicate ném ngoại lệ, prefix đã xóa vẫn được giữ; khác với bước chuẩn bị scoped-all.
- Trim frame giữ thứ tự `createdAtMs`, hòa thời gian chọn ID nhỏ hơn. Template LRU giữ age và thứ tự map khi hòa; get/put/capacity và lifetime của giá trị không đổi. Việc xóa chỉ xảy ra sau khi tìm xong phần tử cũ nhất.
- Caller vẫn giữ queue/lock, owner tuple, task/license, RAW/JS reply và memory ledger. Reader đang giữ shared payload tiếp tục giữ charge sau release/expiry/eviction.
- Predicate owner được tạo trước Objective-C block và chỉ mượn request trong lời gọi `TLinkNativeDispatchSync` đồng bộ. Lambda không capture biến kết quả `__block`; helper không giữ callback hay reference sau lời gọi.

## Kiểm tra

Runner image-storage biên dịch các thân release/cleanup/trim hiện tại và bản đầy đủ trước thay đổi. Fixture portable chỉ đổi dispatch thành thực thi đồng bộ và ghi trace predicate; mục tiêu Foundation tiếp tục biên dịch Objective-C block thật.

- 20.000 ca đối chiếu trạng thái ảnh/frame, số xóa, owner predicate và thứ tự gọi, timer, exception và held-reader charges. Có scope rỗng, owner không khớp, whitespace/NUL, expiry và tie theo ID.
- 585 lịch cấp phát/success/failure ở bảng ID với allocator kiểm soát; lỗi trước xóa giữ nguyên toàn bộ map, không còn allocation test sống.
- 48 nhánh fault predicate/comparison: scoped release, chọn oldest và expiry-prefix unwind; thêm nhánh không được gọi predicate và kho rỗng.
- 100.000 thao tác LRU so với nguyên class cũ: put/get/replace/evict/clear, nhiều capacity và reader giữ giá trị qua eviction; cuối test không còn charge hay value owner sống.
- Cả 91 runner Windows pass trong cùng một lượt. MSVC thường và `/O2` pass các ca mới cùng kiểm tra image-storage/template/SAD hiện có. Source hai file khôi phục khớp bản commit `f11bf90a`. Macro/assert sáu file, JS syntax bốn file, whitespace và dependency push/PR cho core/portable/Foundation fixture đều pass. Foundation/ARC/GCD/OpenCV, ASan/UBSan trên Apple và số đo thiết bị cần CI/thiết bị xác nhận.
