# Hợp nhất atomic admission

Nhánh: `codex/consolidate-legacy-implementations`. Nền trước thay đổi: `d9dc19b3`.

`shared/TLinkBoundedAdmission.h` chứa vòng load/compare-exchange dùng chung cho image compute, OCR, event poll và license authority. Caller truyền đúng kiểu counter/cap và memory order khi biên dịch. Helper dùng giá trị expected được CAS cập nhật khi có tranh chấp hoặc spurious failure; không reload hoặc sửa counter khi từ chối.

| Adapter | Limit | Load / CAS | Trả slot |
|---|---|---|---|
| Image compute | 2 unsigned | relaxed / acquire | fetch_sub release hiện có |
| OCR | 2 unsigned | seq_cst / seq_cst | destructor chỉ trả khi admitted |
| Event poll | int, mặc định 8 | seq_cst / seq_cst | finish/cancel qua ended.exchange, đúng một lần |
| License authority | 8 unsigned | seq_cst / seq_cst | release hiện có |

Class/field, copy/move restrictions, owner lifetime và đường release giữ nguyên. Không thêm allocation hay member state. Event vẫn có thể trả admission ngay khi cancel; đây là slot admission của waiter. Queue/provider, task/license policy, timeout và wire vẫn do caller quản lý.

## Kiểm tra

Fixture đóng băng nguyên bốn class cũ. Runner native-budget còn trích nguyên thân bốn vòng CAS cũ để chạy trên atomic probe kiểm soát spurious failure, expected-value update và memory order. Mục tiêu dùng std::atomic thật tiếp tục chạy song song.

- 40.000 trace cũ/mới: load, expected/desired, CAS retry và memory order; signed/unsigned counter, cap 0/2/8 và biên INT_MIN/INT_MAX/UINT_MAX.
- 100.000 lượt thao tác image/authority đối chiếu class cũ: admission khi đầy, release và số owner còn giữ.
- 10.000 lifecycle OCR/event: scope lồng nhau, từ chối không giảm counter của owner khác, C++ unwind, finish/cancel lặp và biên signed counter.
- Bốn miền concurrency, mỗi miền 8 luồng × 10.000 chu kỳ. Counter không vượt cap và trở về 0; image/authority còn kiểm tra lấy lại đủ slot sau stress.
- Tranh chấp finish/cancel trên cùng event lease giữa 8 luồng, kiểm tra cả class trước và sau thay đổi: trả slot đúng một lần và destructor không trả lần nữa.
- sizeof bốn owner và copy/move restrictions giữ nguyên trong fixture. Lớp khôi phục nguyên bốn header khớp bản commit trước; fixture chỉ dùng làm oracle test.

Cả 91 runner Windows pass trong cùng một lượt; MSVC thường và `/O2` pass các ca mới cùng kiểm tra native-budget hiện có. Macro/assert tám file, JS syntax hai file, whitespace và dependency push/PR pass. Bốn header trước thay đổi khớp toàn bộ commit `d9dc19b3`. Memory-order trace là kiểm tra giao thức gọi atomic; qualification ARM64, Foundation/GCD, ASan/UBSan và hiệu năng thiết bị cần CI/thiết bị xác nhận.
