function check(result) {
    if (result.ok) return 'created';
    if (result.code === 'context_changed' && result.reason === 'destination_exists') return 'destination_exists';
    throw new Error(result.code + ': ' + result.error);
}
var text = check(device.storage.writeText('result.txt','PTIOS SDK v2\n'));
var json = check(device.storage.writeJSON('result.json',{message:'PTIOS SDK v2',mode:'createExclusive'}));
console.log('Storage create-only',text,json);
module.exports={text:text,json:json};
