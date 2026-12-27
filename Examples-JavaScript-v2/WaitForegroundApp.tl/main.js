// One direct foreground observation. This never opens or switches apps.
module.exports = device.wait.app('com.apple.Preferences', {state:'foreground',timeoutMs:0});
