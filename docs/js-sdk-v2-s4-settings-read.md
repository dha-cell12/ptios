# SDK v2 S4b: typed read-only settings

`device.settings.read()` is connected to Rootfull and TrollStore native
execution. It accepts no arguments, including explicit `undefined`. The shared
ES5 namespace is frozen and has no setter/write methods. Root retains task-25
authorization and TrollStore retains automation. Required capability denial
fails before user modules; helper remains unsupported with no new RPC/admin route.

The existing S2a `TLinkSettingsRead` getter sampler, pure normalizers and
`TLinkSettingsResult` dictionary formatter are reused directly. No legacy wire
serialization/parsing or settings mutation engine is introduced. Registration
stores callbacks only; capability checks inspect Foundation metadata and existing
authorization without invoking `mainScreen`, brightness or power getters.

`device_settings_v2` has `version:2`, `status:'partial'`, `readOnly:true`,
`atomic:false`, `cache:'none'`, `deviceQualified:false` and monotonic start/end
times. Its runtime object declares only the registered platform/native target;
that identity is not device qualification. Each field retains the S2a
`status`, nullable `value`, `readSupported`, `writeSupported:false`, source,
unit, reliability, `verified:false`, `deviceQualified:false` and `samplesAgree`.

Brightness is sampled twice on the main queue and uses normalized 0..1 units,
not percent. Both values must be finite/in range and agree within the existing
1e-6 tolerance to publish a value. Changing samples report `inconsistent` with
null value. Invalid values/getter failures are `unavailable`; missing selectors
are `unsupported`. Low-power mode also uses a pair of boolean observations and
reports inconsistent changes. Agreement cannot prove the setting stayed unchanged
between reads; no foreground/audio route or scene is inferred.

Absolute volume, rotation lock, auto-brightness and timezone remain unsupported
with null values and false read/write support. The volume-kind/warning metadata
is retained. No setter, screen brightness change, low-power change, volume/route
probe or production mutation authorization is added.

The Device provider reuses immutable endpoint identity, run closure and latched
stop/revoke/clock checks, with a 500ms ceiling matching S2a. It holds the existing
S2a four-slot admission through boxing/serialization, separately from S1 status
admission. A per-call autorelease pool, 8KiB reply limit and inherited native
deadline/cancellation/output limits apply. Stop or replacement after sampling
refuses publication. Synchronous main-queue residence/getters remain cooperative,
not forcibly interruptible. Late calls cannot start another read.

`SettingsRead.tl` is the same native Rich bundle on both platforms. It reads once
and logs the partial value without capture, app/input effects or writes.

Windows validation: SDK contract/Node/source and nineteen C++ executables PASS
with VS 2019 x64. New cases cover stable/inconsistent/invalid/unsupported fields,
independent method support, cross-translation-unit endpoint identity, S2a
contention separate from S1, stop/revoke, 499/500ms boundary, clock regression,
exceptions, replaced endpoints and terminal closure. Node exercises strict
arguments, frozen/closed setters, actual example bytes and required/helper denial
before modules. Existing `check-device-settings-safety.mjs` and
`check-settings-candidate-safety.mjs` portable/source fixtures PASS; the production
write gate remains false and no device action is performed.

Apple fixtures extend the current Root/Troll registration test with a controlled
UIScreen brightness getter/setter counter and actual shared JSCore. Cases cover
no getters at capability discovery, stable/changing/NaN/throwing brightness,
unsupported fields, no setter calls, stop/contention/inherited budgets, required
denial/helper refusal and late callbacks. Those actual Foundation/JSCore tests,
full Apple packages/runners and physical-device qualification are NOT RUN on this
Windows host. S3 completion and remaining S4/S5 work remain outstanding.
