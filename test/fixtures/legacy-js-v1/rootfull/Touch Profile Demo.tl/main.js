// This demo touches the current screen. Run it on a suitable test UI.
var screen = device.getScreenSize();
if (!screen.ok || !(screen.width > 0) || !(screen.height > 0)) {
    throw new Error("screen size unavailable");
}

device.setTouchProfile({preset: "natural-light", seed: 12345, debug: true});
try {
    var tap = device.tap(screen.width * 0.5, screen.height * 0.5);
    console.log("profile tap", tap, device.getTouchProfile());
    if (!tap.ok) throw new Error("profile tap failed");

    var swipe = device.swipe(screen.width * 0.5, screen.height * 0.7,
                             screen.width * 0.5, screen.height * 0.4, 400);
    console.log("profile swipe", swipe, device.getTouchProfile());
    if (!swipe.ok) throw new Error("profile swipe failed");
} finally {
    device.setTouchProfile("exact");
}
