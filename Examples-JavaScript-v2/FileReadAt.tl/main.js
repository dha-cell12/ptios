var opened = device.storage.open('data.txt','rb');
if (!opened.ok) throw new Error(opened.code);
var file=opened.value, first, last, beyond;
function check(result,offset,next,bytes,base64,eof) {
    if (!result.ok) throw new Error(result.code);
    var v=result.value;
    if (!v || v.schema !== 'file_read_at_base64_v2' || v.offset !== offset || v.nextOffset !== next ||
        v.bytes !== bytes || v.base64 !== base64 || v.eof !== eof)
        throw new Error('Positional read fixture mismatch');
    return v;
}
try {
    var seek=file.seek('set',2);
    if (!seek.ok || seek.value.offset !== '2') throw new Error('Fixture seek failed');
    first=check(file.readAtBase64(1,3),'1','4',3,'YmNk',false);
    last=check(file.readAtBase64(4,4),'4','6',2,'ZWY=',true);
    beyond=check(file.readAtBase64(7,2),'7','7',0,'',true);
    var cursor=file.tell();
    if (!cursor.ok || cursor.value.offset !== '2') throw new Error('Positional read changed cursor');
} finally {
    var closed=file.close();
    if (!closed.ok || !closed.value.closed) throw new Error('Owned file close failed');
}
console.log('Owned positional bytes matched; original cursor preserved.');
module.exports = {first:first,last:last,beyond:beyond};
