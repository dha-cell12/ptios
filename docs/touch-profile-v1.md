# Touch profile v1 — natural-light

Chế độ `natural-light` thêm sai lệch nhỏ và nhịp chuyển động mềm cho JavaScriptCore. Cần bật trong từng lần chạy script; mặc định là `exact`. Cấu hình không lưu ra file và không truyền sang lần chạy sau. Rootfull, rootless và roothide dùng chung executor root; helper RPC và TrollStore dùng cùng planner JavaScript.

```js
device.setTouchProfile("natural-light");
device.tap(300, 500);
device.swipe(300, 900, 300, 450, 400);

// Một mục tiêu nhỏ cần giữ nguyên tọa độ:
device.tap(300, 500, {touchProfile: "exact"});

device.setTouchProfile("exact");
```

## Mặc định và giới hạn

| Thao tác | Khi bật natural-light |
| --- | --- |
| Tap | Lệch tối đa 3 đơn vị tọa độ; DOWN/UP cùng một điểm; giữ 45–55 ms. |
| Long press | Một điểm lệch chung; giữ nguyên thời gian được chỉ định. |
| Swipe | Cùng một độ dịch cho đầu/cuối; tiến độ tăng tốc rồi giảm tốc; cong nhẹ tối đa `min(3, khoảng cách × 1%)` trước lượng tử hóa. |
| Gesture có danh sách điểm | Dịch toàn bộ đường đi, giữ thứ tự và hình dạng; không thêm điểm ngẫu nhiên giữa đường. |
| Zoom 2/3 ngón | Dịch chung tâm; giữ khoảng cách, góc và quan hệ giữa các ngón. |
| Batch touch có cấu trúc | Chuẩn bị và kiểm tra toàn bộ kế hoạch trước DOWN đầu tiên; vẫn chỉ dùng một cổng quyền task 65. |

Sai lệch tập trung gần tâm, đối xứng, không cộng dồn giữa các lệnh. Planner thử tối đa 16 độ dịch phù hợp màn hình/vùng đích; nếu không có phương án phù hợp thì dùng đường gốc. Đường gốc đã nằm ngoài vùng hợp lệ bị từ chối trước khi chạm. Tọa độ được làm tròn theo quy ước frontend hiện tại, nên sai số lượng tử hóa của đường cong vẫn có thể xuất hiện.

Thời gian chỉ định được giữ nguyên mặc định. Thời gian mặc định có jitter tối đa ±10%; không thêm khoảng nghỉ giữa các lệnh. Không thay đổi RAW, bản ghi hay playback. Khi chưa bật hoặc gọi `exact`, lệnh đi qua implementation cũ.

## Cấu hình và kiểm tra

```js
device.setTouchProfile({
    preset: "natural-light",
    radius: 3,                  // 0..30, cùng đơn vị với tọa độ API
    timingJitter: 0.1,           // 0..0.1
    varyExplicitTiming: false,  // giữ thời gian chỉ định
    seed: 12345,                // tùy chọn: số nguyên uint32 để tái hiện
    debug: true                 // giữ bản sao kế hoạch gần nhất
});

device.tap(300, 500, {
    targetRect: {x: 290, y: 490, width: 20, height: 20}
});
console.log(device.getTouchProfile());
```

`getTouchProfile()` trả cấu hình, `seed`, số kế hoạch `sequence`, số lần fallback `exactFallbacks` và `lastPlan` khi bật debug. `lastPlan` là kế hoạch đã gửi, không phải chứng nhận thao tác đã thành công. Kết quả thao tác vẫn phải kiểm tra qua `result.ok`. Bản sao debug không sửa được kế hoạch nội bộ.

Một seed và cùng chuỗi đầu vào/màn hình tạo cùng kế hoạch trong cùng frontend. Không đặt seed sẽ chọn seed mới khi bật. Đây là bộ sinh cho chuyển động, không dùng làm nguồn ngẫu nhiên bảo mật.

Các options nằm ở tham số cuối:

```js
device.tap(x, y, options);
device.longPress(x, y, duration, options);
device.swipe(x1, y1, x2, y2, duration, options);
device.gesture(points, options);
device.zoom(cx, cy, startRadius, endRadius, options);
device.batch(commands, options);
```

Options hỗ trợ `touchProfile: "exact"`, `radius`, `targetRect`, `varyExplicitTiming`. Tap có thể chỉ định `durationMs`. Các option hiện có của gesture/zoom vẫn được dùng. `targetRect` dùng cùng hệ tọa độ với thao tác và có cạnh phải/dưới loại trừ; với đường đi hoặc zoom, toàn bộ các điểm phải nằm trong vùng này.

Đơn vị duration của `longPress`/`swipe` vẫn theo frontend: root/helper dùng millisecond; TrollStore giữ quy ước cũ giá trị `>20` là millisecond, còn lại là second. Batch tap/swipe root/helper dùng `duration` millisecond, TrollStore dùng `durationMs` millisecond. Gesture root dùng `duration` hoặc `durationMs` millisecond; TrollStore dùng `duration` second hoặc `durationMs` millisecond. Zoom dùng `durationMs` và giữ `steps + 1` frame kể cả điểm đầu/cuối. Ví dụ `400` cho swipe đơn lẻ hoạt động 400 ms trên cả hai frontend.

## Batch và fallback

```js
device.batch([
    {type: "tap", x: 300, y: 500},
    {type: "swipe", x1: 300, y1: 900, x2: 300, y2: 450,
     duration: 400, durationMs: 400} // cùng 400 ms cho cả hai frontend
]);
```

Tối đa 256 lệnh, 8.192 frame cộng gộp và 262.144 ký tự JSON metadata. Khi batch chứa RAW, lệnh con `touchProfile: "exact"`, hoặc kế hoạch vượt giới hạn, toàn batch trở về implementation cũ; không trộn hai executor. Nếu không lấy được kích thước màn hình cũng fallback exact. `exactFallbacks` cho biết các trường hợp này. Helper chỉ nhận batch touch có cấu trúc; RAW vẫn bị policy helper từ chối.

Trước khi gửi, JS kiểm tra đầy đủ kế hoạch. Native kiểm tra lại số frame/ngón, số hữu hạn, biên màn hình và task; giữ cổng license 62/63/64/65 tương ứng. Khi stop, hết deadline hoặc lỗi NS/C++, executor nhả DOWN đã sở hữu trong finally. Helper gửi kế hoạch cố định trong RPC hiện có; retry cùng requestId dùng replay, không random và chạm lần nữa. TrollStore chỉ nhận kế hoạch qua phạm vi caller script đang sở hữu.

## Kiểm tra

Từ 24/12/2026, executor touch native root/TrollStore dùng chung cách dựng frame số nhiều ngón; TrollStore phát trực tiếp qua injector số, đường RAW vẫn là adapter tương thích. Kế hoạch preset, seed và thời gian không đổi. Xem `native-touch-frames.md` về biên tọa độ, trạng thái HID và đối chiếu hồi quy.

`node scripts/check-touch-profile-safety.mjs` kiểm tra planner JS chung, seed, biên, thời gian, fallback và executor portable. Runner native-budget hiện có gọi check này trên cả hai workflow. macOS CI bổ sung JavaScriptCore/JSExport thật, entry root/TrollStore, quyền/hủy/deadline, cleanup NS/C++, replay/collision và vòng đời batch. HID được mô phỏng trong fixture; chuyển động thực tế trên thiết bị cần kiểm tra sau build.

Demo cài cùng app: `Touch Profile Demo.tl`. Demo tap và swipe trên UI hiện tại, sau đó đưa profile về exact trong `finally`.
