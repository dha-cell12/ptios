# L2a — bounded diagnostic log query: contract và handoff

25/12/2026. **IMPLEMENTED_UNREVIEWED — Apple/build/device outstanding.** Tiếp tục theo giao việc người dùng sau L1. HEAD/base `57c8356c30b4d19ee3be065d2279961bd26c2d83`, branch `codex/consolidate-legacy-implementations`. Input có **21 tracked unstaged + 18 untracked S1/L1**, staged rỗng; không coi các batch này đã qua review. Handoff tổng candidate: **25 tracked unstaged + 27 untracked, staged rỗng, HEAD không đổi**. L2a không dùng console-file tail nên không phụ thuộc việc nghiệm thu L1 để đọc file. Không commit/push/rerun CI hoặc thao tác iPhone.

Phạm vi lần này là **L2a local query cho app ptios/StreamControl**, trên `TLinkLogStore` hiện có. L2b streaming và L2c crash reports vẫn PLANNED; chưa chuyển S2. Không thêm store/collector/backend thứ hai, OSLog reader, syslog feed hoặc remote/JS/task transport. Root runtime, streamd và TestHost chưa có API này; capability nêu rõ.

## Native API và nguồn dữ liệu

```objective-c
NSDictionary *capabilities = [TLinkLogStore diagnosticQueryCapabilities];
NSDictionary *result = [[TLinkLogStore sharedStore] queryWithOptions:@{
    @"source": @"ptios_service_ui",
    @"severity": @"any",
    @"subsystem": @"ptios",
    @"category": @"service_ui",
    @"maxLines": @100,
    @"maxBytes": @16384,
    @"maxScanLines": @256,
    @"timeoutMs": @100
}];
```

`nil`/empty options dùng defaults. Chỉ nhận NSDictionary với tối đa mười key được biết. Không path, bundle/process lookup, raw predicate, regex hoặc shell. Source khác tên duy nhất ở trên trả `log_query_source_unsupported`; field/type/range không hợp lệ trả `log_query_invalid_options`.

| Option | Contract |
|---|---|
| source | Chỉ `ptios_service_ui`, default cùng giá trị. Không phải all-system logs hay log riêng của app khác. |
| severity | Exact lowercase `any`/`unknown`/`debug`/`info`/`notice`/`warning`/`error`/`fault`, default any. Legacy append không có attribution nên mọi entry hiện tại là **unknown**. Filter error có thể trả rỗng nhưng không chứng minh service không có lỗi; status luôn partial, có warning. Không suy severity từ text. |
| subsystem / category | Literal ASCII 1…64 ký tự, không whitespace/regex; lần lượt so với component metadata `ptios` / `service_ui`. Không phải OS subsystem/category thu thập từ unified log. Filter khác có thể không match. |
| sinceMs / untilMs | Inclusive wall epoch milliseconds, defaults 0…9007199254740991. Strict NSNumber integer, từ chối bool, fractional/NaN/Inf/negative/overflow và since>until. Kiểm numeric comparison để không nhận fractional NSDecimalNumber bị double-round vào integer. |
| maxLines | 1…200, default 100. Chọn newest matching entries rồi trả oldest-first theo **ingestion order**, không sort theo wall clock. |
| maxBytes | 2048…65536, default 16384. Giới hạn serialized success JSON UTF-8 của toàn response; final encoding được đo lại. |
| maxScanLines | 1…512, default 256. Snapshot tối đa số entry này ở cuối retained store; không copy/scans toàn store nếu caller từng đặt legacy maximumLineCount=0. |
| timeoutMs | 1…250, default 100. Native child deadline chia sẻ cancellation/deadline/output của parent khi có. |

Capability `diagnostic_log_query_capabilities_v1` công bố query schema/limits/filters, `runtime:ptios_control_app`, severity attribution unknown, component subsystem, timestamp source, cancellation inherited_native_budget; stream/crash/system-wide/remote transport đều false.

