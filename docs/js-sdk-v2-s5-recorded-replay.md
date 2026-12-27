# S5c — Native TrollStore recorder/replay migration

Base a9ae20ee (S5b). This migrates the native recorder's newly produced
artifacts away from generated JavaScript v1. It does not expose a v2
raw-task tunnel, change the frozen SDK operation registry, remove the old JS
runner, or change Root's unrelated RAW player.

## Source finding and replacement

TrollStore previously generated main.js via TLinkRecordingReplaySource,
calling device.readText, device.shouldStop, device.usleep and device.task.
The producer wrote "10%d%02d%05.0f%05.0f" (task10 prefix, then type/index/
coordinates) without the required count digit. TLinkParseTouchPayload
requires count + 13 bytes per touch, so the generated v1 replay could not
correctly dispatch those single-finger frames. Root already emits the counted
canonical byte form using TLinkRecorderEncoder.

New TrollStore recordings instead write the **canonical** counted task10
record shape "101[type][finger:2][x10:5][y10:5]" and integer microsecond
Task18 gaps through the existing shared native encoder. Coordinates retain
the established fixed-point/pixel truncation, delay uses monotonic capture
timestamps and long int-limit splits. No existing RAW file or old generated
script is rewritten. The old count-less TS bytes are not accepted as generic
native RAW; old projects stay on the old runner and can be handled by a
separate explicit recovery if needed. Dropping the v1 runner/aliases is not
authorized by this checkpoint.

The new artifact under the existing managed recording root has one unique
timestamp-UUID .tl folder, a stem-matching .raw, canonical manifest.json
with kind=recording, recordingFormat=ptios_recorded_raw_v1, exact raw/entry,
state=complete, screenWidth/screenHeight, eventCount and rawSHA256; canonical info.plist
has the same raw Entry, empty FrontApp and RecordingStatus=complete. No new
main.js, no apiVersion=2 RAW artifact or v2 raw-task API. Task14/15 continue to
return the existing recording_started/recording_stopped path/event format on
success. Task19/20 and status/history/repeat/interval continue to use the
existing script lifecycle; accepted native recording entry_path is now .raw,
not main.js. Existing Python/TS controller code sends a project path to
Task19 and receives the same success/status fields; no TCP format changed.

## Owned recording artifact

Use a pinned absolute /private/var/mobile/Library/TLinkauto/scripts/recording
scope (known /var alias only), mobile owner/group and existing approved modes.
Fresh directories/files use exclusive creation, reject symlink/hardlink/
foreign owner/world write/path escape and never reuse a same-second project.
Start creates a unique raw file; it does not create playable metadata.
Recording checks generation on every native callback and revokes callbacks
before detaching/unscheduling the old HID client/runloop. Stop retains the
active/stopping status until cleanup/finish; a stale callback can never write
a newer recorder. Flow uses existing event monitor only, not a new permission,
shell or background service. Record limits are 512 KiB, 20,000 events and
60 min total nominal captured delay. Invalid normalized data/index, event
limit, byte limit, incomplete/truncated record or failed write/sync/close
prevents successful completion. Start/stop do not overwrite an existing
recording, and failed artifacts are not silently removed or resumed.

At stop, native writer verifies owned raw identity, synchronizes and closes
it, reads bounded bytes again and validates the complete plan before publishing
the exact metadata files exclusively (plist then manifest). There is no
playable native TS route before both valid metadata files exist. A zero-event
or invalid transition recording reports failure, not an empty successful
replay. A clean recording may end with owned held fingers; replay explicitly
cleans them up. Individual metadata file publication uses exclusive atomic
rename; the whole stop is not a crash-durable directory transaction. If an
interruption leaves partial metadata, the native reader requires both exact
fields/bytes and revalidates the complete RAW plan; inspect status before
assuming a failed/uncertain save is playable. A hostile process with same
UID/root can always race named POSIX operations, not a new device sandbox.

## Native replay only for the new marker

TrollStore Task19 recognizes the explicit new marker and strict fixed recording
project/entry path only. The native reader descriptor-pins the entire managed
chain, requires exact canonical metadata bytes (rejects duplicates, extra keys,
alternate numeric encodings/paths), verifies owner/mode/type/single hardlink,
bounded file lengths, before/after identities and recomputed SHA-256 of the exact RAW bytes (detects independent raw edits even if grammar/count still valid; not a signature against someone rewriting both metadata and raw). It takes a complete immutable
snapshot and parses it before session admission or any touch. This admitted
snapshot is reused across repeats; edits after admission cannot inject new data
into an existing run. No arbitrary RAW file path, old malformed producer
format, API v2 fallback, or JS raw call is added. The existing v1 .js resolver
and Root generic RAW compatibility are unchanged.

