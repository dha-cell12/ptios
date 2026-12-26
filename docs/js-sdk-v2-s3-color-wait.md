# SDK v2 S3h: owned-frame color waits

`device.wait.color(scanOptions, timing?)` composes the S3e capture and S3g
`FrameHandle.findColor` providers in the shared ES5 wait factory. Rootfull and
TrollStore native execution use the same code. Helper remains unsupported.
No native pixel engine, raw route, image conversion or helper RPC is added.

`scanOptions` has exactly the existing `findColor` contract: explicit integer
`region:{x,y,width,height,space?:'frame-pixels'}`, RGB `color:{red,green,blue}`,
integer `tolerance` 0..255 (default 0) and `step` 1..1024 (default 1). Timing is
the existing `{timeoutMs:5000,intervalMs:100}` contract, with timeout 0..300000
and interval 1..60000. Both arguments are prepared before any capture; unknown
keys, getters, wrong coordinate space, coercions and extra arguments fail.
Actual ROI containment is checked against the newly captured frame.

Each admitted observation captures at most one fresh native-format frame with
TTL 5000ms, calls `findColor` once and attempts owner-scoped `close()` before
sleeping or beginning another observation. A positive wait deadline and caller
stop are rechecked after capture; an expired/stopped observation closes its
frame without starting the scan. A successful miss can advance to a new
observation after the clipped sleep. Capture/query/cleanup errors terminate the
wait immediately without recapture. Cleanup failure after a successful query
is an error, not a miss. If query and cleanup both fail, the original query
failure/exception is preserved; the native run owner still tracks unretired
leases for terminal cleanup. No global release occurs.

Success is the existing wait result with `value.kind:'color'`, `matched:true`,
attempts, elapsed monotonic milliseconds and configured timeout. Completed
misses exhaust as `code:'timeout'`, with `matched:false`. Timeout zero performs
at most one probe. No FrameHandle, token, pixel buffer or matched point escapes
the observation; this does not provide a fresh frame or verified touch target.
Native capture/getters remain non-interruptible; wait deadlines are cooperative
composition boundaries, not a new hard-stop watchdog or native budget scope.

The manifest must explicitly declare all three capabilities, in required or
optional lists: `wait.color`, `screen.capture`, `frame.findColor`. Declaring only
the composition never grants its underlying operations. Required wait preflight
checks these declarations, native capture/scan authorization and the actual
run-bound driver callbacks before modules. Runtime snapshots mark an unbound
optional wait unavailable. Existing script/automation/task-69 gates and owner,
TTL, live native store identity, 3s scan budget and compute gates remain intact.
Capability qualification remains `not_run`.

`WaitColor.tl` is one native example for both platforms. It defaults to preview
without capturing. After choosing an appropriate frame ROI/RGB, enabling its
scenario performs the bounded wait; it never sends touch/app effects. The Node
bootstrap gate executes its actual preview and enabled bytes on both identities.

Windows validation: SDK contract/Node/source and all sixteen existing C++
executables PASS with VS 2019 x64. The new ES5 fixture verifies per-observation
capture/query/close order, no live frame before sleep/recapture, match/miss,
clipped timeout, no scan after capture consumed the wait deadline, stop at
capture/query/close, typed error refusal, cleanup failure and original exception
identity. Bootstrap fixtures cover manifest dependencies, denial before modules,
helper refusal and late calls. Existing Smart Wait v1, modern image/color and
TrollStore frame lifecycle/transaction portable regressions also PASS. The new
composition adds no native C++ engine; those sixteen fixtures cover its retained
native dependencies, not actual iOS execution.

The Apple frame fixture now exercises actual shared JSCore waits with the current
Root registration and controlled capture/scan callbacks, plus a controlled
TrollStore driver across three observations. Native lease maps must be empty
before the next capture and after completion/error. It covers missing manifest
dependencies, license denial, helper refusal, typed expiry and late callbacks.
These Foundation/JSCore tests, full runner/package builds and physical devices
are NOT RUN locally on Windows. S3 multi-color/image/remaining vision, writable
storage decisions, S2 exit and S4–S5 remain open.
