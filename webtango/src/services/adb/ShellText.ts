import type { Adb } from '@yume-chan/adb';

// Browser-native decoding keeps UTF-8 characters intact across socket chunks.
export async function readAdbShellText(adb: Pick<Adb, 'createSocket'>, command: string): Promise<string> {
  const socket = await adb.createSocket(`shell:${command}`);
  const decoder = new TextDecoder();
  let text = '';
  try {
    for await (const chunk of socket.readable) {
      text += decoder.decode(chunk, { stream: true });
    }
    return text + decoder.decode();
  } finally {
    try { await socket.close(); } catch {}
  }
}