Success có `ok:true`, `schema:diagnostic_log_query_v1`, `version:1`, `status:partial`, source/scope/order, query monotonic observation time, entries và counters. `partial` thể hiện local retained scope và severity không có attribution, không giả completeness toàn hệ thống. Entry gồm bounded message, fixed source/component metadata, severity unknown, ingestion timestamp hoặc null, truncated/redacted flags. Timestamp lấy tại main-queue store ingestion, cùng NSDate dùng tạo display prefix cũ; **không** parse prefix locale, không coi là original event time. Wall clock có thể đổi nên time filter không early-break theo thứ tự thời gian.

`scannedEntries`/`matchedInScan` chỉ tính phần đã duyệt, không phải total matching toàn lịch sử. `retainedEntries`, `droppedRetainedEntries`, `clearedEntries` là decimal uint64 strings; counters saturate, lifetime của instance process. Dropped chỉ đếm retention eviction từ store, clear có counter riêng; không có số liệu pending main-queue producer bị bỏ nên có warning `pending_queue_not_counted`. `truncated` nói scan/row/byte/text cap hoặc invalid row, khác với lịch sử đã evict được báo riêng.

Errors gồm invalid_options/source_unsupported/busy/unavailable/timeout/cancelled/output_limit/failed với prefix `log_query_`. Không trả truncated JSON prefix hoặc success sau observed stop. Không echo raw options, exception message hoặc log text vào lỗi.

## Storage, bounds và privacy

- Existing store vẫn chỉ một retained collection. Entry giờ giữ formatted display string cũ cùng ingestion time; không duplicate một message ring khác. Default maximumLineCount=500, semantics 0=unlimited, asynchronous append/clear và per-append notification giữ nguyên. allLines/recentLines vẫn trả immutable strings theo thứ tự cũ; chúng là legacy APIs, không tự nhận quota mới của query.
- Query snapshot tối đa 512 entry references trên owner main queue. Entry đã admit là immutable qua API; background query giữ snapshot qua eviction/clear. Không giữ main queue trong phần filter/redaction/encoding nếu query được gọi từ background. Clear không hồi tố xoá snapshot đã lấy của caller.
- Tối đa **hai query active/waiting** mỗi process bằng RAII admission. Không tạo queue/collector/timer mới, không polling. Existing main-queue residence dùng cùng native budget qua `TLinkNativeDispatchSync`. Snapshot exceptions được bắt **trong** dispatched block rồi trả unavailable, tránh throw xuyên GCD. Final query catches NS/C++ faults và giải phóng scope/admission.
- Mỗi message prefix tối đa 1.024 UTF-16 units, giữ surrogate pair bằng existing `TLinkConsoleLogPrefix`. Suppress cả dòng nếu bounded prefix chứa nhãn nhạy cảm như password/secret/token/Bearer/authorization/cookie/credential/license key/private key/account/serial/IDFV/clipboard/pasteboard hoặc nhãn tiếng Việt liên quan. Không trả value đã phát hiện, không log nội dung đó. Đây là conservative suppression của known labels, không thể phân loại mọi secret hoặc dữ liệu riêng tư không có nhãn; nguồn vẫn là existing local service diagnostics, không mở nguồn app khác/remote.
- Serialize một row bounded để đo trước admission; output quota dành 2.048 byte cho envelope, cộng row bytes/comma bằng checked arithmetic. Không nhận một phần row. Final success JSON được đo lại và check parent remaining output trước handoff. Foundation/internal formatter allocations không phải hard RSS cap; source retained strings có thể lớn theo legacy logger, query chỉ materialize bounded prefix/result.
- Deadline/stop được kiểm trước/qua queue residence, mỗi scanned row và cuối encoding. Không thể preempt Foundation call hoặc công việc noncooperative trước nó trên main queue; timeout không hứa hard wall-clock return.
- `StreamControl_CFLAGS` thêm **-fobjc-arc-exceptions** để ARC query temporaries được cleanup khi native exception. Không đổi iOS floor, entitlement, license/pairing policy hoặc service control.

## Service log UI

Màn hình dùng query capped 200 rows/64 KiB/512 scanned, hiển thị message đã suppress cùng thông báo omitted/redacted khi cần. Không gọi unbounded allLines để join toàn retained store. Các notification được coalesce thành một pending view refresh trên main queue; callback giữ weak view và bỏ qua view đã deallocate. Existing notification contract của store không thay đổi; không tuyên bố producer/main-ingestion queue đã bounded hoặc streaming/backpressure L2b hoàn tất.

