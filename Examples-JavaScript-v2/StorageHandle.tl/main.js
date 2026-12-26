var opened = device.storage.open('data.txt', 'r');
if (!opened.ok) throw new Error(opened.code);
var file = opened.value;
try {
    var first = file.readLine();
    if (!first.ok) throw new Error(first.code);
    var reset = file.seek('set', 0);
    if (!reset.ok) throw new Error(reset.code);
    var bytes = file.readBase64(3);
    if (!bytes.ok) throw new Error(bytes.code);
    module.exports = {first: first.value.text, base64: bytes.value.base64};
} finally {
    file.close();
}
