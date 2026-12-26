# SDK v2 S3a: shared synchronous predicate/app waits

`device.wait.until(predicate, options?)` is installed from one private ES5
factory in Root native, Root helper and TrollStore. It composes the existing
run stop callback, native steady-clock milliseconds and millisecond sleep.
`Date.now`, legacy preludes, global aliases and per-platform wait engines are
not used. Capability qualification stays `not_run`.

Options are exactly `{timeoutMs, intervalMs}`: defaults 5000/100, timeout
integer 0..300000, interval integer 1..60000. Extra keys, accessors, coercions,
nonfinite/fractional values and extra arguments fail before the predicate.
Timeout zero permits at most one probe and performs no sleep; that probe can
take time. Positive timeout refuses a true result completed at/after its
deadline. The final sleep is clipped to the remaining time, and no subsequent
probe begins at the deadline.

Predicates receive a 1-based attempt number and return a boolean or a typed
`Result<boolean>`. A typed failure is returned immediately without retry.
Programming exceptions propagate unchanged; nonboolean values (including a
Promise, an arbitrary object, or a successful result containing an object)
throw `TypeError`. Error objects are never truthy matches. The wait returns a
small result containing no predicate value or native resource handle:

```js
{ok:true, code:'ok', value:{schema:'wait_v2', kind:'until', matched:true,
  attempts:3, elapsedMs:200, timeoutMs:5000}}
```

Deadline exhaustion returns `ok:false`, `code:'timeout'`, `retryable:false`
and the same value schema with `matched:false`. Stop/revoke/provider failures
keep their own error code and do not become timeout misses. Caller stop is
checked before and after predicates and sleeps. Invalid/regressing/unsafe
clocks and sleep without clock progress fail `backend_unavailable`.

There are at most four nested waits in one run. Nested deadlines are clipped
to the earliest enclosing deadline; a zero-timeout nested probe cannot bypass
an already elapsed parent. A `finally` block releases nesting state after
success, failure or a predicate exception. Every SDK run receives fresh state;
terminal native callbacks refuse late predicates.

`device.wait.app(bundleId, options?)` uses the same engine and the typed local
`app.state` provider. It waits only for a positive `running:true` observation.
`running:null` remains unknown and can be observed again; timeout never proves
an app stopped, is absent or is in foreground. No app launch, kill or input
operation is performed. Root retains task-32 and TrollStore automation. Its
capability is derived from app.state support/authorization; helper remains
unsupported and required preflight fails before modules. Other state/foreground
options are rejected.

Waits are cooperative synchronous compositions, not hard-stop watchdogs.
Native clock/sleep polling now observes inherited native cancellation, deadline
and output failure, and run completion checks those inherited conditions too.
The wait's local deadline is enforced at composition boundaries, not installed
as a new native budget around arbitrary JS. A predicate/native getter already
executing may overrun it; its own existing native deadline still applies. An
uncooperative predicate can block the JS thread. No physical timing, hard-stop
or owned visual-resource cleanup claim is made here.

`Wait.tl` is one auto-execution example for all three identities and performs
two 1ms sleeps before its third predicate matches. `WaitApp.tl` is a native
single-probe example for both platforms; it logs unknown/timeout without
attempting an app effect. Both are tested from the actual on-disk source.

Windows validation: SDK contract/Node/source and all eleven existing native
C++ executables PASS with VS 2019 x64. The new ES5 fixture covers timing,
zero/deadline boundaries, strict arguments, unchanged predicate exceptions,
nonboolean/error results, native failure propagation, stop before/after/during
sleep, unsafe/regressing/frozen clocks, wall-clock isolation, nested deadlines,
depth cleanup and positive/unknown/error app observations. The bootstrap matrix
covers the examples, denial before modules and helper app refusal. Existing
Smart Wait v1 regression passes with its native/legacy sources unchanged.

Apple fixtures are wired to execute the actual shared factory with native
clock/sleep in three JSCore contexts, verify exception identity/nesting cleanup
and inherited budget cancellation/timeout, and exercise wait.app through current
Root/Troll registrations with controlled app-state callbacks. Those Foundation/
JSCore tests, full Apple runner/package builds and physical devices are NOT RUN
on this Windows host. S3 owned Frame/Image/FileHandle objects, capture/vision/
storage and visual waits, plus S2 exit and S4–S5 remain outstanding.