## File và bảo toàn scope

| File | Lý do |
|---|---|
| `shared/TLinkDiagnosticLogQuery.h` | Portable limits, time/severity matching, checked output quota, saturating counters và two-query admission. |
| `shared/TLinkDiagnosticLogQueryNative.h` | Strict native options, source/capability, safe UTF-16 prefix, suppression và ingestion time validation. |
| `stream-app/app/TLinkLogStore.h/.mm` | Additive native API; structured entries trong collection hiện có, bounded immutable snapshot/query, counters/native parent scopes. |
| `stream-app/app/ServiceLogViewController.mm` | Consume bounded/suppressed results, coalesced weak view refresh. |
| `stream-app/app/Makefile` | ARC exception cleanup flag. |
| `test/diagnostic-log-query-safety-test.cpp`, `diagnostic-log-query-runtime-test.mm` | Portable core và current Foundation store/query/view-method runtime fixtures. |
| `test/fixtures/diagnostic-log-store-before-l2a.h/.mm`, `diagnostic-log-query-contract.json` | Exact HEAD predecessor captured for current-versus-legacy healthy API/notification/retention parity; không sửa fixture/hash cũ. |
| `scripts/check-diagnostic-log-query-safety.mjs` | Q0 + current-source extraction/guards, Darwin native branch. |
| Hai workflows, tracker/handoff | Thêm một checker command và cập nhật tiến độ; không dispatch workflow. |

Native fixture compiles actual current store/header và actual `logStoreDidChange`/`reloadLog` bodies. Clock cố định để so display timestamps; chỉ JSON encode/snapshot seams inject nil/NS/C++/stop faults. Golden class là exact preceding header/implementation đổi class/notification name để chạy cùng binary. UIKit text view/layout thay bằng Foundation stand-in: test actual coalescing/reload logic, không phải device rendering evidence.

## Validation và gate

Windows x64/PowerShell, MSVC 19.29, Node 20.20.2; vcvars64.bat, CXX=cl, NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`.

- `& "$env:TEMP/ptios-l2a-check.cmd"`: **PASS** `node scripts/check-diagnostic-log-query-safety.mjs`. Q0 gồm strict numeric policy ranges, inclusive time/unknown severity, 100k independent byte/row quota oracles (SIZE_MAX), saturating counters, UTF-16 surrogate boundary và 80k concurrent admission attempts, zero final admissions. Source/fixture/dependency guards PASS.
- `& "$env:TEMP/ptios-l2a-o2.cmd"`: **PASS** `/O2` portable, checker JS syntax và bốn native macro/assert preprocess. Vòng đầu preprocess phát hiện comma trong NSArray literal của một assert ở fixture; đã thêm parentheses và kiểm lại PASS. Không tính preprocess là Objective-C++/Apple compile.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **99/99 workflow-discovered local checkers PASS**, một full run không retry; log `%TEMP%/ptios-a1-all.log`. Các nhánh Apple ghi NOT RUN trên host này. Final focused L2a checker/preprocess được kiểm lại khi chốt native error taxonomy.
- `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep, 165 file existence). Không dispatch workflow hoặc tuyên bố YAML parser/Apple build PASS.
- Final worktree audit xác nhận **36 file S1/L1 byte-identical**, ngoài hai workflow thêm checker và tracker cập nhật tiến độ. Existing predecessor specs/oracles không đổi. `git diff --check` và whitespace/EOF của toàn bộ untracked PASS.

**Q1 Apple NOT RUN.** Checker nối current Foundation/GCD fixtures cho:

- Frozen append/allLines/recentLines/clear formatting/order/async notification parity, held snapshots và maximumLineCount=0 legacy semantics.
- Current parser bool/fraction/NSDecimal/time/unknown key/source/regex-path refusal; severity/component/time filters; actual JSON byte cap (kể cả 2.048-byte envelope-only result), newest-match ordering, scan/line/text limits.
- Unicode/oversized line, known sensitive label suppression, drop/clear counters, instance isolation, time unavailable helper.
- Parent cancel/deadline/output, cancellation during encode, NS/C++/nil encode faults, NS/C++ main snapshot faults, TLS/admission unwind; 16 background queries through real main queue with bounded admission.
- Actual view refresh methods: 1.000 notification-handler calls → one pending refresh, no raw known-sensitive UI content, weak callback không giữ view sau deallocation. Notification registration/UIKit lifecycle cần device qualification riêng.

