# TrollStore frame lifecycle

Ngày: 25/12/2026. Nền source: `9823743d`; triển khai riêng cho streamd, giữ các thay đổi hợp nhất trước đó trong worktree.

## Giới hạn production đã xác nhận

Rà soát ban đầu ghi nhận task 91 OCR chụp lại màn hình và cancellation của đường frame chưa nối session. Đợt [Production Correctness](trollstore-frame-production-correctness.md) đã bổ sung adapter cancellation theo session/run/generation, parent budget và transaction publication giữ dữ liệu cũ khi request thất bại. Fixture mới lấy session/entry/nhánh dispatcher production, bỏ cancellation giả. Apple runtime và thiết bị vẫn chưa nghiệm thu. **Task 91 OCR vẫn bỏ qua frame ID/maxAge và chụp lại màn hình; worker cancellation vẫn chưa xử lý**, theo phạm vi được yêu cầu. [Báo cáo ban đầu](trollstore-frame-production-review.md) được giữ làm lịch sử vấn đề và tiêu chí cho đợt OCR sau.

## Hợp đồng

- Frame có thời điểm bắt đầu capture và expiry nội bộ bằng continuous monotonic milliseconds. Thời gian chờ capture cũng tiêu thụ TTL. TTL mặc định 1.000 ms, tối đa 5.000 ms; yêu cầu TTL bằng 0 tiếp tục chọn mặc định.
- `createdAtMs` trong phản hồi vẫn dùng giá trị wall clock cũ. Không thay toàn bộ `TLinkNowMs()`. Các duration của đường frame dùng steady elapsed time; không lấy hiệu hai clock domain.
- TTL được kiểm tra khi lookup, trước/sau materialization, trong vòng compute và tại commit publication. Capture chuẩn bị phản hồi rồi mới commit; candidate hết hạn/cancel trước commit bị từ chối, giữ frame cũ hợp lệ. Stop sau commit không hồi tố hủy publication đã hoàn tất. `maxAgeMs == 0` chỉ tắt điều kiện tuổi bổ sung, không tắt TTL.
- Một timer GCD one-shot trên queue riêng thu hồi frame hết hạn kể cả khi không có lệnh mới. Khi store rỗng, timer được disarm. Expiry bão hòa `UINT64_MAX` được phân biệt với store rỗng; clock lỗi/regression không làm frame trẻ lại.
- Giữ cap 4 frame và 64 image. Khi cần chỗ, chọn thời điểm tạo monotonic cũ nhất, tie-break bằng ID nhỏ hơn. ID không wrap/tái sử dụng qua miền signed legacy.

## Payload và reader

Dùng lại `TLinkImageMemory` với reservation 96 MiB frame, 64 MiB image, tổng 128 MiB. Charge đi theo object ARC, nên frame/image bị xóa khỏi store nhưng còn reader vẫn giữ charge. Capture pending và RGBA chuẩn bị tạo cũng phải được đặt chỗ trước khi materialize/publish.

Cách tính reservation: kích thước raster nguồn (`CGImage` row bytes × height) cộng giá trị lớn hơn giữa RGBA đang có và RGBA packed dự kiến. Nếu hai biểu diễn alias cùng vùng nhớ, cách tính này có thể dư. Đây là ngân sách các biểu diễn được quản lý/dự trữ, không phải tổng RAM tiến trình: nội bộ UIKit/decoder/capture, kept-screen, GPU và scratch của matcher không được cam kết bởi ledger này. Geometry admission dùng policy shared: tối đa 8.192 mỗi trục, 16 Mi-pixel, kèm kiểm tra stride/length/overflow.

Store metadata được khóa riêng; không giữ lock khi compute. Payload được giữ bằng owning snapshot. RGBA tạo trễ chỉ materialize một lần dưới monitor của frame, có kiểm tra hạn trước/sau; các đường frame matching cũng dùng cache đó. Metadata phản hồi capture được chốt trước publish để reader tạo RGBA trễ không làm thay đổi phản hồi đang hình thành. Hai admission dùng chung cho các handler frame/image/matching đã nối gate. Các lệnh giải phóng không phải chờ compute admission.

