var result = device.storage.sha256('fixture.txt');
if (!result.ok) throw new Error(result.code);
var v = result.value;
if (!v || v.schema !== 'storage_sha256_v2' || v.algorithm !== 'sha256' ||
    v.sizeBytes !== '3' || v.sha256 !== 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad' ||
    v.atomic !== false || v.deviceQualified !== false)
    throw new Error('Managed storage digest fixture mismatch');
console.log('Managed fixture digest and exact byte size matched; no contents returned.');
module.exports = v;