**Q2 build/package NOT RUN**, chưa có artifact/evidence cho candidate này trên app/Rootfull/rootless/roothide/TrollStore observe/enforced. **Q3 outstanding:** chưa render UIKit trên device, đối chiếu log/time/source thực, đo memory/idle CPU/main responsiveness/soak hoặc permissions. Root/streamd/TestHost query sources unsupported; system-wide logging, remote API, L2b stream/end/cancel callback/backpressure và L2c bounded crash reports chưa triển khai.

Đề nghị review L2a native query/privacy/quota/main-queue lifecycle và toàn working tree S1/L1 đang giữ. Không tự đánh dấu VERIFIED. Sau review hoặc giao việc tiếp theo mới tiến hành L2b; chưa chuyển S2.

## Preventive exact integer follow-up (407c3ed7)

A2's native CI error review identified the same mixed NSNumber compare pattern
in the shared TLinkDiagnosticLogInteger helper. The L2a contract already
explicitly rejects fractional NSDecimalNumber values even when rounding to
double makes them integral. The existing sinceMs fixture uses
9007199254740990.5. Preserve that contract using an exact NSDecimalCompare
against the candidate integer, reject decimal NaN without bridging, and leave
ordinary NSNumber handling and every existing option range unchanged. The
helper continues to publish its output only on success. L2b stream and L2c crash
options/summary fields using this helper inherit the same strict validation;
no routing, logging, file access, retention or device qualification changes.

The added L2a fixture checks valid decimal endpoints including MaxEpoch,
near-integer fractional/boundary refusals, NaN, ordinary number parity,
unchanged output on failure, and the actual store's invalid-options envelope.
Windows L2a query, L2b stream and L2c crash checker portable/source guards
passed. This is preventive evidence, not a reported L2 Apple CI failure or
passing Apple execution. Foundation/GCD/Apple/package/device checks remain
outstanding.

## Apple compiler follow-up (c2faab74)

The user-provided macOS CI log reported eleven compile errors in the L2a
Foundation fixture (the check had not yet reached native execution). Two
current-store lambdas in the extracted implementation legitimately return nil:
stream admission failure (the public stream API is nullable) and the query
budget stop selector when no stop is active. Give those local lambda return
types explicit _Nullable annotations in the production TLinkLogStore.mm.
L2a and L2b compile the same store source, and both checkers guard these types.

The generated legacy .inc had merged an audited NS_ASSUME_NONNULL header
and its separate, historically unannotated implementation into one include
file. Clang checks nullability completeness per included file. Restore their
separate generated header and implementation boundaries, with only the existing
legacy-name and fixed-clock transformations. Both frozen source files, the
contract hash/spec and frozen behavior assertions remain unchanged. No warning
is disabled. The current UI reload method also replaces GNU typeof(self) with
the explicit weak TLinkServiceLogViewController pointer valid in strict C++14,
preserving the existing weak capture/strong promotion and nil guard.

A Windows Clang 12 frontend syntax probe (clang-tidy, ARC, -std=c++14,
-Werror, minimal Objective-C++ class stubs) reproduced the merged-file
nullability-completeness and strict typeof errors; separate files and the
explicit weak type/nullable lambdas compiled in that probe. This is not Apple
Foundation compilation. The local normal L2a query, L2b stream and L2c crash
checkers passed portable/source guards; no Apple native execution was available
on Windows. A complete 106/106 local checker regression passed in one run,
log `%TEMP%/ptios-l2-sdk-diagnostics-local-106.log`.

The automatic Apple diagnostic artifact for run #459 was produced but its
preflight failed before any declared checker could run (106 NOT_RUN).
The separate [diagnostics follow-up](icli-apple-native-diagnostics.md) fixes
that confirmed SDK-selection blocker. No further Apple checker results can
be inferred from this artifact. The production API/gates/permissions, store
behavior and device qualification remain unchanged.