The strict parser accepts only canonical delay records and single-touch
DOWN/MOVE/UP records, <=512 KiB, <=20,000 touches, <=60 min delays, exact
metadata event count and supported recorded geometry. It rejects overlong,
embedded NUL, unknown task IDs, truncated/extra records, malformed delays,
out-of-bounds and invalid touch transitions before the first dispatch.
Legacy TS speed rounding to nearest integer microsecond for each delay is
preserved (finite 0<speed<=100 including slow speeds such as 0.5); the fully
scaled rounded total must remain <=60 min and is preflighted before session
publication or any input, including each split and overflow boundary. Relative per-event waits use a monotonic absolute
deadline for that gap, stop-aware 5ms polling; no early wake skips a delay.
Native calls are cooperative, not hard wall-clock guarantees.

The typed replay adapter validates the current script session and run
generation, checks existing script + automation capability/license before
admission and native dispatch, compares actual injector geometry with recorded
dimensions, reserves the full existing process input broker for the exact
owned fingerprint, and calls POCPerformTouchFrame directly. The broker gets a
separate **native recorded** mask for the existing RAW 20 fingers (0..19);
public SDK acquire/JS operations remain 0..9. There is no per-frame IPC,
generic task string/RAW dispatch or new helper lane. Existing native input
contention is rejected, not mixed. On stop/revoke/drift/delivery uncertainty,
only the tracked owner lease gets cleanup UPs for accepted/possibly delivered
fingers, then exact release. An uncertain cleanup quarantines ownership and
reports recorded_replay_outcome_uncertain; no global release and no retry of
an uncertain physical effect. Legacy task10 external wire, Root RAW parser,
Root recorder, existing JS exports and RAW/controller protocols stay intact.
The existing optional touch indicator uses the already observed native geometry
for accepted recording frames, not a new UIKit/capture path. Orientation,
foreground app or physical effect are not claimed as verified.

## Qualification and remaining scope

Portable MSVC test checks actual canonical Root encoder, strict parser,
20-vs-10 finger bounds, exact timing/speed, broker-wide exclusion, stop,
license/context/owner gates, uncertain delivery, owned cleanup/quarantine.
Apple fixture branches exercise native artifact exclusive ownership, strict
metadata and actual POSIX file faults in isolated temp directories, plus actual
TrollStore replay adapter with controlled typed input/identity/geometry/
license callbacks through the existing broker. No fixture dispatches a real
device touch. Historical S0 and prior implementation source evidence is retained
through an exact reviewed S5c inverse; current legacy binding inventory and
Task10 parser stay byte-identical. No old native-JS route retirement authorized.

Windows strict: node scripts/check-js-sdk-runtime.mjs --require-native.
Apple strict: node scripts/check-js-sdk-runtime.mjs --require-apple.
Actual iOS package/device Q2/Q3 remain separate. For authorized lab use compare
a freshly captured native artifact and its replay on intended test surface
using same geometry, task14/15/19/20 responses, stop during delay/held finger,
repeat/speed, artifact tamper refusal, foreign input exclusion and verified
cleanup. No physical device recording or replay performed here. Root native
RAW can read canonical counted bytes but its existing separate route has not
been newly qualified by this work; no cross-runtime RAW parity claim.

## Final local evidence

Final local S5c candidate (Windows, VS 2019 MSVC x64): 110 official diagnostic-manifest checkers plus the diagnostic-runner unit, all 111/111 PASS, exit 0, 372 s. The strict SDK checker (`node scripts/check-js-sdk-runtime.mjs --require-native`) passed its Node/source checks and 33 portable C++ suites, including recorded replay core. The first collection was 110/111; the sole S0/source-order guard failure was repaired by restoring the expected contiguous terminal SDK-bundle reset/state assignment, with the guard preserved. Targeted SDK verification then passed before the immutable implementation candidate was retested in full. Apple Foundation/JavaScriptCore, native POSIX artifact and TrollStore adapter execution, iOS build/package and device qualification were NOT RUN on Windows.
