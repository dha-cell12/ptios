import type { Adb } from '@yume-chan/adb';

// Connection handles shared by React device panels and file operations.

const adbInstances = new Map<string, Adb>();

export function registerAdbConnection(serial: string, adb: Adb) {
  adbInstances.set(serial, adb);
}

export function unregisterAdbConnection(serial: string) {
  adbInstances.delete(serial);
}

export function getAdbConnection(serial: string): Adb | undefined {
  return adbInstances.get(serial);
}
