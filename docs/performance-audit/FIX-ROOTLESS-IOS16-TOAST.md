# Rootless iOS 16.5 toast presentation

Date: 2026-11-25 (Asia/Bangkok). User report: a JavaScript demo completes on rootless iOS 16.5 but its toast is invisible; AutoTouch and other tweaks can display toast on the same device. Installed build identity and a current device log were not supplied. Existing C02c5 work in the workspace is retained.

## Finding

Rootfull, rootless and roothide compile the same `pccontrol/Toast.xm`; there is no rootless-specific toast path or filesystem lookup in that renderer. Production TrollStore uses its separate UI service. The report does not establish the behavior of either untested variant.

The old root renderer creates a bare `UIWindow` without choosing a window scene or supplying a root view controller, uses only status-bar window level, and calculates its point frame from separately initialized cached pixel dimensions. Its hide delay starts on a background worker independently of when the main queue actually creates the window. These are concrete presentation weaknesses; source inspection does not prove which one caused this device's symptom. A completed script or enqueue ACK also does not prove task success or visible rendering.

Apple's [window-scene initializer](https://developer.apple.com/documentation/uikit/uiwindow/init(windowscene:)) associates a window with its display scene. The [root view controller](https://developer.apple.com/documentation/uikit/uiwindow/rootviewcontroller) supplies a content view that tracks window size. [Window levels](https://developer.apple.com/documentation/uikit/uiwindow/windowlevel) determine relative z-order. These API contracts guide the compatibility change; they do not guarantee private SpringBoard composition on every jailbreak.

## Correction

Keep the complete task-22 parser, numeric validation, license gate, accepted-work behavior and existing enqueue ACK. Replace only the root UIKit presenter:

- Choose a foreground active/inactive UIWindowScene on the main display, preferring a visible/key host; reject background and external-display candidates. Use the scene's coordinate-space bounds. When no eligible scene exists, retain a legacy frame-window fallback using UIScreen bounds.
- Install a root view controller with a transparent full-screen view and a rounded, wrapping toast card. Layout uses point coordinates, safe-area insets and a bounded font, and recomputes when the controller lays out. Eliminate the dependency on Screen's cached pixel dimensions.
- Place the window above alert level and visible peers in its scene. Show it without making it key; disable interaction and pass hit testing through.
- Create, replace, hide and detach the window on main. Start a dispatch-after timer only after presentation. A main-owned generation token rejects stale expiry callbacks; timers do not retain obsolete windows or sleeping worker threads.
- Catch presentation exceptions and emit a content-free `com.tlinkauto.toast: presenter=v2` diagnostic. The first successful setup logs OS, scene class or legacy fallback, bounds and level. This is setup evidence, not proof that pixels reached the display.

The UI card can wrap to three lines and clamps oversized content to the safe viewport. This is an intentional visual change; public task replies and input validation remain compatible. Production TrollStore is unchanged. The existing outer task enqueue can still be reordered by concurrent callers; this fix does not introduce a global task ordering contract.

## Verification and device check

The existing native-budget runner still checks the complete frozen JS/RAW/numeric toast path. The task core is byte-identical to HEAD, SHA-256 `5a01dc928104792af97a35c80cc5a96c12070bce6a6bcb49905e7e381e21095d`. Both workflows now reach a child presentation suite through that same runner, with no new package target.

Portable tests exercise 100000 safe-area/point/viewport plans across five positions, replacement/hide/stale-timer ownership, nonfinite/overflow delays and generation wrap. A macOS Foundation/CoreGraphics fixture compiles the actual presenter with controlled UIKit and queues: main-display scene selection, root controller, no cached screen initialization, above-peer non-key passthrough behavior, copied message, queue residence before timer installation, replacement, rotation, legacy fallback, expiry and 128 lifecycles. This cannot reproduce real SpringBoard/WindowServer rendering.

Local native-budget/source/portable, rootless staging/six artifact fixtures, roothide contract, TrollStore toast service contract, five-file assertion preprocessing, JavaScript syntax and whitespace checks pass. New Apple fixture execution and iOS compile/rendering require CI/device verification.

Install the corrected rootless package and respring so SpringBoard reloads the dylib. Run the original demo, then a minimal probe:

```javascript
console.log(JSON.stringify(device.toast("Toast iOS 16.5", {type: 4, duration: 5})));
```

Check visible top/bottom toast, home screen/foreground app, touch passthrough, replacement and hide. If still invisible, collect that returned value and syslog lines containing `com.tlinkauto.toast`; the scene/bounds/level or exception diagnostic distinguishes entry failure from presentation setup. Do not infer a device fix from local policy tests or change license policy to make the probe succeed.
