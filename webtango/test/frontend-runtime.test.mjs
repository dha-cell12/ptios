import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
import vm from 'node:vm';
import test from 'node:test';

const require = createRequire(import.meta.url);
const ts = require('typescript');
function loadSource(relative, globals = {}) {
  const url = new URL('../src/' + relative, import.meta.url);
  const source = readFileSync(url, 'utf8');
  const compiled = ts.transpileModule(source, {
    compilerOptions: {target: ts.ScriptTarget.ES2020, module: ts.ModuleKind.CommonJS},
  }).outputText;
  const exports = {};
  vm.runInNewContext(compiled, {exports, TextDecoder, console, ...globals}, {filename: fileURLToPath(url)});
  return exports;
}

const {readAdbShellText} = loadSource('services/adb/ShellText.ts');
test('ADB text reads decode every UTF-8 split and close the socket', async () => {
  const text = 'Tiếng Việt 测试 🖐️\0\r\n';
  const bytes = new TextEncoder().encode(text);
  for (let split = 0; split <= bytes.length; split++) {
    let closes = 0;
    const adb = {async createSocket(command) {
      assert.equal(command, 'shell:fixture');
      return {readable: (async function* () {yield bytes.slice(0, split); yield bytes.slice(split);})(),
        async close() {closes++;}};
    }};
    assert.equal(await readAdbShellText(adb, 'fixture'), text);
    assert.equal(closes, 1);
  }
});

test('ADB read failure preserves the error and closes on every path', async () => {
  const failure = new Error('read failed'); let closes = 0;
  const adb = {async createSocket() {return {
    readable: (async function* () {yield Uint8Array.of(0xe1); throw failure;})(),
    async close() {closes++; throw new Error('close failed');},
  };}};
  await assert.rejects(readAdbShellText(adb, 'fixture'), error => error === failure);
  assert.equal(closes, 1);
  assert.equal(await readAdbShellText({async createSocket() {return {
    readable: (async function* () {})(), async close() {closes++;},
  };}}, 'empty'), '');
  assert.equal(closes, 2);
});

function streamFixture(codecs = true) {
  const sockets = [], decoders = [], players = [], timers = new Map(); let nextTimer = 0;
  const setTimer = callback => {const id = ++nextTimer; timers.set(id, callback); return id;};
  class Socket {
    constructor(url) {this.url = url; this.closes = 0; sockets.push(this);}
    close() {this.closes++; this.onclose?.();}
  }
  class Decoder {
    decodeQueueSize = 0; frames = []; closes = 0;
    constructor(callbacks) {this.callbacks = callbacks; decoders.push(this);}
    configure(config) {this.config = config;}
    decode(chunk) {this.frames.push(chunk);}
    close() {this.closes++;}
  }
  const mpegts = {
    isSupported: () => true,
    createPlayer(source, options) {
      const player = {source, options, destroys: 0, attachMediaElement() {}, load() {},
        play: () => Promise.resolve(), unload() {}, detachMediaElement() {}, destroy() {this.destroys++;}};
      players.push(player); return player;
    },
  };
  const window = {setInterval: setTimer, setTimeout: setTimer};
  if (codecs) Object.assign(window, {VideoDecoder: Decoder, EncodedVideoChunk: class {constructor(init) {Object.assign(this, init);}}});
  const {IosStreamService} = loadSource('services/ios/IosStreamService.ts', {
    require(name) {if (name === 'mpegts.js') return {default: mpegts};
      if (name.includes('TLinkautoWsClient')) return {TLinkautoWsClient: class {close() {}}};
      throw new Error('unexpected dependency: ' + name);},
    window, WebSocket: Socket, MediaStream: class {}, performance: {now: () => 1},
    setTimeout: setTimer, clearInterval: id => timers.delete(id),
  });
  const canvas = () => ({style: {}, width: 100, height: 100, getContext: () => ({clearRect() {}, drawImage() {}})});
  const service = new IosStreamService();
  service.mount({canvas: canvas(), workerCanvas: canvas(), latencyOverlay: {style: {}},
    video: {style: {}, srcObject: null, pause() {}, removeAttribute() {}, load() {}}});
  return {service, sockets, decoders, players};
}

function frame(version, timestamp) {
  const header = version === 2 ? 52 : 20;
  const bytes = new Uint8Array(header + 4), view = new DataView(bytes.buffer);
  bytes.set([0x5a, 0x58, 0x48, version === 2 ? 0x32 : 0x31, 1]);
  view.setBigUint64(version === 2 ? 16 : 8, BigInt(timestamp), false);
  view.setUint32(version === 2 ? 48 : 16, 4, false);
  bytes.set([0, 0, 0, 1], header);
  return bytes;
}

test('one streaming service handles Fast/Worker, ZXH1/ZXH2 and fragmented input', async () => {
  for (const profile of ['fast', 'worker']) {
    const {service, sockets, decoders} = streamFixture();
    const started = service.start('phone /1', 'ws://bridge', 'http://bridge', profile);
    const socket = sockets[0];
    assert.equal(socket.url, `ws://bridge/ios/phone%20%2F1/${profile === 'worker' ? 'h264-worker' : 'h264'}`);
    socket.onopen();
    for (let n = 0; n < 48; n++) {
      const bytes = frame(n % 2 + 1, 10000 + n * 1000);
      const split = n % bytes.length;
      socket.onmessage({data: bytes.slice(0, split).buffer});
      socket.onmessage({data: bytes.slice(split).buffer});
    }
    assert.equal(await started, true);
    assert.equal(decoders[0].frames.length, 48);
    assert.ok(decoders[0].frames.every((value, index, values) => !index || value.timestamp > values[index - 1].timestamp));
    service.unmount();
    assert.equal(socket.closes, 1); assert.equal(decoders[0].closes, 1);
  }
});

test('Fast/RTC/Worker retain MPEG-TS fallback and Eco settings', async () => {
  for (const profile of ['fast', 'rtc', 'worker', 'eco']) {
    const {service, players} = streamFixture(false);
    assert.equal(await service.start('phone', 'ws://bridge', 'http://bridge', profile), true);
    assert.equal(players.length, 1);
    assert.equal(players[0].source.url, `ws://bridge/ios/phone/${profile === 'eco' || profile === 'worker' ? 'stream-eco' : 'stream'}`);
    assert.equal(players[0].options.lazyLoad, profile === 'eco');
    service.unmount(); assert.equal(players[0].destroys, 1);
  }
});
