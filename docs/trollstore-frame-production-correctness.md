# TrollStore Frame Lifecycle – Production Correctness

Ngày 25/12/2026. Phạm vi: cancellation của đường frame và reservation/eviction/publication trong streamd. Giữ các thay đổi có sẵn trong worktree; chưa commit/push. Task 91 worker, Screen Geometry/Describe, Rootfull, H264/VPN/OCR consolidation không thuộc đợt này.

## Cancellation

`TLinkFrameRequestOwner` giữ strong session, numeric run, generation và `TLinkFrameLifecycle::RequestStop`. RequestStop dùng `TLinkNativeCancellation` thật, latch trạng thái invalid của request và giữ owning reference tới native parent budget tại entry. Không thay TLS/sink/cancellation của parent và không thêm deadline mặc định mới. `shared/TLinkNativeBudget.h` không đổi.

Adapter `TLinkFrameStopped()` poll session dưới monitor: stopRequested, run đóng, run/generation không khớp hoặc owner không hợp lệ đều từ chối. Nó đồng thời kiểm tra parent đã giữ và native budget đang có trong TLS. Scope reader giữ frame ARC, theo dõi TTL/maxAge monotonic và latch expiry; nested scope khôi phục đúng context trước đó. Owner lấy từ session truyền vào, không đọc session active toàn cục.

Mở/đóng run đổi generation; generation bão hòa thì không mở run mới, không wrap. Stop/expiry được kiểm tra ở entry, sau capture/materialization, giữa các operation batch, trong vòng color/scale/SAD và trước thành công. Cleanup task 67, action release của task 48 và `releaseOwnedFrames()` không bị chặn bởi stop/parent deadline. Scope có RAII/finally để khôi phục khi NS/C++ unwind.

Đây là cancellation hợp tác ở boundary và vòng lặp có thể ngắt. Không hứa ngắt ngay bên trong UIKit/CoreGraphics/vImage hay lời gọi native opaque. Không có transport frame bất đồng bộ mới: main capture vẫn là lời gọi đồng bộ hiện hữu, rồi kiểm tra lại trên caller. Task 91 worker chưa có truyền token qua process hoặc dừng worker khi caller stop; không coi thay đổi scope ở parent là nghiệm thu worker.

## Reservation và publication

Reservation chỉ thu hồi frame thật sự hết hạn; không gọi makeRoom và không eviction frame/image hợp lệ để tài trợ cho request chưa xong. Nếu cần vừa giữ dữ liệu cũ vừa reserve request mới mà vượt 96/64/128 MiB, từ chối request. Cap 4 frame/64 image, TTL và cách charge nguồn + RGBA giữ nguyên. Đây là chính sách cố ý thận trọng, kể cả khi eviction sau đó có thể giải phóng một object không còn reader.

`Store::publishIf` chuẩn bị Entry trước khi khóa, insert candidate và gọi commit dưới khóa metadata; entry cũ chưa bị gỡ. Callback chỉ chuẩn bị phản hồi/kiểm tra trạng thái, không capture hoặc compute và không reenter store. Commit false hoặc throw xóa candidate, giữ toàn bộ entry cũ. Pending/retired payload được giữ ngoài scope khóa, nên destructor và charge retirement không chạy dưới mutex store. Allocation failure của Entry/map cũng không gỡ entry cũ. ID có thể bị tiêu thụ khi transaction thất bại; không tái sử dụng ID.

Capture chuẩn bị NSData phản hồi với candidate ID, sau đó kiểm tra lại stop và TTL trước commit eviction. Commit thành công là điểm tuyến tính hóa: chỉ khi đó mới thay entry cũ nhất (tie-break ID), chốt frameId và trả phản hồi đã chuẩn bị. Stop sau điểm này không hồi tố hủy publication đã hoàn tất; không có bước format/cancel rồi rollback candidate khiến mất entry cũ sau commit. Reader đang giữ object bị eviction/release/expiry vẫn giữ charge đến khi reader cuối cùng thả.

## Kiểm thử và giới hạn xác minh

Portable core chạy implementation Store/RequestStop thật: transaction reject/throw/reentry/allocation failure, full budget không mất handle, eviction xác định, held readers, native parent cancel/deadline/output, cancellation latch/run generation, 100.000 lifecycle và 80.000 thao tác đồng thời, ledger cuối bằng 0.

Apple fixture lấy class session, stop predicate, TaskResult, script entry/helper scope và các nhánh dispatcher frame trực tiếp từ source production. Không định nghĩa lại TLinkNativeStopped và không thay RunTaskForSession. Nó lấy các adapter capture/preparation/release/color/matching/batch thật; parser ngoài nhánh dispatch, capture/render và response boundary là provider/harness được kiểm soát. Matching dùng primitives/SAD/vImage thực tế với pixel source có điểm tiêm stop; không chạy worker OCR hay toàn bộ socket/license server.

Các ca Apple đã viết: stop trước entry/trong capture/render/color/batch/SAD/final success; native parent cancel/deadline; request ở thread khác khi đóng/mở lại cùng numeric run với generation mới; generation bão hòa; legacy all/scoped và owned cleanup sau stop; store đầy + memory/render/TTL/response NS/C++/nil failure giữ handle cũ; held-reader charge; 8 producer đồng thời; timer GCD và cleanup ledger. Fixture vẫn dùng UIKit/capture được kiểm soát. Trên máy Windows, mục tiêu này chỉ được chuẩn bị source; chưa compile/chạy với Foundation/ARC/ASan/UBSan và chưa nghiệm thu iOS.

Các hash/baseline lịch sử trước đợt này giữ nguyên. Một lớp reverse-diff riêng khôi phục đúng source trước correctness cho các guard lịch sử; runner frame độc lập extract source mới đang dùng, không chạy bản restore. Tamper ngoài phạm vi tiếp tục làm guard lỗi.

Kết quả trên Windows: một lượt đủ 92 workflow runner hoàn tất với 0 lỗi; core frame còn được chạy riêng ở MSVC `/O2` và pass. Bốn file C++/ObjC++ qua kiểm tra ranh giới macro/assert bằng preprocessor; ba module runner/guard qua `node --check`; whitespace và phép so sánh nguyên vẹn source OCR worker/recognizer trước/sau đều pass. Những nhánh Foundation/ARC/ASan/UBSan trong các runner bị bỏ qua đúng điều kiện platform; 92 pass không có nghĩa 92 mục tiêu Apple đã chạy. Không công bố build iOS thành công.

## File thay đổi trong đợt này

- Production: `shared/TLinkFrameLifecycle.h`, `stream-app/streamd/TLinkFrameStore.inc`, `stream-app/streamd/POCSocketServer.mm`.
- Test/runner: `test/trollstore-frame-safety-test.cpp`, `test/trollstore-frame-runtime-test.mm`, `scripts/check-trollstore-frame-safety.mjs`.
- Historical guard: thêm `scripts/lib/trollstore-frame-correctness-baseline.mjs` và `trollstore-frame-correctness-specs.json`; nối lớp này trong `scripts/lib/trollstore-frame-lifecycle-baseline.mjs`, giữ nguyên manifest/hash P0 cũ.
- Tài liệu: báo cáo này, `docs/trollstore-frame-lifecycle.md`, `docs/trollstore-frame-production-review.md`.

Các diff khác đã có từ trước trong worktree không được commit/reset/ghi đè trong đợt này. Chưa commit hoặc push; chờ review.
