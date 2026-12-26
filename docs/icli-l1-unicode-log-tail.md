# L1 — Unicode Log Tail: intentional change và handoff

25/12/2026. **IMPLEMENTED_UNREVIEWED — Apple/build và device qualification outstanding.** Người dùng giao tiếp tục sau S1. HEAD/base vẫn `57c8356c30b4d19ee3be065d2279961bd26c2d83`, branch `codex/consolidate-legacy-implementations`. Khi bắt đầu đã có **16 tracked unstaged + 11 untracked S1**, staged rỗng. Tại handoff tổng candidate S1+L1: **21 tracked unstaged, 18 untracked, staged rỗng, HEAD không đổi**. Giữ candidate S1, không suy ra S1 review PASS. L1 không commit/push, không chạy CI hoặc thiết bị; dừng trước L2 để review.

## Thay đổi có chủ đích

Production thực tế ở **`shared/TLinkRunHistory.mm`**, dùng chung Root/TrollStore; đường dẫn `pccontrol/TLinkRunHistory.mm` trong phần mô tả cũ của roadmap không tồn tại. C03x đã đọc descriptor đúng giới hạn, nhưng decode UTF-8 toàn cửa sổ làm rỗng tail khi cửa sổ bắt đầu giữa một ký tự hợp lệ. Đây là intentional behavior change, không phải consolidation regression.

L1 chỉ đổi bước giữa hoàn tất đọc và decode:

1. Giữ nguyên `open`/`fstat` cùng descriptor, fixed endpoint, buffer≤256 KiB và pread chunk≤64 KiB; không thêm syscall đọc byte trước cửa sổ.
2. Nếu `start>0`, bỏ maximal prefix gồm **1–3 continuation bytes 0x80…0xBF**; gặp byte continuation thứ tư thì từ chối. `start==0` không bỏ byte nào. Helper đọc tối đa bốn byte trong cửa sổ, không allocate/copy payload.
3. Dùng strict `NSString` UTF-8 decode **toàn bộ suffix**; invalid leader, overlong, surrogate, out-of-range scalar, invalid interior hoặc incomplete final character vẫn làm tail rỗng. Không lossy replacement, không tìm dòng sau để bỏ qua lỗi bên trong.
4. Giữ nguyên text-tail planner, newline/CRLF/blank handling, redaction, 50 dòng durable/1.000 ký tự mỗi dòng, status 3 dòng/240 ký tự. Failure vẫn giữ error gốc khi không lấy được tail; memory tail có sẵn vẫn bỏ qua file IO.

Chính sách chỉ biết cửa sổ đã bị cắt, không xác nhận các byte bỏ đi thuộc scalar hợp lệ trước cửa sổ vì không đọc lookbehind. Phần đầu của một dòng có thể vẫn thiếu. Marker cuối acceptance nằm trên **dòng riêng** sau ASCII padding: nếu marker nằm ngoài 1.000 ký tự đầu của một dòng quá dài thì line cap hiện hữu vẫn có thể loại marker, kể cả file không bị cắt. Không thay line policy để che trường hợp này.

Ví dụ cố định: file `262144+offset` byte, bắt đầu bằng `ế` (`E1 BA BF`), tiếp theo ASCII padding và newline + `Lỗi thử nghiệm 🚦` cuối file. Offset 0/1/2/3 đều decode được marker với policy mới; offset 1/2 trước L1 cho tail rỗng. Thêm explicit 2-byte `é`, 4-byte `🚦` và các vị trí cắt còn lại. Bytes đọc vẫn đúng 262144 cho mọi file lớn hơn cap, không đọc thêm để chứng minh ký tự bị cắt.

Không đổi JS API, wire/schema/version, task ID, permissions/entitlement, lock/recovery/write protocol, error taxonomy hoặc đường dẫn nguồn. File mất quyền, nonregular/symlink/missing, EOF sớm/truncate hoặc read lỗi vẫn trả empty best-effort tail; descriptor close trong finally. In-place writes trong cửa sổ vẫn không có atomic snapshot guarantee; không thêm durability/IO deadline/RSS guarantee.

## File và bảo toàn baseline

