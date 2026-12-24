# Hợp nhất phép cộng thời hạn chống tràn

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `8834eb8f`.

`shared/TLinkSaturatedTime.h` cung cấp phép cộng `uint64_t` bão hòa tại `UINT64_MAX`. Năm adapter hiện có gọi chung hàm này; caller tiếp tục quyết định đơn vị, giới hạn duration, cờ hợp lệ và so sánh hết hạn.

| Adapter public giữ nguyên | Chính sách giữ ở caller |
|---|---|
| `TLinkGestureTimeline::target` | Chia khoảng nguyên, phần dư, clamp step, thứ tự frame và endpoint theo nanosecond |
| `TLinkImageExpiry` | TTL millisecond, gồm TTL bằng 0 và mốc tối đa |
| `TLinkHelperIO::Deadline` | Timeout không dương không hợp lệ, clamp 30.000 ms, remaining và sender narrowing |
| `TLinkHelperRuntimeWindow` | Clamp 300.000 ms, giới hạn budget theo caller và so sánh expired |
| `TLinkLicenseRetry::Deadline` | Cộng delay vào mốc được caller cấp; policy retry, epoch và nguồn clock ở caller |

Hàm chung chỉ làm số học, không đọc clock, cấp phát hay giữ state. Không chuyển đổi giữa clock domain hoặc giữa millisecond/nanosecond. Layout, copy policy, kiểm tra stop và các đường wait vẫn thuộc adapter hiện có.

## Kiểm tra tương thích

- Fixture giữ nguyên toàn bộ năm class/function trước thay đổi; runner kiểm tra checksum trước khi biên dịch oracle.
- 100.000 cặp dữ liệu đối chiếu đủ năm adapter với oracle cũ; phép cộng còn được kiểm chứng độc lập bằng unsigned carry.
- Ma trận biên gồm 0, 30.000/300.000 và hai phía, `INT_MIN`/`INT_MAX`, `UINT_MAX`, `UINT64_MAX`, exact cap và overflow. Kiểm tra validity/remaining, zero duration, clock tại mốc cuối, endpoint và thứ tự target.
- `constexpr`, sizeof/alignment và deadline copy giữ được kiểm tra khi biên dịch. Cả hai đường cộng tới đúng maximum và cộng tràn đều trả đúng maximum.
- Năm header khôi phục đầy đủ khớp commit `8834eb8f`. Lớp kiểm tra bounded admission khôi phục phần time trước khi so hash gốc của image storage; hash gốc được giữ.
- Workflow TrollStore nhận thay đổi riêng của test và frozen fixture ở cả push lẫn pull request.

Đủ 91 runner Windows pass trong một lượt chạy. MSVC thường và `/O2` pass phần mới cùng bộ native-budget hiện có. Macro/assert chín file, syntax ba module JS, whitespace, khôi phục đủ năm header và dependency workflow push/PR đều pass. Apple/Objective-C++/Foundation/GCD/POSIX, sanitizer và hành vi thiết bị cần CI/thiết bị xác nhận. Đây là hợp nhất nguồn; chưa có đo đạc latency/RSS trên thiết bị cho thay đổi này.
