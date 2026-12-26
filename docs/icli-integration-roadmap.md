# ptios — Roadmap tích hợp có chọn lọc từ icli

**Tài liệu giao việc tuần tự cho agent triển khai và reviewer.**\
Phiên bản kế hoạch: 2026-12-24 UTC / 2026-12-25 giờ Việt Nam.\
Phạm vi: 13 batch, từ correctness và qualification đến API mới và diagnostics. Các tên API mới trong tài liệu là **contract đề xuất**, không phải tuyên bố các API này đã tồn tại.

## 0. Mốc đã xác minh và nguyên tắc sử dụng

### Repository và CI

- ptios: [commit 7937e92484533897b5b589319df2aeb2f4a84183](https://github.com/dha-cell12/ptios/commit/7937e92484533897b5b589319df2aeb2f4a84183), branch **codex/consolidate-legacy-implementations**. Khi lập tài liệu, HEAD và remote-tracking origin cùng SHA; working tree sạch trước khi thêm Markdown này.
- Baseline trước đợt consolidation + frame correctness: [9823743dd9be57900dbc63efa3b514804123c589](https://github.com/dha-cell12/ptios/commit/9823743dd9be57900dbc63efa3b514804123c589). Không dùng CI của baseline cũ làm bằng chứng cho candidate mới.
- icli: [4f7e144678181e37a7c8aba8b16d990b9e031a31](https://github.com/owngoal-dev/icli/tree/4f7e144678181e37a7c8aba8b16d990b9e031a31), main tại thời điểm khảo sát. [README][i-readme] là chỉ mục command. Toàn bộ đường dẫn icli bên dưới được đối chiếu với cây Git của chính SHA này (recursive tree không bị truncate), cùng các command/source/test đã đọc trong khảo sát. Link là phiên bản cố định, không phải nhánh main thay đổi theo thời gian.
- CI của SHA 7937e924: [TrollStore validation/build observe + enforced](https://github.com/dha-cell12/ptios/actions/runs/51650393254) SUCCESS; [WebTango](https://github.com/dha-cell12/ptios/actions/runs/51650393251) SUCCESS; [License Worker](https://github.com/dha-cell12/ptios/actions/runs/51650393201) FAILURE ở Validate Worker sources, deploy skipped. Không thấy Rootfull build run cho chính SHA này; [build.yml][p-build] mặc định push/PR main và newjs, có workflow_dispatch. Worker là vấn đề CI riêng và không được che giấu.
- Khảo sát trước đã chạy Frame Safety portable trên Windows/MSVC thường và /O2 (100k lifecycle + 80k concurrent), kiểm tra cú pháp 27 module .mjs, 11/11 adapter consolidation khớp predecessor. Apple CI của SHA này đã xanh cho TrollStore. **Không có nghiệm thu iPhone thật được xác nhận.** Các kết quả này là baseline review, không phải kết quả của 13 batch sắp triển khai.
- Kết quả review: production cancellation + transactional publication của frame task 66–70 đã được cải thiện đúng hướng; xem [production correctness][p-correct], [lifecycle][p-frame] và [review trước đó][p-review]. **A0 task 48 vẫn còn finding P1**, **A1 task 91 còn recapture và worker cancellation**, cả hai chưa được sửa tại SHA nêu trên. Không mở lại toàn bộ consolidation chỉ vì bắt đầu roadmap mới.

### Cách giao agent

Giao nguyên văn:

> Đọc toàn bộ docs/icli-integration-roadmap.md và kiểm tra HEAD, branch, status, staged/unstaged/untracked trước khi bắt đầu. Chọn batch đầu tiên chưa qua review theo bảng theo dõi và điều kiện phụ thuộc; mặc định A0. Thực hiện duy nhất batch này, thực hiện đầy đủ acceptance được nêu, ghi bằng chứng kết quả. Không tự chuyển batch, không tự commit/push, không thực hiện trên thiết bị thật nếu chưa được cấp quyền/thiết bị mục tiêu. Sau khi hoàn tất, dừng để tôi yêu cầu reviewer kiểm tra. Khi reviewer chấp nhận, cập nhật tracker có bằng chứng và chỉ bắt đầu batch tiếp theo khi tôi giao.

Sau mỗi batch, người dùng có thể yêu cầu reviewer: **"Đã triển khai batch [ID], chưa commit/push, kiểm tra theo roadmap."** Reviewer kiểm tra git status/diff toàn bộ (kể cả untracked), mã production, test và acceptance, không chỉ đọc báo cáo. Kết quả review nêu severity, file:line, tái hiện hoặc bằng chứng, test đã chạy/chưa chạy, quyết định PASS / FIX REQUIRED / BLOCKED. Không đánh dấu VERIFIED chỉ vì agent triển khai báo hoàn tất hoặc CI của commit trước xanh.

### Ràng buộc chung cho tất cả batch

1. Giữ API JS, wire format, task ID, error semantics, coordinate semantics và license/session/pairing policy hiện hữu. Mọi intentional behavior change phải tách scope, ghi spec và test cả hành vi cũ/lý do. Không tự chọn task ID xung đột hoặc mở task allowlist theo mặc định.
2. Tận dụng shared core C++14, native ObjC++ bridge, backend, resource ledger, cancellation/deadline và IPC đang có; không tạo backend trùng lặp hoặc thay entire runtime. Build floor/runtime khác nhau; không nâng minimum iOS, thêm entitlement hoặc permission surface mà không có thiết kế được chấp thuận.
3. API mới: version/capability discovery, typed input, checked arithmetic, bounded payload/queue/compute/memory, timeout/cancellation, partial/unsupported/error rõ ràng; không success giả. Source/provenance/verification cho dữ liệu hệ thống; không log credential, clipboard content, token hoặc dữ liệu app riêng tư.
4. Ownership phải theo đúng caller/session/run/generation và native parent budget; không suy luận từ globally active session. Stop sau commit không hồi tố kết quả đã hoàn tất; cleanup an toàn sau stop. Không hứa preempt opaque UIKit/CoreGraphics/Tesseract call nếu không có khả năng.
5. Test production adapter, không chỉ helper/mock. Không sửa oracle/baseline hashes để làm test qua; nếu intentional change, lập fixture mới, bảo toàn các bất biến và giải thích rõ. Không coi Windows portable hoặc CI compile là device qualification.
6. Không nhập toàn bộ icli Swift package. [MIT LICENSE][i-license], [third-party notices][i-notices] và [Package.swift][i-package] cần xem riêng nếu reuse source thật. Ưu tiên học contract/kiến trúc/test rồi triển khai native ptios; giữ thông báo bản quyền và nghĩa vụ dependency khi áp dụng. icli có build floor/Swift dependencies khác ptios; tvOS là scope sản phẩm riêng.
7. Không làm việc chồng chéo nhiều agent trên cùng working tree. Mỗi batch một diff/báo cáo, review trước commit theo chỉ đạo người dùng. Không push, sửa ngoài scope, teardown thiết bị, triển khai Worker hay thay đổi cấu hình thực nếu chưa được giao.
8. File scope nêu dưới đây là điểm bắt đầu cần đọc, không phải danh sách bắt buộc phải sửa. Khi thay đổi thêm file, giải thích vì sao. So sánh pinned baseline với HEAD thực tế ở mỗi lần bắt đầu.

### Gate nghiệm thu chung

- **Q0 portable:** contract/schema, safety tests, static/syntax/whitespace; test đầu vào biên, lỗi/cảnh tranh. Ghi exact command, platform, PASS/FAIL/SKIP.
- **Q1 Apple fixture:** compile/runtime test Objective-C++/ARC/Foundation/GCD, production adapter; nếu không có Apple runner, ghi NOT RUN/BLOCKED, không suy diễn.
- **Q2 build/package:** target runtime thực sự được build ở đúng candidate SHA, observe/enforced khi áp dụng. Rootfull/rootless/roothide/TrollStore ghi riêng; không dùng CI khác SHA. [CI Rootfull][p-build], [CI TrollStore][p-stream-ci], [WebTango CI][p-web-ci], [Worker riêng][p-worker-ci].
- **Q3 device qualification:** TestHost + thiết bị thật, OS/runtime/phiên bản/SHA, kết quả ground truth, RSS/footprint, latency/cancel cleanup/soak phù hợp. Ghi unsupported và chưa kiểm tra phân biệt. Không công bố device-ready chỉ từ Q0–Q2.
- Với batch không thay đổi runtime hoặc device behavior, reviewer có thể ghi Q3 không áp dụng kèm lý do; với batch vision/input/setting/API private, Q3 là tiêu chí phát hành. Nếu chưa có device, chỉ chấp nhận mức source/fixture/build tương ứng, đánh dấu qualification outstanding.

**Báo cáo handoff bắt buộc:** batch ID, mốc HEAD/base, staged/unstaged/untracked, file thay đổi và lý do, contract/API, failure modes và trade-off, test exact command + kết quả + môi trường, Q0–Q3, các case chưa chạy, open findings, recommendation, không tự đánh dấu verified. Reviewer xác nhận hoặc yêu cầu fix; cập nhật tracker theo evidence.

## 1. Tracker và luồng phụ thuộc

Trạng thái: OPEN = chưa làm hoặc còn finding; PLANNED = chưa triển khai theo roadmap; IMPLEMENTED_UNREVIEWED = candidate chưa được kiểm chứng; REVIEWED_Q0 = reviewer đã rà source và xác minh Q0, chưa qua exit gate nếu Q1/Q2 còn thiếu; FIX_REQUIRED = review còn lỗi; VERIFIED_Q0_Q1_Q2 = đủ tầng được ghi, vẫn có Q3 outstanding nếu chưa test device; DEVICE_VERIFIED = có chứng cứ Q3; DEFERRED/UNSUPPORTED = lý do rõ. Không dùng checkbox tự hiểu là đã release.

| ID | Hạng mục | Ưu tiên / cỡ | Phụ thuộc | Trạng thái tại mốc lập plan | Candidate SHA / review / Q0–Q3 |
|---|---|---|---|---|---|
| A0 | Image Object Transaction | P0 / S | Frame correctness baseline | REVIEWED_Q0 — OBSERVE PENDING | Theo reviewer/người dùng ngày 25/12/2026: SHA e8f236e, run [51685496466](https://github.com/dha-cell12/ptios/actions/runs/51685496466): Native Safety + Apple production fixture PASS; TrollStore enforced PASS và có TIPA; observe CANCELLED vì thiếu macOS ARM64 runner. Fixture bảo toàn clamp legacy, production không đổi. Observe chưa đạt exit gate; Q3 outstanding. Người dùng giao triển khai A1 và yêu cầu không chạy lại CI, không tự coi observe đã PASS. [Handoff A0](icli-a0-image-object-transaction.md). |
| A1 | OCR Frame Parity | P0 / L | A0 review; người dùng cho phép tiến hành khi observe còn pending | IMPLEMENTED_UNREVIEWED — BUILD REPORTED PASS | Người dùng xác nhận build PASS ngày 25/12/2026 sau các sửa fixture/workflow và giao tiếp tục. Không kèm run/SHA/target mới nên không tự gán Q1/Q2 matrix hoặc review PASS; Q3 outstanding. [Handoff A1](icli-a1-ocr-frame-parity.md). Không rerun CI trong batch tiếp theo. |
| Q1 | TLinkTestHost / qualification | P0 / M–L | Độc lập A0/A1; tiếp tục theo giao việc người dùng | IMPLEMENTED_UNREVIEWED — DEVICE OUTSTANDING | Source trên base ff56f208, hiện HEAD d0c8ef05; [handoff Q1](icli-q1-testhost-qualification.md), [cách dùng](../test-host/README.md). Q0 state/Python/Smart Wait PASS cục bộ. Xác nhận build PASS mới của người dùng không chỉ rõ TestHost SDK/artifact nên chưa coi TestHost package được nghiệm thu. Q3 outstanding; người dùng giao tiếp tục G1, không chạy CI/device. |
| G1 | Screen Geometry v2 | P0 / L | A1 contract + Q1 pilot; tiếp tục theo giao việc người dùng | IMPLEMENTED_UNREVIEWED — UI MAPPING UNSUPPORTED / Q3 OUTSTANDING | Source đã nằm trong commit 9be56284; không coi việc commit là review/build/device PASS. [Handoff G1](icli-g1-screen-geometry-v2.md). Q0 95 checker + 688 static checks cục bộ trước đó PASS, Apple/Q2/Q3 chưa có bằng chứng mới. Người dùng giao tiếp tục D1, không rerun CI. |
| D1 | Screen Describe | P0–P1 / L | A1 + G1 + Q1; tiếp tục theo giao việc người dùng | IMPLEMENTED_UNREVIEWED — APPLE/DEVICE OUTSTANDING | Source đã nằm trong commit 57c8356c; không coi commit là review/build/device PASS. Native describeScreen hai runtime, captured frame cho OCR, G1/AX context trước-sau, parent budgets/snapshot rollback. Q0 thường + /O2 D1 trước đó PASS, chưa có bằng chứng Apple/build/device mới. [Handoff D1](icli-d1-screen-describe.md). Người dùng giao tiếp tục S1, không rerun CI. |
| S1 | Device/System Status | P1 / M | Contract/capability chung; tiếp tục theo giao việc người dùng | IMPLEMENTED_UNREVIEWED — PEER STATUS UNKNOWN / APPLE/DEVICE OUTSTANDING | Candidate working tree trên 57c8356c: additive read-only device.systemStatus/system_status_v1 qua task25, byte strings/units/provenance, bounded output/parent stop và caller run scope; device.info giữ nguyên. Available RAM unsupported, peer service/version unknown khi không có nguồn quan sát. Q0 thường + /O2 PASS; 97 local checker PASS gộp với retry cleanup EPERM, 688 static PASS. Apple/build/device NOT RUN. [Handoff S1](icli-s1-system-status.md). Người dùng giao tiếp tục L1 trên cùng working tree, không suy ra S1 review PASS; chưa commit/push/rerun CI. |
| L1 | Unicode Log Tail | P1 / S | Không; tiếp tục theo giao việc người dùng | IMPLEMENTED_UNREVIEWED — INTENTIONAL C03x CHANGE / APPLE OUTSTANDING | Candidate trên HEAD 57c8356c + S1 chưa commit: bỏ tối đa ba continuation bytes chỉ ở đầu window bị cắt, strict UTF-8 suffix, cap 256 KiB và legacy line/redaction/error/descriptor policy giữ nguyên. Complete C03x native oracle không đổi; current L1 fixture riêng. Q0 thường + /O2 PASS, 98/98 local checker + 688 static PASS; Q1/Q2 NOT RUN, Q3 outstanding. [Handoff L1](icli-l1-unicode-log-tail.md). Người dùng giao tiếp tục L2a, không suy ra L1 review PASS; chưa commit/push/rerun CI. |
| L2 | Unified Diagnostic Log & Crash Reports | P1 / M–L | L1 review nếu dùng chung tail; L2a không dùng file tail | L2a/L2b/L2c IMPLEMENTED_UNREVIEWED — LOCAL APP DIAGNOSTICS / APPLE OUTSTANDING | L2c candidate trên HEAD d48c5550 sạch ban đầu: local native inventory/allowlisted summary cho StreamControl, streamd, TLinkTestHost IPS JSON ở một fixed root, no-follow descriptors/single-link regular files, identity recheck, bounded scan/input/output/admission, reader-scoped ID/TTL/catalog rollback, raw/private fields omitted. Không mở JS/remote/system-wide/path API hoặc thêm quyền. L2a/b query/stream giữ nguyên ngoài capability discovery. Q0 thường + /O2 PASS; 101/101 local checker và 688 static PASS, POSIX/Foundation/Apple build NOT RUN trên Windows, Q3 permissions/format/CPU/latency outstanding. [Handoff L2a](icli-l2a-diagnostic-log-query.md), [L2b](icli-l2b-diagnostic-log-stream.md), [L2c](icli-l2c-diagnostic-crash-reports.md). Giao tiếp tục không suy ra review PASS; chưa commit/push/rerun CI; dừng L2c để review trước S2. |
| S2 | Device Settings | P1 / M | S1; Q1 cho verification; tiếp tục theo giao việc người dùng | S2a/S2b1/S2b2 IMPLEMENTED_UNREVIEWED — HARNESS SOURCE / PRODUCTION WRITE GATE CLOSED | S2b2 trên base 68a30615 sạch: target TestHost riêng --settings-candidate, bundle/artifact tách biệt, UI xác nhận từng action, owner/epoch scope, durable-intent check, foreground revocation, conditional restore và report luôn PARTIAL. Bản native test được rename/gate bằng scope UI; production source/gate false và S2a bindings giữ nguyên, chưa thêm JS/task setter. Q0 thường + /O2 PASS, 104/104 local checker + 688 static PASS; UIKit build/package/UI runtime NOT RUN, Q3 TestHost/Root/streamd chưa nghiệm thu. Validator offline không tạo PASS/production eligibility. [S2a](icli-s2a-read-only-device-settings.md), [S2b1](icli-s2b1-native-setting-mutation.md), [S2b2](icli-s2b2-settings-candidate-testhost.md). Chưa commit/push/rerun CI, install/launch hay đổi setting thiết bị; S2b chưa qua exit gate, dừng trước public activation và A2. |
| A2 | Running Apps + URL Handler | P1 / M | Contract chung; tiếp tục theo giao việc người dùng | A2a/A2b1/A2b2 IMPLEMENTED_UNREVIEWED — LOCAL SCRIPT BINDINGS / APPLE-DEVICE OUTSTANDING | A2b2 trên base 18c69d29 cùng working tree: listRunningApps/canHandleURL qua typed local Root/Troll bridge, pre-getter run/session/generation binding, explicit parent/stop, existing task25/automation license và admission trước license; capability tách API presence với provider support. Darwin provider được link vào hai runtime, foreground unknown/URL handler unsupported; không raw/helper/remote route, permission hoặc legacy app policy change. Q0 thường + /O2 PASS; suite 105 checker cục bộ có 5 targeted retries PASS (guard label + Windows cleanup), không coi là một run xanh ngay từ đầu. Foundation/JSCore/Darwin/Apple NOT RUN, Q3 outstanding. [A2a](icli-a2a-app-query-boundary.md), [A2b1](icli-a2b1-darwin-app-provider.md), [A2b2](icli-a2b2-local-app-query-bindings.md). Không commit/push/rerun CI/device; A2 chưa qua review/exit gate, C1 chưa bắt đầu. |
| C1 | Clipboard Metadata | P1 / M | Contract chung, Q1; tiếp tục theo giao việc người dùng | C1a/C1b IMPLEMENTED_UNREVIEWED - LOCAL API / READ ACCESS UNSUPPORTED | Candidate trên f4438c79: Root/Troll có binding cục bộ `device.clipboardInfo()`; caller gắn với run/session, có kiểm tra license và budget. Không có bằng chứng foreground được phép nên trả `unsupported`, không truy cập pasteboard hay fallback đọc nội dung. Q0 thường và /O2 PASS; 106/106 checker cục bộ PASS sau khi siết kiểm tra capability của TestHost, không retry. Chưa chạy Foundation/JSCore, Apple build hoặc thiết bị. [C1a core](icli-c1a-clipboard-metadata-core.md), [C1b binding](icli-c1b-local-clipboard-info-binding.md), [Q1 Apple (strict runner; NOT RUN)](icli-c1-apple-q1.md). C1c cần caller foreground được phép và qualification, không suy ra C1 đã qua review. |
| I1 | iPad Pointer | P2 / L | G1 + Q1 + iPad thật | DEFERRED tới khi có thiết bị/use-case; chưa xác minh support | — |
| M1 | Service/Package/Project Diagnostics | P2 / M | S1 + L2 | M1a/M1b IMPLEMENTED_UNREVIEWED - LOCAL READ-ONLY / APPLE-DEVICE OUTSTANDING | M1a local historical supervisor + fixed own bundle metadata ([handoff](icli-m1a-managed-service-diagnostics.md)); M1b base 9c32e1b1 adds explicitly selected managed .tl project aggregate metadata, descriptor/owner/no-follow/race containment, fixed bounded typed info.plist Entry/Orientation classifications, no names/path/content, helper/action/task/remote or arbitrary plist. Q0 108/108 Windows plus real Linux POSIX ASan/UBSan PASS; new Apple Q1/Q2/Q3 outstanding. [M1b handoff](icli-m1b-project-diagnostics.md). Other packages/peers remain unsupported absent bounded authorized evidence. |

**Post-M1 qualification tooling (not a feature or gate promotion):** independent
[TestHost offline evidence preflight](icli-qualification-evidence-preflight.md)
binds new Q2 archive sidecars to their exact bytes and clean intended candidate
SHA, validates structure and the primary Q3 report's requested plan. It never
attests signature authenticity or installed runtime/device, nor expands
diagnostic providers; all readiness/device gates remain unchanged. Applicable
Q2 and Q3 actual-platform evidence still required independently.

S/M/L là phạm vi tương đối, không cam kết thời gian.

**Tuần tự mặc định:** A0 → A1 → Q1 → G1 → D1 → S1 → L1 → L2 → S2 → A2 → C1 → I1 (nếu đủ điều kiện) → M1.

**Nếu làm song song:** Q1 TestHost độc lập có thể song song A0/A1; L1 có thể song song nhánh vision; S1 và A2/C1 thiết kế contract độc lập. Không merge concurrent change của POCSocketServer.mm/task numbering/bridge chưa điều phối. Q1 là nền tảng kiểm chứng; G1 phải chốt snapshot geometry trước D1. I1 không chặn D1 hoặc M1 nếu hoãn.

## A0. Image Object Transaction (ưu tiên giao ngay)

**Bằng chứng hiện trạng:** [TLinkStoreImageObject][p-server] tại 3055–3065 publish trước response; task 48/action 1,2 tại 4266–4282 tạo response sau publish. [TLinkFrameStore.inc][p-store] 59–65 kiểm stop sau dispatch, ngoại lệ commit chỉ task 66. Nếu stop/lỗi giữa publication và response, caller nhận lỗi, mất ID; image có thể không TTL tương đương frame, store đầy có thể đã eviction image cũ. Chưa tái hiện device; xác minh thứ tự thực thi từ source. Raw aliases tại POCSocketServer.mm 1368–1384 còn guard ngoài, typed cleanup và nội bộ release đã hoạt động; phân biệt contract, không mặc định sửa rộng.

**Prompt:** Hoàn thiện task 48 (capture/open image object, action 1/2) theo cùng nguyên tắc transaction như task 66. Chuẩn bị response, kiểm đúng owner/run/generation/native budget tại commit, chỉ eviction khi candidate đã commit. Cancel/lỗi trước commit không orphan image, không eviction image hợp lệ; cancel sau commit không biến thành late error. Giữ memory charge khi reader còn snapshot; không giữ mutex quanh capture/decode/materialization. Xác minh release action 3, task 67, typed API và raw aliases: ghi rõ legacy contract; chỉ điều chỉnh đường cần thay đổi, không mở permission/cancellation bypass. Không sửa OCR task 91, H264/VPN consolidation và rootfull ngoài phạm vi thật sự cần.

**Scope đọc:** [frame store][p-store], [server][p-server], [lifecycle][p-life], [storage][p-storage], [budget][p-budget], [production fixture][p-frame-fixture], [runner][p-frame-safety].

**Acceptance:**
- Task 48 production dispatcher, action 1 và 2: stop trước/sau commit, lỗi tạo response, render/decode fail, concurrent run generation, full image store + quota rejection.
- Old image active reader: eviction hợp lệ không giải phóng charge sớm; dữ liệu cũ vẫn nguyên vẹn nếu candidate fail; deterministic victim/tie.
- Allocation/exception rollback; toàn bộ charge về 0 sau release; stop cleanup typed/raw được ghi đúng.
- Chạy lại frame/image storage safety + Apple adapter (không chỉ gọi TLinkStoreImageObject helper). Q0/Q1/Q2 đúng candidate; Q3 frame/image behavior outstanding nếu chưa có thiết bị.

**Tham khảo icli:** [README][i-readme], [screen command][i-screen-cmd], [capture implementation][i-capture], [host soak][i-soak]. Đây chỉ là tham khảo capture/lifetime/soak; icli không có image/frame handle transaction tương đương ptios. Oracle chính là baseline ptios, không nhập code icli.

**Exit gate:** reviewer không còn P1 publication/late success/orphan; acceptance Q0/Q1 và build phù hợp có bằng chứng, ghi Q3 nếu chưa nghiệm thu. Sau đó A1.

## A1. TrollStore OCR Frame Parity

**Bằng chứng:** [server][p-server] 1802–1819 truyền 13 trường task 91; 9168–9253 bỏ qua source frame và gọi TLinkCaptureScreenImage tại 9235; TLinkRunOCRWorkerProcess 5668–5751 chờ worker theo timeout, chưa bind stop/expiry như frame. Rootfull [TesseractOCRTask.mm][p-ocr] 306–343 dùng stored frame; maxAgeMs=0 của Rootfull OCR là mặc định 1000 ms, khác frame API chung (0 tắt giới hạn tuổi bổ sung, không tắt TTL). Không thay đổi mặc định âm thầm.

**Mục tiêu:** một snapshot frame -> OCR cùng pixel. Giữ worker isolation nhằm bảo vệ streamd; process sở hữu store lấy snapshot, chuẩn bị bounded OCR payload, chuyển sang worker; không yêu cầu worker lookup frame ID trong process khác. Không nhét toàn ảnh base64 qua argv. Chọn transport có contract version/size/stride/format đã kiểm, bounded copies/memory charge và cleanup; xem nguyên tắc [OCR P3][p-ocr-p3], [P4][p-ocr-p4]. Không mở đường dẫn arbitrary, permission hoặc thêm backend OCR.

**Prompt:** Hoàn thiện task 91 sử dụng source frame thay recapture. Bảo toàn 13 request fields, result fields/codec (text/confidence/age/timing), check_langs, ngôn ngữ, coordinate, ROI, options; so sánh mặc định/error Rootfull, ghi rõ bất đồng legacy và intentional change. Lookup + owner/generation + monotonic TTL/maxAge trước xử lý; giữ snapshot/charge; point ROI dùng scale/geometry lưu với frame, không current screen. Gắn parent budget/cancellation vào khâu prepare, transport, wait và final success. Parent reaps worker của request khi timeout/stop và không trả late success; rollback payload/descriptor/memory trên mọi lỗi. Opaque OCR call không hứa preempt nếu không thể; không thay Vision task 90, protocol 2/3/4 ngoài shared cần thiết. Giữ license/task policy và error model.

**Sub-batch:** A1a snapshot + transport bounded/fault tests; A1b production task 91 routing + worker lifecycle/cancel + contract. A1a riêng không được đánh dấu hoàn thành OCR parity.

**Scope:** [server][p-server], [frame store][p-store], [frame lifecycle][p-life], [OCR Rootfull][p-ocr], [Image.xm][p-image], [Task.xm][p-task], [native bridge][p-bridge], [OCR policy][p-ocr-policy], [Vision wire][p-ocr-wire], [OCR checks][p-ocr-check], [wire checks][p-vision-check].

**Acceptance:**
- Capture UI chữ FRAME A, đổi sang FRAME B, ocrFrame(frameA) trả FRAME A. Dùng fixture ground truth; không fallback capture khi frame invalid hoặc worker lỗi. Geometry/rotation sau capture không đổi ROI ảnh cũ.
- Owner khác/run cũ, frame not found/expired/maxAge, maxAge=0/positive, ROI pixel/point, w/h/scale overflow, invalid options, Vietnamese/emoji, check_langs và request/response golden.
- Eviction khi reader giữ valid snapshot theo contract, release/expiry, cancel prepare/materialize/transport/wait/final; parent deadline; worker crash/timeout, malformed/truncated/oversized payload/result; không leak process, fd, temporary payload hay ledger charge.
- Existing Rootfull/TS OCR, protocol 2/3/4, frame checks; Q3 TestHost hoặc trạng thái outstanding rõ.

**icli tham khảo:** [screen OCR/describe CLI][i-screen-cmd], [Screen.swift OCR/screenshot][i-screen], [capture native][i-capture], [TestHost][i-testhost], [acceptance OCR/capture][i-accept]. Không có store frame ID/TTL parity tương đương trong icli; không sao chép recapture. Rootfull ptios là oracle trực tiếp.

**Exit gate:** production task 91 dùng đúng pixel nguồn, cả lifecycle và worker được kiểm; không claim atomic/preemption; review A1 hoàn tất trước D1. Q1 TestHost có thể triển khai đồng thời.

## Q1. TLinkTestHost và Qualification

**Hiện trạng:** [UI tree qualification][p-ui], [TrollStore UI][p-ui-test], [jailbreak UI][p-root-ui-test], [Smart Wait][p-smart-test], [Vision OCR qualification][p-ocr-qual], [benchmark][p-bench] đã có. Không coi return ok là bằng chứng thao tác UI đúng. TestHost chuyên dụng là hạng mục mới.

**Prompt:** Tạo app TestHost tối giản, độc lập production, không entitlement mới: counter button, text field/view + Unicode, delayed element, scroll list, drag target, vùng multitouch, AX identifiers, màu/template/OCR marker cố định, UI rotation, trạng thái FRAME A/B. App có state ground truth của chính nó, reset rõ; runner tận dụng script hiện có, không thêm debug endpoint vào production hoặc lấy dữ liệu app khác. Hỗ trợ runtime/thiết bị theo khả năng; PASS/FAIL/SKIP + reason, timeout, reset/restoration, JSON result SHA/build/iOS/runtime/capability. Không thực hiện trên thiết bị người dùng nếu chưa xác nhận.

**Acceptance matrix:**
- Tap counter đúng một lần; gesture, scroll, drag đúng đích; text/clipboard Unicode round-trip; AX role/identifier/bounds; Smart Wait xuất hiện/biến mất; screenshot đúng marker/size/orientation; OCR glyph/text/box tolerance; stored frame A/B; stop không giữ touch, không callback muộn.
- Q0 runner validation/fixtures; Q1 build/test adapter nếu áp dụng; Q2 testhost package/build; Q3 mỗi runtime/device ghi riêng. Khôi phục dữ liệu thiết lập/clipboard nếu test đã được cấp phép; không overwrite external change không kiểm soát.
- Soak có workload/baseline định lượng: RSS/physical footprint, store charge, peak memory, CPU idle, latency p50/p95 capture/OCR/AX/stop, FPS/drops/rejections nếu phù hợp. Không áp ngưỡng icli lên ptios máy móc. Dùng portable fake để kiểm runner không thay device.

**icli tham khảo trực tiếp:** [TestHost main.m][i-testhost], [Info.plist][i-testhost-plist], [build-testhost.sh][i-build-testhost], [acceptance.py][i-accept] (kiểm counter/scroll/text/clipboard/OCR, defer restore), [HostSoak Swift][i-soak], [host-soak runner][i-soak-run], [release notes qualification][i-release], [CI build][i-release-ci]. Chú ý iPad pointer trên virtual device chỉ là kiểm khả năng tạo pointer, không phải ground truth iPad.

**Exit gate:** runner + fixture dùng được, ít nhất có báo cáo Q0/Q2 và case ground truth minh bạch. Thiếu thiết bị ghi BLOCKED Q3, không gọi qualification hoàn tất. G1/D1 sử dụng test host này; không chặn thiết kế tiếp theo nếu user duyệt source gate và Q3 outstanding.

## G1. Screen Geometry v2

**Bằng chứng:** [server][p-server] 3455–3467 suy orientation từ width > height, không phân biệt hai landscape/upside-down; [Screen.xm][p-screen] lấy orientation khác theo runtime. Stored frame cần geometry tại thời điểm capture, không current UI.

**Prompt:** Thiết kế API additive ví dụ device.screenGeometry(), shared core C++14 + adapter ObjC++. Contract: UIKit point vs capture native pixel vs normalized coordinate, reference size, origin, scale (phân biệt current scale/nativeScale nếu cần), orientation 4 hướng hoặc unknown, source/reliability, generation, timestamp/age/verified. Quy định rounding, bounds, conversion hai chiều và snapshot lưu frame. Không đổi legacy device.info(), touch/AX/OCR coordinate semantics. Không suy diễn orientation từ aspect ratio; unknown/unverified nếu backend không xác minh. Không dùng cache 1 giây máy móc như icli ở đường nhạy rotation; invalidate theo generation/context hoặc đo trước khi chọn caching. Không sử dụng geometry override không gắn source để diễn giải capture thật.

**Scope:** [Screen.xm][p-screen], [Image.xm][p-image], [server][p-server], [frame store][p-store], [native region][p-region], [image region][p-image-region], [touch][p-touch], [UI tree][p-ui], [device bridge][p-device-bridge].

**Acceptance:** 4 orientation ở device hỗ trợ, 1x/2x/3x và actual pixel/reference mismatch/letterboxing; conversion round-trip + tolerance; NaN/Inf/negative/zero/overflow/out-of-bounds; nested scoped context/thread isolation/restoration/failure; rotation giữa capture/touch/OCR, stored frame cũ giữ geometry; so với TestHost actual counter/marker. Giữ golden legacy touch/capture/AX. Unsupported orientation trả đúng unknown. Q3 matrix device/runtime.

**icli tham khảo:** [screen command][i-screen-cmd], [InterfaceGeometry.swift][i-geom-swift], [InterfaceGeometry.c][i-geom-c], [public C header][i-geom-h], [rotation/override test][i-geom-test], [portable test script][i-geom-run], [capture][i-capture]. Học validation/scoped restore/reference conversion; không sao chép cache và quy ước góc nếu khác ptios.

**Exit gate:** contract v2 + legacy invariants, frame snapshot binding, TestHost capability matrix; Q3 chưa chạy ghi outstanding, không tuyên bố 4 orientation hỗ trợ trên device chưa chứng minh.

## D1. Screen Describe

**Mục tiêu:** additive device.describeScreen(options), orchestra của frame capture/OCR Frame/foreground resolver/Geometry v2/UI Tree v1, không backend mới. Observation gồm context (app/PID/generation/geometry/time + consistency), frame metadata/reference, accessibility snapshot/completeness, OCR/sourceFrame/boxes nếu backend hỗ trợ, per-component status và warnings. Screenshot và OCR phải dùng cùng frame. AX trước/sau context; không giả atomic hoặc same bundle = same UI.

**Prompt:** Xây orchestration sử dụng A1/G1 + UI Tree v1. Foreground/PID/generation/geometry trước/sau; nếu đổi, đánh dấu context_changed/partial, không trả claim nhất quán. Shared parent deadline/compute admission/memory/payload limits trên toàn observation; không nới budget riêng mỗi component. Status success/partial/unsupported/timeout/expired/cancelled/context_changed hoặc error cụ thể. Screenshot/AX có thể trả thành công khi OCR optional lỗi. Mặc định compact metadata, ảnh chỉ khi caller yêu cầu và budget cho phép, không nhúng base64 vượt trần. Frame handle returned quy định lifetime/owner/release, rollback khi response thất bại. No recapture fallback cho OCR stored frame. Giữ AX resolver/generation, license/pairing và UI Tree legacy.

**Scope:** [frame store][p-store], [server][p-server], [native bridge][p-bridge], [UI Tree contract][p-ui], [AccessibilityTree][p-ax], [AX wire budget][p-ax-budget], [native budget][p-budget], [device bridge][p-device-bridge].

**Acceptance:** pixel identity A/B; screenshot/AX success OCR timeout; AX incomplete/unsupported; switch app/PID/rotation/same app changed; deadline/stop/expired frame; output bounded và deterministic truncated/partial; không side effects, không orphan handles; TestHost đối chiếu component status. Frontend native schema trước, WebTango overlay sau (batch con riêng, không tự nới phạm vi).

**icli tham khảo:** [CLI Describe/OCR/Shot][i-screen-cmd], [Screen.swift describe][i-screen], [Capture.m][i-capture], [Accessibility.m][i-ax], [acceptance.py][i-accept]. icli kiểm foreground bundle trước/sau nhưng không bảo đảm mọi UI state đồng nhất; không sao chép quy trình JPEG/base64 nếu không có absolute budget.

**Exit gate:** A1/G1/Q1 đủ điều kiện, production orchestration test + payload/lifetime proof, Q3 TestHost. Unsupported ax/OCR phải báo đúng, không tính thành công toàn phần.

## S1. Device/System Status (read-only)

**Hiện trạng:** device.info() đã có model/OS/battery/geometry thông qua native bridge và task device info, không thay thế. icli cung cấp hệ thống/boot/uptime/RAM/disk và status có cấu trúc.

**Prompt:** Thêm device.systemStatus() (tên đề xuất), schema/capability, OS/model, CPU count, physical RAM, disk total/free có unit, uptime, pin/charging, Low Power status khi backend hỗ trợ, runtime type/source/reliability, version/status ptios-owned services. Distinguish unknown/unavailable/unsupported/partial, timestamp. Không lấy raw IDFV, serial, tài khoản, thiết bị tracking ID; nếu thực sự cần boot session để nhận restart, dùng ephemeral scope phù hợp, không expose default identifiers. Không thay đổi device.info, không restart/install/shell, không thêm entitlement. Không nhập toàn bộ device management.

**Scope:** [Screen.xm][p-screen], [server][p-server], [Task.xm][p-task], [device info fixture][p-info-test], [supervisor][p-supervisor], [license task policy][p-license].

**Acceptance:** disk low/full, physical RAM vs available, uptime/unit/invalid, unknown battery, service missing/stale, runtime unknown; capability per field, payload limits; không lộ identifier hoặc dữ liệu cá nhân; legacy result unchanged; fixtures và device read-only check.

**icli tham khảo:** [DeviceCommands info][i-device-cmd], [Device.swift IcliKit][i-device], [Device IcliSystem][i-system-device], [Host IcliSystem][i-host-device], [System.m][i-system], [acceptance.py][i-accept], [soak][i-soak]. Chỉ học status contract; không thêm reboot/system controls từ cùng CLI.

**Exit gate:** read-only contract và evidence chính xác, partial/unsupported không giả success, Q0–Q2 và Q3 khi khả dụng. S2 dùng capability/status này.

## L1. Unicode Log Tail (intentional behavior change; C03x)

**Bằng chứng:** [TLinkRunHistory.mm][p-history] 305–326 đọc cửa sổ 256 KiB cuối và strict UTF-8 decode; cut giữa ký tự làm empty tail. [C03x docs][p-history-doc] đã đóng băng hành vi này, [native fixture][p-history-fixture] đã test split é. Không đánh dấu đây là consolidation regression.

**Prompt:** Thay đổi có chủ đích bounded tail để giữ suffix UTF-8 hợp lệ khi cửa sổ bắt đầu trong ký tự multibyte. Chỉ định rõ boundary policy: xử lý tối đa continuation-byte prefix cần thiết ở đầu window bị cắt, strict decode phần còn lại; nếu muốn xác minh cut thực sự, chỉ đọc trong cap hiện hành, không tăng tổng byte. Không repair invalid interior tùy tiện; file start offset 0 khác truncated window. Giữ byte/line cap, redaction, descriptor cleanup, file truncate/replace/race, original failure persistence. Cập nhật spec C03x và fixture mới/intentional oracle, không thay hash che regressions.

**Acceptance:** File 262144 + offset byte (offset 0,1,2,3), ký tự ế (E1 BA BF) đầu file + ASCII pad và marker cuối Lỗi thử nghiệm 🚦; tất cả giữ marker sau intentional change. Thêm 2/3/4-byte boundaries, invalid interior, invalid file prefix, CRLF, empty/incomplete line, truncate/race, failure evidence khi memory tail rỗng và redaction/limits. Apple Foundation fixture thực sự gọi underlying fallback, không chỉ JS/Python toy decoder.

**Scope:** [run history][p-history], [C03x spec][p-history-doc], [native fixture][p-history-fixture], [run history safety][p-history-check].

**icli tham khảo:** [HostCommands log/crash][i-host-cmd], [FilePrefix.swift][i-prefix], [Syslog Swift test UTF-8/bounded read][i-log-test-swift], [syslog test runner][i-log-test-script]. FilePrefix của icli là đọc prefix và loại bỏ cuối bị cắt, ptios là tail và xử lý đầu; chỉ học test/method, không copy algorithm nguyên.

**Exit gate:** reviewer xác nhận intentional change, cap/strict interior/old failure invariants giữ, native fixture và exact bytes đạt. Không tự nhận Q3 từ app chưa chạy.

## L2. Unified Diagnostic Log + Crash Reports

**Hiện trạng:** [TLinkLogStore][p-log] và [ServiceLogViewController][p-log-ui] đã có ptios console/service/history. Tránh hệ thống log thứ hai và flood main queue.

**Prompt:** L2a bounded query, filter typed theo ptios/TestHost hoặc nguồn app được phép rõ, severity/subsystem/category, time/line/byte limits, source/timestamp/dropped/truncated. L2b cancellable stream, bounded queue/backpressure/batched notification, end reason và stop callback. L2c read-only crash report inventory/read của ptios/TestHost giới hạn path/content/size; chọn cụ thể, redact sensitive, không arbitrary path/system-wide log stream. Tận dụng log store + history; không raw predicate/shell, không token/clipboard/user content log, không always-on collector mặc định. Capability theo runtime/permission, không cấp quyền mới.

**Scope:** [TLinkLogStore][p-log], [log UI][p-log-ui], [console budget][p-log-budget], [history][p-history], [console safety][p-log-check], [production log safety][p-production-log].

**Acceptance:** filter validation, bounds, flood + slow consumer/drop count, cancellation no late callback/end once; idle CPU/memory soak, concurrency/session isolation; Unicode/oversized lines, private content redaction; crash log absent/truncated/oversized, traversal/path substitution safe reject; UI notification batch, no main queue starvation. Q0/Q1 fixtures + Q3 device diagnostics.

**icli tham khảo:** [HostCommands log][i-host-cmd], [Host.swift][i-host], [Syslog.swift][i-syslog], [SyslogFilter][i-sysfilter], [Logging.m][i-logging], [Syslog native test][i-log-test-objc], [Syslog Swift test][i-log-test-swift], [runner][i-log-test-script], [host soak cancel/idle CPU][i-soak]. Học typed filters, bounded read, stream semantics; không nhập quyền đọc all-system logs hoặc arbitrary crash path.

**Exit gate:** L2a query ổn trước streaming; L2b bounded/cancel proved trước crash expansion; review riêng từng subphase nếu diff lớn; Q3 source permissions/CPU thực tế ghi rõ.

## S2. Brightness, Volume, Rotation Lock, Low Power Mode

**Prompt:** S2a read-only capability phát hiện brightness/absolute volume (loại volume rõ), rotation lock (không suy từ orientation), Low Power, timezone nếu có use-case. S2b setter brightness/volume/rotation lock chỉ trên backend chính xác, không thay hardware key legacy. Validate finite/range, explicit action + read-back tolerance, accepted khác verified, unavailable/rejected/timeout/cancel rõ. Auto-brightness/external change/OS restriction ghi trạng thái. Low Power ban đầu read-only; timezone không tự thay đổi, không tự thêm setter. Không entitlement/bypass mới. Test thay đổi cấu hình chỉ opt-in trên test device, snapshot trạng thái ban đầu và safe restore trong success/failure; không ghi đè thay đổi ngoài test.

**Scope:** [device bridge][p-device-bridge], [server][p-server], [Screen.xm][p-screen], [Task.xm][p-task], [device fixture][p-info-test], [native budget][p-budget], [license policy][p-license].

**Acceptance:** read-only no side effects, boundary 0/1 or range documented, NaN/invalid; hardware key regression; actual value mismatch/timeout/unsupported, external change, auto-brightness, restoration/error/cancel; device verification riêng thay vì đo bằng response ok. Báo ma trận runtime cho từng setting.

**icli tham khảo:** [DeviceCommands][i-device-cmd], [SystemControl.swift][i-control], [SystemModes.swift][i-modes], [TimeZone.swift][i-timezone], [Levels.m][i-levels], [Audio.m][i-audio], [Modes.m][i-modes-back], [acceptance tests/read-back/restore][i-accept], [host soak][i-soak]. Chỉ học accepted/verified và restore; không sao chép control khác ngoài scope.

**Exit gate:** S2a ra contract + verified capability; mỗi setter S2b chỉ quảng bá supported sau read-back và device qualification. Unsupported giữ đúng trạng thái, không làm bằng workaround can thiệp quyền.

## A2. Running Apps và URL Handler

**Hiện trạng:** listBundles/appInfo/appState/appPid/appPaths/openApp/killApp/frontMostAppId đã có. Bổ sung inventory đang chạy có completeness/provenance, lookup scheme cụ thể không launch.

**Prompt:** Additive listRunningApps() và canHandleURL()/handler lookup theo capability, reuse app/process backend. Foreground/background/unknown/unverified + timestamp/source/partial; không xem thiếu dữ liệu như không có app. PID/bundle/executable identity theo backend đáng tin, xử lý update, helper/extension, PID reuse. URL lookup chỉ query cụ thể với input cap; không tự mở app, không liệt kê toàn bộ scheme/installed private data qua remote mặc định. Không expose raw processes/command args/arbitrary app container paths; giữ launch/kill legacy, license/security.

**Scope:** [Process.xm][p-process], [device bridge][p-device-bridge], [server][p-server], [Task.xm][p-task], [app-state fixture][p-app-state-test], [app-info fixture][p-app-info-test], [open URL fixture][p-open-url-test].

**Acceptance:** app installed not running, foreground/background switch, PID change/reuse, update path, helper/extension, private API unavailable/partial, source mismatch, URI invalid/oversized; lookup không launch; unchanged app legacy; response bounded, ordering deterministic.

**icli tham khảo:** [AppCommands Running/List/URL handler][i-app-cmd], [Apps.swift][i-app], [RunningApps.m][i-running], [AppHandlers.m][i-handler], [IcliSystem Apps][i-system-app], [Launch verification][i-launch], [acceptance][i-accept]. Học fallback RunningBoard/executable/path và verification; partial có thể bỏ app, không coi empty chắc chắn.

**Exit gate:** nguồn inventory/partial rõ, không thêm side effects, Q0/Q1/Q2 và Q3 mức xác minh thực tế.

## C1. Clipboard Metadata

**Hiện trạng:** clipboard text/image và keyboard/paste backend đã rộng, [TrollStore clipboardd][p-clipboard] + native bridge/Rootfull routes. Chỉ thêm metadata/read-back verification, không thay daemon.

**Prompt:** Additive device.clipboardInfo() theo capability: content types, change count/generation, available/source, image dimensions nếu quyền phù hợp đã có, consistency. Metadata mặc định không trả text/image bytes/hash; không tăng quyền truy cập nền hoặc suppress prompt, không log clipboard content. Đọc snapshot và kiểm change count trước/sau; external change -> inconsistent hoặc retry giới hạn. Optional verification sau write chỉ đọc lại trong phạm vi thao tác được phép; không thay text/image legacy. Giữ input/output cap/cancellation.

**Scope:** [clipboardd][p-clipboard], [server][p-server], [device bridge][p-device-bridge], [text fixture][p-clipboard-text-test], [image fixture][p-clipboard-image-test], [native budget][p-budget].

**Acceptance:** empty, text tiếng Việt/emoji, image, multiple types, unavailable change count, external concurrent modification, background permission denied, dimensions invalid/oversized, write/read-back mismatch, no content in logs/metadata default. TestHost round-trip trên test clipboard có phép, restore an toàn nếu test can thiệp.

**icli tham khảo:** [README clipboard commands][i-readme], [CLI registration][i-cli], [Clipboard command definitions trong AppCommands.swift][i-app-cmd], [Clipboard.swift clipboardInfo/update verification][i-clipboard], [acceptance clipboard_roundtrip/restore][i-accept]. icli đọc nội dung trong clipboardInfo; ptios chỉ lấy metadata tối thiểu theo chính sách trên, không sao chép quyền/nội dung.

**Exit gate:** metadata/source/consistency đúng, không tăng permission/quyền riêng tư, capability per runtime, Q3 nếu test device.

## I1. iPad Pointer

**Entry:** G1 + Q1 reviewed; có nhu cầu iPad pointer và thiết bị/runtime kiểm chứng. Nếu không, DEFERRED (không làm feature chưa có use-case). Pointer khác swipe/touch; virtual pointer created không chứng minh hover/click/scroll thật.

**Prompt:** Khảo sát pointer capability backend hiện hữu, chỉ implement thao tác có hỗ trợ xác minh. move/hover, button down/up, click/secondary/middle nếu có, scroll phase start/update/end/cancel, validation finite/bounds theo Geometry v2, ownership/session cleanup, parent budget. Không masquerade swipe thành hover/click, không thay multi-touch API/permission. Stop/disconnect release held input và không callback late. Không thêm privileged backend riêng chỉ để support iPad.

**Scope:** [Screen.xm][p-screen], [touch frame core][p-touch], [native geometry/region][p-region], [server][p-server], [native budget][p-budget], [zoom contract][p-zoom].

**Acceptance:** TestHost hover state và actual button event/counter, click/secondary/middle supported, scroll target và phase, orientation/bounds, pointer/touch concurrency, stop giữa button down/up/scroll, unsupported device, no held input; Q3 iPad thực là điều kiện quảng bá feature.

**icli tham khảo:** [ScreenCommands Click/Scroll][i-screen-cmd], [Pointer.swift][i-pointer], [Pointer.m][i-pointer-back], [InterfaceGeometry][i-geom-swift], [acceptance pointer_click/pointer_scroll][i-accept]. Test icli có ghi virtual device không phải iPad; không coi trường hợp đó là ground truth.

**Exit gate:** Q3 iPad + correct event effects. Không có iPad/feature nhu cầu: ghi DEFERRED/UNSUPPORTED theo evidence, chuyển M1 mà không báo xong implementation.

## M1. Service/Package/Project Diagnostics (selective, read-only)

**Prompt:** Reuse StreamSupervisor/helper policies; bổ sung status/version/PID/uptime/startup/restart reason của service ptios-owned, package/version của chính thành phần ptios, metadata file/directory trong project root được cấp phép, read-only ptios-owned plist với typed schema. Path containment, symlink/race handling, count/byte/depth cap, permission/ownership/capability, no arbitrary read. Không thêm installer, uninstall, package-manager clone, restart/kill arbitrary service, shell, filesystem write, đọc plist app khác, thay cấu hình hệ thống. Không mở raw launchd service inventory toàn thiết bị. Những action side effect chỉ là nhiệm vụ sau có approval/thiết kế riêng.

**Scope:** [StreamSupervisor][p-supervisor], [SupervisorHelper][p-supervisor-helper], [supervisor safety][p-supervisor-test], [server][p-server], [device bridge][p-device-bridge], [license task policy][p-license], [rootfull license policy][p-root-license]. S1/L2 schema và diagnostics dùng lại, không tạo hệ thống thứ hai.

**Acceptance:** service healthy/stopped/restarting/unknown, stale PID/version, startup error; bounded list, symlink/traversal/permission/race safe rejection, typed plist invalid/missing, package absent, no side effects/no arbitrary file read; preserve supervisor state machine and budgets. Build/device read-only validation, report unsupported.

**icli tham khảo có chọn lọc:** [ServiceCommands][i-service-cmd], [Services Swift][i-services], [IcliSystem Services][i-system-services], [HostCommands package status][i-host-cmd], [Packages][i-packages], [FS commands][i-fs-cmd], [Filesystem][i-fs], [Prefs commands][i-prefs-cmd], [Preferences][i-prefs], [LaunchdPlistPaths test][i-launchd-test], [package consumer checks][i-package-test], [acceptance][i-accept]. Chỉ dùng phần status/read/validation phù hợp; không sao chép command install, filesystem mutation hoặc service mutation.

**Exit gate:** read-only scope được chứng minh, không permission expansion, supervisor/diagnostic existing behavior unchanged. Hoàn tất roadmap khi mọi batch bắt buộc qua review/qualification theo mức được ghi, batch optional có quyết định rõ, và CI/release blockers riêng (bao gồm Worker) được xử lý ở đúng scope.

## 2. Những phần không nên nhập từ icli vào ptios

- Không thay automation core hiện tại bằng icli: ptios đã có frame/image/OCR, touch/multitouch, Smart Wait/AX resolver, stream/WebTango, script lifecycle/cancellation/license/resource policies tốt hơn cho automation dài hạn.
- Không expose Keychain, security material, lock state tampering, arbitrary system/config/filesystem/network capture hoặc runtime reflection cho remote automation. Không bổ sung shell/installer/privileged service framework tổng quát. Không cần sao chép reboot/bootlogo/location spoofing/passcode hoặc thao tác không thuộc mục tiêu automation.
- Không nhập Swift SDK/Argument Parser/archive dependency vô điều kiện; không đánh đồng tvOS với target iOS hiện tại. Không tăng quyền chỉ vì upstream có cách gọi private API.
- Nếu muốn bổ sung khả năng quản trị có side effect trong tương lai, cần nhiệm vụ mới có need/authorization, threat model, capability rõ và privilege tối thiểu; không gộp vào roadmap này.

## 3. Review checkpoint dùng lại sau mỗi batch

**Agent triển khai điền trước khi yêu cầu review (không tự đánh dấu VERIFIED):**

| Trường | Giá trị |
|---|---|
| Batch ID / iteration | |
| Base HEAD / candidate HEAD / git status | |
| Contract / intentional changes | |
| Tracked / staged / unstaged / untracked | |
| Acceptance từng case + evidence | |
| Q0 exact commands / platform / result | |
| Q1 Apple fixture / result hoặc not run | |
| Q2 build/runs đúng SHA hoặc not run | |
| Q3 device/runtime/OS, pass/fail/skip hoặc outstanding | |
| Mức độ tương thích runtime và legacy | |
| Memory/cancel/permission/privacy invariants | |
| Open issues / rollback plan | |
| Recommendation | |

**Reviewer điền:** finding P0/P1/P2 theo file:line và đường thực thi; test độc lập và kết quả; limit chưa kiểm; quyết định FIX_REQUIRED / VERIFIED theo những gate thực sự đạt; tracker cập nhật chỉ sau evidence. Người dùng có thể yêu cầu review từng batch mà không commit/push, hoặc review lại chính candidate SHA đã push. Không suy ra local chưa commit từ public GitHub.

## 4. Chỉ mục link cố định (icli và ptios)

Các link reference nằm dưới đây được ghim vào commit đầy đủ. Với mỗi batch, đọc command và implementation thực tế trước khi dùng test tham khảo. Nếu upstream không có tính năng tương đương, tài liệu ghi rõ và lấy ptios làm oracle.

[i-readme]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/README.md
[i-license]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/LICENSE
[i-notices]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/THIRD_PARTY_NOTICES.md
[i-package]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Package.swift
[i-release]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/docs/releases/1.1.1.md
[i-release-ci]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/.github/workflows/release.yml
[i-screen-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/ScreenCommands.swift
[i-screen]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Input/Screen.swift
[i-capture]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Capture.m
[i-ax]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Accessibility.m
[i-geom-swift]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Input/InterfaceGeometry.swift
[i-geom-c]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/InterfaceGeometry.c
[i-geom-h]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/include/IcliInterfaceGeometry.h
[i-geom-test]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/InterfaceGeometry/main.swift
[i-geom-run]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/test-interface-geometry.sh
[i-pointer]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Input/Pointer.swift
[i-pointer-back]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Pointer.m
[i-testhost]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/TestHost/main.m
[i-testhost-plist]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/TestHost/Info.plist
[i-build-testhost]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/build-testhost.sh
[i-accept]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/acceptance.py
[i-soak]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/HostSoak/Sources/IcliHostSoak/main.swift
[i-soak-run]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/host-soak.py
[i-device-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/DeviceCommands.swift
[i-device]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Device/Device.swift
[i-system-device]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliSystem/Device.swift
[i-host-device]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliSystem/Host.swift
[i-system]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/System.m
[i-control]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Device/SystemControl.swift
[i-modes]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Device/SystemModes.swift
[i-timezone]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Device/TimeZone.swift
[i-levels]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Levels.m
[i-audio]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Audio.m
[i-modes-back]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Modes.m
[i-host-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/HostCommands.swift
[i-host]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Host/Host.swift
[i-prefix]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Host/FilePrefix.swift
[i-syslog]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Host/Syslog.swift
[i-sysfilter]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Host/SyslogFilter.swift
[i-logging]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/Logging.m
[i-log-test-swift]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/Syslog/main.swift
[i-log-test-objc]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/Syslog/main.m
[i-log-test-script]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/test-syslog.sh
[i-app-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/AppCommands.swift
[i-app]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Apps/Apps.swift
[i-running]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/RunningApps.m
[i-handler]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliPrivate/AppHandlers.m
[i-system-app]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliSystem/Apps.swift
[i-launch]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliLaunch/Launch.swift
[i-clipboard]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Clipboard.swift
[i-cli]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/Icli.swift
[i-service-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/ServiceCommands.swift
[i-services]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Services.swift
[i-system-services]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliSystem/Services.swift
[i-packages]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Host/Packages.swift
[i-fs-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/FileSystemCommands.swift
[i-fs]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Filesystem.swift
[i-prefs-cmd]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/icli/PrefsCommands.swift
[i-prefs]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Sources/IcliKit/Preferences.swift
[i-launchd-test]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/Tests/LaunchdPlistPaths/main.swift
[i-package-test]: https://github.com/owngoal-dev/icli/blob/4f7e144678181e37a7c8aba8b16d990b9e031a31/scripts/check-package-consumer.py

[p-correct]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/trollstore-frame-production-correctness.md
[p-frame]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/trollstore-frame-lifecycle.md
[p-review]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/trollstore-frame-production-review.md
[p-store]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/streamd/TLinkFrameStore.inc
[p-server]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/streamd/POCSocketServer.mm
[p-life]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkFrameLifecycle.h
[p-storage]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkImageStorage.h
[p-budget]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkNativeBudget.h
[p-frame-fixture]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/trollstore-frame-runtime-test.mm
[p-frame-safety]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-trollstore-frame-safety.mjs
[p-ocr]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/TesseractOCRTask.mm
[p-image]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/Image.xm
[p-bridge]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/jsruntime/TLinkInProcessNativeBridge.mm
[p-device-bridge]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/jsruntime/TLinkautoDeviceBridge.h
[p-task]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/Task.xm
[p-ocr-policy]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkOCRPolicy.h
[p-ocr-wire]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkVisionOCRWire.h
[p-ocr-p3]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/ocr-p3-background-uiservice.md
[p-ocr-p4]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/ocr-p4-direct-inline.md
[p-ocr-check]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-ocr-safety.mjs
[p-vision-check]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-vision-ocr-wire-safety.mjs
[p-screen]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/Screen.xm
[p-region]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkNativeRegion.h
[p-image-region]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkImageRegion.h
[p-ui]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/ui-tree-v1.md
[p-ax]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkAccessibilityTree.mm
[p-ax-budget]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkAXWireBudget.h
[p-touch]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkNativeTouchFrames.h
[p-zoom]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/zoom-p1-multitouch.md
[p-ui-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/Test-TLinkUITree.ps1
[p-root-ui-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/Test-TLinkJailbreakUITree.ps1
[p-smart-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/Test-TLinkSmartWaitV1.ps1
[p-ocr-qual]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/Collect-TLinkVisionOCRQualification.ps1
[p-bench]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/benchmark_ios_device.sh
[p-process]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/pccontrol/Process.xm
[p-license]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/license-task-policy.md
[p-root-license]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkRootfullLicensePolicy.mm
[p-history]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkRunHistory.mm
[p-history-doc]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/docs/run-history-failure-evidence-v1.md
[p-history-fixture]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/history-console-tail-runtime-fixture.inc
[p-history-check]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-run-history-safety.mjs
[p-log]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/app/TLinkLogStore.mm
[p-log-ui]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/app/ServiceLogViewController.mm
[p-log-budget]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkConsoleLogBudget.h
[p-log-check]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-console-log-safety.mjs
[p-production-log]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-production-log-safety.mjs
[p-clipboard]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/clipboardd/main.mm
[p-clipboard-text-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-clipboard-text-runtime-fixture.inc
[p-clipboard-image-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-clipboard-image-runtime-fixture.inc
[p-app-state-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-app-state-runtime-fixture.inc
[p-app-info-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-app-info-runtime-fixture.inc
[p-open-url-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-open-url-runtime-fixture.inc
[p-info-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/test/native-device-info-runtime-fixture.inc
[p-supervisor]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/stream-app/app/StreamSupervisor.mm
[p-supervisor-helper]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/shared/TLinkSupervisorHelper.h
[p-supervisor-test]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/scripts/check-supervisor-child-safety.mjs
[p-build]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/.github/workflows/build.yml
[p-stream-ci]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/.github/workflows/stream-app.yml
[p-web-ci]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/.github/workflows/webtango.yml
[p-worker-ci]: https://github.com/dha-cell12/ptios/blob/7937e92484533897b5b589319df2aeb2f4a84183/.github/workflows/license-worker.yml
