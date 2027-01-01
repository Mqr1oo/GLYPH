// The ongoing "trip and link" notification and the Bluetooth bond with GLYPH,
// done natively in android/.../GlyphLiveModule.kt. Optional: a build without
// the module (or iOS) gets null and the app works as before.

import { NativeModule, requireOptionalNativeModule } from 'expo';

export type BondState = 'none' | 'bonding' | 'bonded' | 'unknown';

export type LiveState = {
  v: 1;
  link: 'connected' | 'reconnecting' | 'off';
  device?: string | null;
  battery?: number | null;
  charging?: boolean;
  sats?: number | null;
  fix?: boolean;
  rec?: boolean;
  recStartedAt?: number | null;
  distM?: number | null;
  speedKmh?: number | null;
  route?: { name: string; totalM: number; leftM: number; offM: number } | null;
  sos?: boolean;
  lastMsg?: { from: string; text: string; at: number } | null;
  track?: [number, number][];
  pos?: [number, number] | null;
};

type Events = {
  onAction(e: { action: 'stop-rec' | 'stop-sos' | 'disconnect' }): void;
  onBond(e: { address: string; state: BondState; prev: BondState }): void;
};

declare class GlyphLiveNative extends NativeModule<Events> {
  update(state: LiveState): void;
  stop(): void;
  bondState(address: string): BondState;
  createBond(address: string): boolean;
  openBluetoothSettings(): void;
  promotionAllowed(): boolean | null;
}

export const GlyphLive = requireOptionalNativeModule<GlyphLiveNative>('GlyphLive');
