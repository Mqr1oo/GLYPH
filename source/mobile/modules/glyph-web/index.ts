// The web app, served on 127.0.0.1 by android/.../GlyphWebServer.kt: from
// the packs App.tsx passes (scripts/pack-web.js; they arrive with builds
// and with EAS Updates), or from the copy in the APK
// (plugins/withGlyphWeb.js). The same server serves the offline maps
// (android/.../GlyphMaps.kt) under /map/.

import { NativeModule, requireOptionalNativeModule } from 'expo';

export type WebServer = { url: string; port: number };

/** A downloaded map, or one whose download stopped part way. */
export type MapFile = { id: string; bytes: number; partial: boolean; running?: boolean };
export type MapPart = { url: string; bytes: number };
export type MapEvent =
  | { id: string; state: 'progress'; received: number; total: number }
  | { id: string; state: 'done'; bytes: number }
  | { id: string; state: 'error' | 'cancelled'; code: string; message: string; received: number; total: number };

/** A step of a firmware install over USB (GlyphFlash.kt). */
export type FlashEvent = {
  stage: 'permission' | 'connect' | 'write' | 'verify' | 'restart' | 'done';
  written?: number;
  total?: number;
};
export type UsbDevice = { name: string; vendorId: number; productId: number };

type Events = { onMap(e: MapEvent): void; onFlash(e: FlashEvent): void };

declare class GlyphWebNative extends NativeModule<Events> {
  start(packs: string[]): Promise<WebServer>;
  mapList(): MapFile[];
  mapDownload(id: string, parts: MapPart[], sha256: string | null): void;
  mapCancel(id: string): void;
  mapDelete(id: string): void;
  usbDevices(): UsbDevice[];
  usbFlash(factoryReset: boolean): Promise<void>;
  usbCancel(): void;
}

export const native = requireOptionalNativeModule<GlyphWebNative>('GlyphWeb');

/**
 * Starts the local server (once; later calls resolve with the same one and
 * switch it to these packs). `packs` are file:// URIs; empty serves the APK
 * copy. `url` is the page origin, e.g. http://127.0.0.1:47631.
 */
export function start(packs: string[] = []): Promise<WebServer> {
  if (!native) return Promise.reject(new Error('This build of the app does not include the GLYPH web app.'));
  return native.start(packs);
}

/** Whether this build has offline maps (an older one has no mapList). */
export const hasMaps = !!native && typeof native.mapList === 'function';

/** Whether this build can install firmware over USB. */
export const hasUsb = !!native && typeof native.usbFlash === 'function';