| File | Trách nhiệm |
|---|---|
| `shared/TLinkUTF8TailWindow.h` | C++14 range alignment bounded, không chứa decoder hoặc IO mới. |
| `shared/TLinkRunHistory.mm` | Include helper và thay strict decode toàn window bằng strict decode aligned suffix; phần còn lại giữ nguyên. |
| `test/unicode-log-tail-safety-test.cpp` | Portable scalar/cut oracle, boundary/overflow/null/malformed corpus; strict decoder trong test là oracle riêng, không phải production Foundation. |
| `test/unicode-log-tail-runtime-fixture.inc` | Actual current fallback + public failed finish, filesystem faults/races, byte cap, UTF-8 refusal, evidence persistence/redaction/status limits. |
| `scripts/check-run-history-safety.mjs`, `test/run-history-runtime-test.mm` | Existing Apple harness compile current production, đồng thời extract exact pre-L1 fallback thành namespace riêng. |
| `scripts/lib/unicode-log-tail-baseline.mjs`, `unicode-log-tail-specs.json` | New exact reverse layer: whole current history hash → đảo đúng hai edits → whole base hash. Thêm hook trước elapsed-proof historical loader; không thay predecessor specs/hash/oracle. |
| `scripts/lib/history-elapsed-proof-baseline.mjs` | Nối reverse layer cho historical guards hiện hữu. |
| `scripts/check-unicode-log-tail-safety.mjs` | Q0 checker + source/fixture/mutation guards; trên Apple chạy actual history runtime checker. |
| Hai workflows, C03x contract, roadmap/handoff | Thêm một checker command, ghi intentional policy và evidence; không dispatch workflow. |

**Fixture C03x được giữ nguyên toàn bộ, kể cả assertion empty-tail khi split `é`.** Existing fixture chạy với exact preceding fallback (chỉ namespace alias ở runner); L1 fixture riêng chạy **current** production fallback và kiểm cả intentional difference lẫn unchanged faults/caps. Pre-L1 helper dùng cùng production text formatting hiện hữu; public Finish trong fixture vẫn gọi current shared implementation. New checker xác nhận hash của nguyên fixture C03x không đổi, source reversal idempotent và unrelated mutation bị từ chối. Native current source không bị thay bằng baseline để tính PASS L1.

S1 input được snapshot bằng hash trước khi làm L1. Ngoài hai workflow thêm checker và tracker cập nhật tiến độ, **24 file S1 giữ nguyên từng byte**, gồm toàn bộ production/status tests/specs/handoff. Không coi working tree hiện tại là candidate S1 đã review hoặc build.

## Acceptance và kết quả

Host Windows x64/PowerShell, MSVC 19.29, Node 20.20.2; CXX=cl, vcvars64.bat và NODE_OPTIONS=`--preserve-symlinks --preserve-symlinks-main`.

- `& "$env:TEMP/ptios-l1-check.cmd"`: **PASS** `node scripts/check-unicode-log-tail-safety.mjs` + `node scripts/check-run-history-safety.mjs`. L1 portable có 100k scalar/cut oracles, 262144+0/1/2/3 marker cases, leading prefix≤3, byte-zero distinction, SIZE_MAX/null/range cases và strict malformed/interior/end corpus. Existing history guard/core, recovery/owned buffer/elapsed/projection tests PASS. Đây là Q0, không thực thi Foundation trên Windows.
- `& "$env:TEMP/ptios-l1-o2.cmd"`: **PASS** L1 portable với `CL=/O2`, bốn module JS syntax và macro/assert preprocess hai native files. Preprocess không phải Apple compile. Không chạy `/O2` trên toàn history suite để lẫn với warning C4702 của core history cũ đã ghi ở handoff D1; default history suite PASS.
- `python "$env:TEMP/ptios-l1-preserve.py"`: **PASS** S1 byte preservation ngoài overlaps, predecessor specs và complete C03x runtime oracle không đổi.
- `sh.exe %TEMP%/ptios-a1-workflow-static.sh`: **688/688 PASS** (523 grep, 165 file existence). Không tuyên bố YAML parse hoặc CI execution.
- `& "$env:TEMP/ptios-a1-all.cmd"`: **98/98 workflow-discovered local checkers PASS**, một full run không retry. Log `%TEMP%/ptios-a1-all.log`; gồm S1, L1, history, native budgets/frame/image và existing guards. Các checker Apple branch ghi NOT RUN trên Windows.
- `& "$env:TEMP/ptios-l1-final-syntax.cmd"`: **PASS** JS syntax và native macro/assert preprocess sau khi hoàn tất current L1 persistence/status fixture; không Apple compile. `git diff --check` và whitespace/EOF toàn bộ untracked PASS; final worktree audit xác nhận counts/HEAD/branch/staged rỗng.

**Q1 Apple NOT RUN.** Đã nối các case sau vào actual current history Foundation/POSIX harness, cần Apple execution:

- Actual file 2/3/4-byte cut, `ế` offsets 0/1/2/3, marker tiếng Việt/emoji; so exact preceding fallback ở những case intentional difference.
- Invalid whole-file prefix, fourth continuation, malformed leader/interior/right edge, CRLF/empty/incomplete line. Không dùng toy JS/Python decoder làm bằng chứng Foundation.
- Count exact actual read bytes≤256 KiB, EINTR/short reads/read error/EOF, NS/C++ exceptions, descriptor close; real append/rename/truncate sau fstat, symlink/FIFO/directory/missing refusal.
- Actual `TLinkRunHistoryFinish` với empty memory tail: marker còn trong durable JSON; redaction/50×1000 cap và status 3×240 cap; invalid UTF-8 vẫn persist original failure; supplied nonempty tail không đọc file.
- Complete pre-L1 C03x runtime oracle và existing history/public persistence/lock/recovery/ownership fixtures cùng build current harness.

