# SDK v2 S2j: read-only battery observation

`device.system.battery()` is connected to native Rootfull and TrollStore
execution. It accepts no arguments, including explicit `undefined`, and uses
one typed callback. Root retains the task-25 license gate; TrollStore retains
automation. Helper execution has no battery provider and a required capability
fails before user modules. No helper RPC, raw task or admin route is introduced.

The process-local endpoint registers callbacks without querying UIKit or
licenses at load time. Capability discovery checks UIDevice class/selector
metadata and the existing license gate without constructing a device or reading
battery properties. Every query rechecks caller stop, license, endpoint identity
and per-run closure before and after reading and before publication.

The observer uses Foundation/dynamic UIDevice selectors without an additional
UIKit link dependency. It reads on the main queue, never calls the monitoring
setter and never enables monitoring. When monitoring is disabled it skips both
numeric getters. When it becomes disabled during the read, both collected values
are discarded. Observation is non-atomic and uncached, even when values are known.

The `battery_v2` value reports `monitoringEnabled`, nullable `levelPercent` in
0..100, nullable `charging`, field statuses and `batteryState`. Disabled
monitoring, level -1 and state 0 are explicit unknowns. Invalid/nonfinite levels
and invalid states produce field status `unavailable` with null values; they
never become zero percent or an unplugged observation. Charging and full both
map to `charging:true`. The pure normalization functions and four-slot admission
are shared with existing S1 system status; the SDK holds admission through
boxing and output serialization. Old S1 producers and responses are unchanged.

The operation has a two-second cooperative ceiling (also bounded by the
registry deadline and any inherited native deadline) and a 2KiB serialized
reply bound, additionally subject to the caller's output budget. Time waiting
for the main queue consumes the same budget; expired queued work skips getters.
Synchronous queue residence and UIKit getters cannot be forcibly interrupted.
Exceptions inside the delivered block are translated to `backend_unavailable`;
no exception is deliberately unwound across a dispatch queue. No automatic retry
occurs. Run termination closes the provider and late callbacks cannot read again.

`Battery.tl` is the same native bundle for both platforms. It reads once and
logs explicit unknowns without changing monitoring or performing input/app effects.

Windows validation: SDK contract/Node/source checks and all ten native C++
executables PASS with VS 2019 x64. Battery cases cover cross-translation-unit
endpoint identity, platform/helper isolation, units, unknown/invalid fields,
shared admission contention, latched revoke/stop, deadline/clock regression,
exceptions, endpoint replacement and terminal closure. Existing A2 portable/
TestHost and S1 system-status portable/companion regressions also PASS.

The Apple gate adds a Foundation/JSCore fixture using the current Root/Troll
registration blocks and a read-only UIDevice double with getter/setter counters.
It covers disabled/changed monitoring, nullable values, bad arguments, exceptions,
license denial before modules, inherited deadline/output limits, stopped delivery,
helper refusal and late callbacks. This fixture, Apple runner/package builds and
physical iOS observations are NOT RUN on this Windows host. `deviceQualified`
remains false and capability qualification remains `not_run`.

S2 screen size/frontmost and the remaining provider decisions, S3 resources/
storage, S4 Rich coverage and S5 migration/packaging are still outstanding.
