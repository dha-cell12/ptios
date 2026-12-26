if (typeof device === 'undefined' || !device.runtime || device.runtime.apiVersion !== 2) {
    throw new Error('PTIOS JavaScript SDK v2 is required');
}
require('./lib/workflow').run();
