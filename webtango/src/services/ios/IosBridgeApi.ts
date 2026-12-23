import { deriveBridgeBases } from '../bridgeBase';
import type { UnifiedDevice } from '../deviceRegistry';

export async function fetchUnifiedDevices(bridgeWsUrl: string): Promise<UnifiedDevice[]> {
  const { httpBase } = deriveBridgeBases(bridgeWsUrl);
  const resp = await fetch(`${httpBase}/devices`, { cache: 'no-store' });
  if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
  return (await resp.json()) as UnifiedDevice[];
}

export function buildIosStreamUrls(bridgeWsUrl: string, deviceId: string) {
  const { httpBase, wsBase } = deriveBridgeBases(bridgeWsUrl);
  const encoded = encodeURIComponent(deviceId);
  return {
    httpBase,
    wsBase,
    h264: `${wsBase}/ios/${encoded}/h264`,
    h264Worker: `${wsBase}/ios/${encoded}/h264-worker`,
    stream: `${wsBase}/ios/${encoded}/stream`,
    streamEco: `${wsBase}/ios/${encoded}/stream-eco`,
    tlinkauto: `${wsBase}/ios/${encoded}/tlinkauto`,
    rtcOffer: `${httpBase}/ios/${encoded}/rtc/offer`,
    rtcClose: `${httpBase}/ios/${encoded}/rtc/close`,
  };
}
