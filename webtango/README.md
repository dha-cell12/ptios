# WebTango frontend

`index.html` starts the React application through `src/main.tsx`. The active application lives in `src/`; Vite and TypeScript use this source tree.

```sh
npm ci
npm test
npm run build
```

`npm run build` runs TypeScript checking before producing the Vite bundle. `npm run dev` starts the development server. GitHub Actions validates this frontend separately on `main`, `newjs` and `codex/**` pushes that change frontend files, and on pull requests targeting `main` or `newjs`.

## Current implementations

- `services/ios/IosStreamService.ts` owns modal streaming and remote grid streaming. The local grid and IDE use `IosH264Worker.ts` for OffscreenCanvas decoding. Both paths remain active.
- `services/ios/IosStreamTypes.ts` defines shared profile/UI types and profile choices. Fast, RTC, Worker and Eco retain their existing transports and fallbacks.
- `services/ios/IosControlService.ts` owns modal input. `stores/IosDeviceStore.ts` owns its settings types.
- `services/adb/ScrcpyServerBinary.ts` loads the bundled scrcpy v3.1 server.
- `services/adb/ShellText.ts` reads UTF-8 text from an ADB socket with browser APIs and closes the socket on success or failure.

## Legacy consolidation — 23 December 2026

Removed the duplicate `old/` frontend, `main-old.ts`, uninstantiated `IosStreamController` and `IosControlChannel`, unused legacy device-store mutations, endpoint DOM synchronization and duplicate ICE-config helper. Historical versions remain in Git. Removed unused scrcpy v2.7 copies from public assets and the tracked distribution; the active loader continues to use v3.1. StreamControl HTML design prototypes moved to `../docs/design/archive/`.

The cleanup also resolves existing application type/build issues: browser `Buffer` usage, obsolete ADB shell API, a missing controller import, device-label property selection, current Monaco subpath imports, MPEG-TS default export/play return types, typed-array inference and recursive SDK return types. TypeScript checks `src/` and skips dependency declaration checking; scratch scripts and historical sources are outside application scope.

Runtime tests execute the actual TypeScript implementations after transpilation. They cover split UTF-8 reads, error/descriptor cleanup, current Fast/Worker service routes, fragmented ZXH1/ZXH2 frames, ordered timestamps and Fast/RTC/Worker/Eco MPEG-TS fallback. Device sockets, codecs and media players are controlled; physical device/browser qualification is separate.

## Compatibility retained

This frontend cleanup does not retire native socket v0/ZXTP v1, OCR protocols 2/3/4, legacy/native/profiled touch, shell task 13/71, live/frame image APIs, capture diagnostic modes or VPN backends. Their adapters have active clients or platform dependencies. Retiring them requires a separate migration with usage evidence and wire/behavior regression checks; test fixtures and historical baseline modules remain available for those checks.