`-fobjc-arc-exceptions` được bật cho streamd để ARC object và charge được dọn khi unwind. Boundary của các handler mới có pool và bắt NS/C++ exceptions. Timer và snapshot không preempt một lời gọi UIKit/CoreGraphics/matcher đang chạy; hạn/freshness được kiểm tra tại các boundary và giữa các operation của batch.

## Ownership và tương thích

Frame được tạo qua các binding frame của script mang session/run/runtime từ context nội bộ. Không lấy owner tuple do client cung cấp. Mỗi lượt script có cờ admission; đóng lượt trước cleanup và kiểm tra lại dưới session lock khi publish, nên capture của lượt cũ không thể xuất bản vào lượt mới.

API bổ sung trên TrollStore:

```javascript
// Dùng sau khi đã probe hỗ trợ; phương thức này dành cho context script streamd.
const result = device.releaseOwnedFrames();
```

Kết quả giữ dạng TaskResult, payload là số frame đã gỡ; lỗi cleanup trả `frame_release_failed`. Cleanup này hoạt động cả khi script đã được yêu cầu dừng. `finally` của lượt chạy và terminal cleanup tự gỡ frame thuộc owner tương ứng, độc lập với lỗi đóng file. Cờ đóng lượt được đặt trước bước lấy identity; nếu bước đó thất bại, capture muộn vẫn bị chặn và TTL là đường thu hồi còn lại. Reader phải giữ owning snapshot để giữ charge; chỉ giữ con trỏ CGImage mượn không thay thế ownership đó. Handler không trả thành công một frame đã quá hạn.

Legacy `releaseAllFrames()`, task 67 `all` và alias `scoped` giữ nghĩa global cũ. Token bổ sung `owned` chỉ chấp nhận khi có context owner script; TCP không có context không thể khai tuple để giả owner. Raw/global frames ngoài đường binding có context tiếp tục là legacy; không suy ra owner từ script đang active toàn cục. Images giữ release legacy hiện có; API mới chỉ giải phóng frame.

Task 97 quảng bá `frameLifecycle=monotonic_owned_budgeted_v1`, `frameTTL=continuous_enforced`, `frameReleaseOwned=script_run` cùng các cap. Service version và framing phản hồi cũ được giữ. Caller phải xử lý refusal do budget/busy/expiry; không còn được sử dụng handle chỉ vì đã bỏ qua `maxAgeMs`.

## Kiểm tra

`scripts/check-trollstore-frame-safety.mjs` đọc implementation TrollStore trực tiếp và có trong cả root validation lẫn workflow TrollStore. Portable core kiểm tra TTL/max-age, clock lỗi/regression/overflow, eviction/tie, ownership, held readers/pending charges, allocation unwind, 100.000 lifecycle và 80.000 thao tác đồng thời.

Mục tiêu Apple biên dịch class/store/capture/release/materialization và binding owned thực tế với Foundation, CoreGraphics, ARC exception cleanup, ASan/UBSan và timer GCD thật. UIKit/capture producer được kiểm soát. Các ca gồm wall jumps, reader giữ sau expiry, không render frame cũ, cleanup sau stop, generation fence, NS/C++ unwind, quota refusal và idle/saturated expiry. Đây chưa phải xác nhận capture/UI/sleep trên thiết bị.

Đủ 92 workflow runner Windows có kết quả pass sau cập nhật assertion của các lớp source guard mới và chạy lại touch tập trung. MSVC thường và `/O2` pass suite frame mới; bốn file qua kiểm tra macro/assert, sáu module qua syntax check và trigger push/PR bao phủ cả fixture mới. Source server và Makefile trước thay đổi khôi phục khớp commit `9823743d`. Các hash audit cũ giữ nguyên; lớp restore mới chỉ tách thay đổi lifecycle trước khi các kiểm tra lịch sử chạy. Suite mới luôn đọc source mới, không dùng source đã restore làm implementation đang kiểm thử. Mục tiêu Apple đã nối workflow nhưng chưa được chạy trên máy Windows này; chưa công bố build iOS hay nghiệm thu thiết bị thành công.
