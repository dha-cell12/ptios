# Hợp nhất kiểm tra dung lượng

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `d624244a`.

`shared/TLinkBoundedSize.h` dùng chung bước cộng có kiểm tra trước phép cộng, rồi cung cấp hai policy: giữ số đã nhận và cờ lỗi terminal cho quota, hoặc trả sentinel `limit + 1` cho request plan. Sáu header native/JSON gọi lõi này thay cho các bản tính giới hạn riêng.

## Các đường đã chuyển

- Native ingress: fixed overhead và các trường mã hóa, giữ custom limit và giới hạn 8192 mặc định.
- Bảng điểm: giữ cap riêng 32768/131072, prefix 512 điểm và count 513. Byte accounting vẫn cập nhật trước push_back; count vẫn cập nhật sau khi push thành công.
- Batch touch: giữ prefix 2 đơn vị, separator từ command thứ hai, count và sentinel 8193.
- Frame image: region/scalar units vẫn cộng trước parser, giữ cap/sentinel và tiếp tục kiểm tra các trường sau khi đã vượt dung lượng.
- AX JSON và persistence JSON: từ chối giữ nguyên byte count đã nhận, lần từ chối đầu đặt lỗi sticky; các lần append sau vẫn bị từ chối, kể cả append 0. Persistence vẫn hỗ trợ `fail()` chủ động và limit SIZE_MAX; AX giữ cap JSON 786426.

Caller tiếp tục quyết định đơn vị byte/UTF16/ASCII, overhead, giới hạn riêng và thứ tự validation. Helper không cấp phát, không giữ state hoặc đổi locale/errno. Layout/state của hai class quota được giữ nguyên; không thêm member để lưu một bản sao limit.

## Kiểm tra

Runner native-budget biên dịch thêm `test/bounded-size-safety-test.cpp`. Oracle đóng băng nguyên sáu header trước thay đổi, chỉ bỏ include/guard để đặt trong namespace riêng.

- 100.000 ca số học và ingress. Oracle unsigned carry kiểm tra tràn độc lập; có sáu cap saturation từ 0 tới SIZE_MAX-1 và quota/input limit SIZE_MAX.
- 10.000 chuỗi batch, mỗi chuỗi 32 command; biên chính xác 8192/8193, separator và lỗi sticky sau các lần append tiếp theo.
- 10.000 request frame tái sử dụng, mỗi request 16 trường; giữ field khi parse lỗi, NaN/inf/underflow, integer ngoài dải, errno, vùng i ngoài 0..3 và các trạng thái byte saturation.
- Bảng điểm có allocator kiểm soát: lỗi push giữ đúng byte/count/vector prefix và có thể tiếp tục; cuối scope không còn allocation test sống.
- 10.000 chuỗi quota AX/persistence với byte count/cờ lỗi đầy đủ; cap 0/1/4 MiB/32 MiB/SIZE_MAX, terminal rejection và sizeof class cũ/mới.

Cả 91 runner Windows pass trong cùng một lượt. MSVC thường và `/O2` pass các ca mới và kiểm tra native-budget hiện có. Lớp khôi phục sáu header khớp commit `d624244a`; kiểm tra persistence vẫn dùng hash audit gốc sau khi đảo lớp thay đổi này. Macro/assert mười file, JS syntax ba file, whitespace và dependency push/PR pass. Foundation/ARC, stream IO thực, ASan/UBSan trên Apple và số đo thiết bị cần CI/thiết bị xác nhận.