**Q2 build/package NOT RUN**, không reuse build PASS trước đó cho S1+L1 working tree; Rootfull/rootless/roothide/TrollStore matrix chưa có evidence mới. **Q3 outstanding**, không chạy device hoặc đo IO latency/RSS/soak; reviewer có thể quyết định Q3 không áp dụng kèm lý do nếu chỉ cần file-format qualification, không tự đánh dấu ở đây.

Đề nghị reviewer xem incremental L1 và toàn bộ candidate S1 chưa commit, xác nhận intentional UTF-8 boundary policy, chạy Apple fixture/build đúng candidate và cập nhật gate theo bằng chứng. Rollback L1 chỉ bỏ helper include/aligned decode và wiring/docs riêng, không reset working tree hay làm mất S1. Chưa chuyển L2.

## Apple CI regression follow-up (user log, December 26)

The later user-provided macOS log reached L1 portable PASS and then failed
inside the native history fixture at the assertion that the exact pre-L1
`BeforeUnicode` tail must be empty for a split scalar. The current fallback
had already satisfied the marker, redaction and 262,144-byte read assertions
before that failure. The supplied log does not identify the precise scalar,
cut or checked-out SHA. The original C03x fixture and its frozen hash remain
unchanged.

The revised L1 fixture writes canonical 2/3/4-byte scalars as raw bytes (no
encoder-provided prefix), reads the actual file back, checks the exact fixed
window and continuation count, and prints each scalar/cut/raw byte and
decoded/result state. It keeps both frozen implementations against the
actual unaligned Foundation decoder + frozen formatter on the same bytes
(mutable buffer and file-handle data, respectively), rather than requiring
an unconditional nil from that OS decoder for malformed leading bytes.
Valid unsplit cases still require current/preceding/legacy equality; current
split cases must match the independently aligned text and retain marker,
redaction and exact read cap. Explicit malformed whole/truncated/interior/end
refusals and valid BOM/U+FFFD cases remain distinct.

The existing L1 contract already required strict UTF-8 throughout the aligned
suffix. Because the native pre-L1 decoder assertion demonstrated a dependence
on Foundation behavior, the current fallback now explicitly validates the
aligned byte span before calling NSString. The compact C++ byte grammar
rejects overlong encodings, surrogates, > U+10FFFF, missing/invalid continuations,
invalid leaders and an incomplete final scalar; literal U+FEFF/BOM, U+FFFD,
NUL and other valid scalars are accepted by this validator. It scans at most
the existing 256-KiB in-memory window, with no new IO, allocation, copy or
repair. NSString text conversion, valid formatting, read/line/redaction
caps and evidence error handling are unchanged. This is a preventive
contract hardening; the reported assertion did not demonstrate that current
initWithBytes accepted malformed suffixes.

A new exact single-line reverse layer validates the whole current source and
restores the original L1 hash
`6a6386177accfd1961776c21b9883aeca67ae342de214bf2b5ea10ca574602ab`
before the untouched earlier reversal. All older source/fixture hashes
continue to be checked. Expanded portable tests compare the byte grammar with
an independent code-point oracle over 100k scalar/cut and 100k arbitrary-byte
cases, plus explicit boundary/UTF-8 fault and valid BOM/U+FFFD/NUL cases.

Windows L1 normal and /O2, native macro preprocessing, history checker and
runner synthetic tests passed. No actual macOS Foundation runtime was
available on this host; the revised L1 native fixture and the automatic
post-failure Apple batch remain NOT RUN here. Q2/Q3 are not advanced.

Public GitHub run #458 (HEAD efdbc385) separately showed failed sanity,
skipped diagnostic collection and zero artifacts; this is run metadata, not
proof that the user excerpt came from that exact SHA. The StreamControl
diagnostic step now runs by default after a sanity failure unless the repo
variable PTIOS_APPLE_NATIVE_DIAGNOSTICS is explicitly false; 20-minute
overall budget and 25-minute hard step timeout, with unstarted results
NOT_RUN and nonzero aggregate. See [diagnostic handoff](icli-apple-native-diagnostics.md).

Final full workflow-discovered Windows regression after the L1 and diagnostics source changes: 106/106 checkers passed in one run; `%TEMP%/ptios-l1-byte-validator-auto-diagnostics-local-106.log`. This does not qualify the Apple fixture.
