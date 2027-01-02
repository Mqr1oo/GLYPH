// GLYPH for Android.
//
// The app is the same GLYPH web app the site serves, shown full screen, with
// the parts a phone app needs done natively: Bluetooth (react-native-ble-plx,
// handed to the page as navigator.bluetooth by src/bridge.ts), notifications
// that arrive with the app in the background, saving files, keeping the
// screen on while a route is followed, and an ongoing notification with the
// trip and the link while the app is away (modules/glyph-live). The web app
// itself ships inside the
// app as two asset packs (scripts/pack-web.js) and is served from the phone
// (modules/glyph-web), so the app works without internet from the first
// launch; only map tiles, address search, routes and firmware downloads go
// online. EAS Update replaces the packs like any other asset, so a change to
// the web app reaches phones over the air (expo-updates, checked at launch).

import { StatusBar } from 'expo-status-bar';
import { useCallback, useEffect, useRef, useState } from 'react';
import {
  ActivityIndicator, Alert, AppState, BackHandler, FlatList, Linking, Modal,
  PermissionsAndroid, Platform, Pressable, StyleSheet, Text, View,
} from 'react-native';
import { SafeAreaProvider, SafeAreaView } from 'react-native-safe-area-context';
import { WebView, type WebViewMessageEvent } from 'react-native-webview';
import { BleManager, State, type Device, type Subscription } from 'react-native-ble-plx';
import * as Notifications from 'expo-notifications';
import * as Clipboard from 'expo-clipboard';
import * as Sharing from 'expo-sharing';
import { File, Paths } from 'expo-file-system';
import { activateKeepAwakeAsync, deactivateKeepAwake } from 'expo-keep-awake';
import { BRIDGE_JS } from './src/bridge';
import { Asset } from 'expo-asset';
import Constants from 'expo-constants';
import * as GlyphWeb from './modules/glyph-web';
import { GlyphLive } from './modules/glyph-live';
import { Live } from './src/live';

const APP_PAGE = '/dashboard/glyph.html?app=android';
// The page learns here whether this build has offline maps.
const BRIDGE = BRIDGE_JS.replace('__GLYPH_MAPS__', String(GlyphWeb.hasMaps))
  .replace('__GLYPH_USB__', String(GlyphWeb.hasUsb));
// The web app: the app itself, the library books and the world's towns for
// finding a place offline (large and rarely changed, so an update that does
// not touch them does not download them again).
const WEB_PACKS = [
  require('./web/app.glyphpack'), require('./web/books.glyphpack'), require('./web/places.glyphpack'),
  // The published firmware, for installing it over a USB cable.
  require('./web/firmware.glyphpack'),
];

// Local file:// URIs of the packs: from the APK, or from the last update.
async function webPacks(): Promise<string[]> {
  const assets = await Asset.loadAsync(WEB_PACKS);
  return assets.map(a => {
    if (!a.localUri) throw new Error('The web app pack ' + a.name + ' is missing.');
    return a.localUri;
  });
}
const SCAN_SECONDS = 20;
const MTU = 247;   // the firmware sizes its upload chunks for one write at this MTU
// GLYPH's serial-style service: the phone writes RX, the device notifies TX.
const NUS = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const NUS_RX = '6e400002-b5a3-f393-e0a9-e50e24dcca9e';
const PAIR_WAIT_MS = 90_000;   // time to read the code off GLYPH and type it

const ble = new BleManager();

Notifications.setNotificationHandler({
  handleNotification: async () => ({
    shouldPlaySound: true,
    shouldSetBadge: false,
    shouldShowBanner: true,
    shouldShowList: true,
  }),
});

type Found = { id: string; name: string; rssi: number | null };
type Picker = { prefixes: string[]; resolve: (d: Found) => void; reject: (e: Error) => void };

// Exactly the app's own server: a prefix test would also let in
// http://127.0.0.1:476310 or a look-alike host.
function sameOrigin(url: string, origin: string | null) {
  if (!origin) return false;
  try { return new URL(url).origin === origin; } catch { return false; }
}

function namedError(name: string, message: string) {
  const e = new Error(message);
  e.name = name;
  return e;
}

// A ble-plx error as the page expects a Web Bluetooth one: by name, with the
// library's code alongside. ATT 5 / 15 (and Android's 137, GATT_AUTH_FAIL)
// mean the link is not paired or the pairing is gone.
function pageError(e: any): { name: string; message: string; code?: number } {
  const message = e?.reason || e?.message || String(e);
  if (typeof e?.errorCode !== 'number') return { name: e?.name || 'NetworkError', message };
  const code: number = e.errorCode;
  const att = e.attErrorCode, android = e.androidErrorCode;
  const name = att === 5 || att === 15 || android === 5 || android === 15 || android === 137 ? 'SecurityError'
    : code === 3 ? 'TimeoutError'
    : 'NetworkError';
  return { name, message, code };
}

// GLYPH's advertisement: Espressif's company id (E5 02), "GL", then flags:
// bit 0 pairing required, bit 1 a phone is already paired. null if absent.
function glyphFlags(b64: string | null | undefined): number | null {
  if (!b64) return null;
  let raw = '';
  try { raw = atob(b64); } catch { return null; }
  if (raw.length < 5 || raw.charCodeAt(0) !== 0xE5 || raw.charCodeAt(1) !== 0x02 || raw.slice(2, 4) !== 'GL') return null;
  return raw.charCodeAt(4);
}

async function setUpChannels() {
  if (Platform.OS !== 'android') return;
  await Notifications.setNotificationChannelAsync('messages', {
    name: 'Messages', importance: Notifications.AndroidImportance.HIGH,
    vibrationPattern: [0, 120, 60, 120],
  });
  await Notifications.setNotificationChannelAsync('alerts', {
    name: 'SOS and alerts', importance: Notifications.AndroidImportance.MAX,
    vibrationPattern: [0, 300, 120, 300, 120, 300], bypassDnd: true,
  });
  await Notifications.setNotificationChannelAsync('transfers', {
    name: 'Transfers', importance: Notifications.AndroidImportance.DEFAULT,
  });
  // Announcements sent to every phone (Firebase console campaigns, Expo
  // push): new firmware, news. The default channel for pushed messages.
  await Notifications.setNotificationChannelAsync('news', {
    name: 'GLYPH news', importance: Notifications.AndroidImportance.DEFAULT,
  });
}

// This phone's Expo push token, for messages sent from a server or from
// expo.dev's push tool. Null when the build has no Firebase file (see
// app.config.js) or notifications are off.
async function pushToken(): Promise<string | null> {
  try {
    const projectId = Constants.expoConfig?.extra?.eas?.projectId;
    if (!projectId) return null;
    const perm = await Notifications.getPermissionsAsync();
    if (!perm.granted) return null;
    return (await Notifications.getExpoPushTokenAsync({ projectId })).data;
  } catch {
    return null;
  }
}

async function bluetoothPermissions(): Promise<boolean> {
  if (Platform.OS !== 'android') return true;
  if (Platform.Version >= 31) {
    const r = await PermissionsAndroid.requestMultiple([
      PermissionsAndroid.PERMISSIONS.BLUETOOTH_SCAN,
      PermissionsAndroid.PERMISSIONS.BLUETOOTH_CONNECT,
    ]);
    return Object.values(r).every(v => v === PermissionsAndroid.RESULTS.GRANTED);
  }
  const r = await PermissionsAndroid.request(PermissionsAndroid.PERMISSIONS.ACCESS_FINE_LOCATION);
  return r === PermissionsAndroid.RESULTS.GRANTED;
}

export default function App() {
  const web = useRef<WebView>(null);
  const [origin, setOrigin] = useState<string | null>(null);   // http://127.0.0.1:<port>
  const [serverError, setServerError] = useState<string | null>(null);
  const [pageKey, setPageKey] = useState(0);   // a new key mounts a new WebView
  const canGoBack = useRef(false);
  const [picker, setPicker] = useState<Picker | null>(null);
  const [found, setFound] = useState<Found[]>([]);
  const [scanning, setScanning] = useState(false);
  const [loading, setLoading] = useState(true);
  const monitors = useRef(new Map<string, Subscription>());
  const disconnectSubs = useRef(new Map<string, Subscription>());
  const appState = useRef(AppState.currentState);
  const live = useRef(new Live()).current;
  const linked = useRef<string | null>(null);              // the GLYPH the page is connected to
  const leaving = useRef(false);                           // a disconnect the user asked for
  const seen = useRef(new Map<string, { name: string; flags: number | null }>());
  const pendingTab = useRef<string | null>(null);          // from a notification tap before the page loaded

  // ---------------------------------------------------------------- local server
  // The page's saved data (localStorage, IndexedDB, saved map areas) belongs
  // to its origin, so the server keeps the same port from launch to launch.
  const startServer = useCallback(() => {
    setServerError(null);
    setLoading(true);
    // A pack that will not load falls back to the copy inside the APK.
    webPacks()
      .catch(() => [] as string[])
      .then(packs => GlyphWeb.start(packs).catch(() => GlyphWeb.start([])))
      .then(s => { setOrigin(s.url); setPageKey(k => k + 1); })
      .catch(e => { setLoading(false); setServerError(e?.message || String(e)); });
  }, []);

  useEffect(startServer, [startServer]);

  // ---------------------------------------------------------------- page I/O
  const toPage = useCallback((js: string) => {
    web.current?.injectJavaScript(js + ';true;');
  }, []);

  const reply = useCallback((id: number, ok: boolean, value?: unknown) => {
    toPage(`window.__glyphReply(${id}, ${ok}, ${JSON.stringify(value ?? null)})`);
  }, [toPage]);

  const event = useCallback((ev: object) => {
    toPage(`window.__glyphEvent && window.__glyphEvent(${JSON.stringify(ev)})`);
  }, [toPage]);

  // ---------------------------------------------------------------- notifications
  const notify = useCallback(async (title: string, body: string, type: string, tag?: string, tab?: string | null) => {
    const channelId = type === 'alert' ? 'alerts' : type === 'done' ? 'transfers' : 'messages';
    try {
      await Notifications.scheduleNotificationAsync({
        identifier: tag || undefined,
        content: { title, body, data: { tab: tab || null }, sound: true },
        trigger: Platform.OS === 'android' ? { channelId } : null,
      });
    } catch { /* notifications off: nothing to do */ }
  }, []);

  // A message from the radio while the app is in the background. The page
  // may be paused then, so the native side posts it; the tag is the one the
  // page uses, so the two never show the same message twice.
  const notifyFromLine = useCallback((b64: string) => {
    if (appState.current === 'active') return;
    let line = '';
    try { line = atob(b64).trim(); } catch { return; }
    if (!line || line.startsWith('SYS_') || line.startsWith('[TX') || line.startsWith('[SYS]')) return;
    if (/\bSOS\b/.test(line)) { notify('SOS received', line, 'alert', 'glyph-sos', 'tab-comms'); return; }
    const m = line.match(/^\[[^\]]*\]\s*([^:]{1,24}):\s*(.*)$/);
    notify(m ? m[1] : 'GLYPH', m ? m[2] : line, 'msg', 'glyph-msg', 'tab-comms');
  }, [notify]);

  useEffect(() => {
    setUpChannels();
    const sub = AppState.addEventListener('change', s => { appState.current = s; });
    const tap = Notifications.addNotificationResponseReceivedListener(r => {
      const tab = r.notification.request.content.data?.tab;
      if (typeof tab === 'string') event({ type: 'open-tab', tab });
    });
    return () => { sub.remove(); tap.remove(); };
  }, [event]);

  // ---------------------------------------------------------------- device chooser
  const stopScan = useCallback(() => {
    ble.stopDeviceScan().catch(() => {});
    setScanning(false);
  }, []);

  const startScan = useCallback((prefixes: string[]) => {
    setFound([]);
    setScanning(true);
    const list = new Map<string, Found>();
    ble.startDeviceScan(null, { allowDuplicates: false }, (error, d) => {
      if (error) { setScanning(false); return; }
      if (!d) return;
      const name = d.name || d.localName || '';
      if (!name) return;
      if (prefixes.length && !prefixes.some(p => name.startsWith(p))) return;
      list.set(d.id, { id: d.id, name, rssi: d.rssi });
      seen.current.set(d.id, { name, flags: glyphFlags(d.manufacturerData) });
      setFound(Array.from(list.values()).sort((a, b) => (b.rssi ?? -999) - (a.rssi ?? -999)));
    });
    setTimeout(() => setScanning(s => { if (s) ble.stopDeviceScan().catch(() => {}); return false; }), SCAN_SECONDS * 1000);
  }, []);

  const choose = useCallback((d: Found) => {
    stopScan();
    picker?.resolve(d);
    setPicker(null);
  }, [picker, stopScan]);

  const cancelPicker = useCallback(() => {
    stopScan();
    picker?.reject(namedError('NotFoundError', 'User cancelled the requestDevice() chooser.'));
    setPicker(null);
  }, [picker, stopScan]);

  // A new page (a reload, the privacy page and back, a new WebView) knows
  // nothing of the links the previous one opened, and could not connect
  // again while they stay up, so they end with it.
  const dropLinks = useCallback(() => {
    leaving.current = true;
    disconnectSubs.current.forEach((_, dev) => { ble.cancelDeviceConnection(dev).catch(() => {}); });
    deactivateKeepAwake('glyph').catch(() => {});
    linked.current = null;
    live.off();
  }, [live]);

  // A command to GLYPH from here rather than the page (notification
  // buttons, keeping the link): one line, as the page sends them.
  const writeLine = useCallback((dev: string, text: string) =>
    ble.writeCharacteristicWithResponseForDevice(dev, NUS, NUS_RX, btoa(text + '\n'))
      .then(() => true, () => false), []);

  // Pairing, when GLYPH asks for it and this phone is not paired yet.
  // Started here with createBond(), Android asks for the code in a dialog
  // over the app; left to the first write, it would only post a notification
  // that is easy to miss. The page hears every step ('glyph-pairing').
  const ensureBond = useCallback(async (dev: string) => {
    const native = GlyphLive;
    if (!native) return;
    const flags = seen.current.get(dev)?.flags;
    if (flags == null || !(flags & 1)) return;
    if (native.bondState(dev) === 'bonded') return;
    event({ type: 'pairing', detail: { state: 'start' } });
    const result = await new Promise<'bonded' | 'failed' | 'timeout'>(resolve => {
      let timer: ReturnType<typeof setTimeout> | null = null;
      let poll: ReturnType<typeof setInterval> | null = null;
      let finished = false;
      const sub = native.addListener('onBond', b => {
        if (b.address.toLowerCase() !== dev.toLowerCase()) return;
        if (b.state === 'bonded') done('bonded');
        else if (b.state === 'none' && b.prev === 'bonding') done('failed');
      });
      function done(r: 'bonded' | 'failed' | 'timeout') {
        if (finished) return;
        finished = true;
        if (timer) clearTimeout(timer);
        if (poll) clearInterval(poll);
        sub.remove();
        resolve(r);
      }
      timer = setTimeout(() => done('timeout'), PAIR_WAIT_MS);
      // The bond broadcast comes from the Bluetooth process, and on some
      // phones it never reaches the app: the code was typed, Android paired,
      // and the app waited out the timeout with "Pairing" still on screen.
      // Asking Android every half second does not depend on it.
      let wasBonding = false;
      poll = setInterval(() => {
        const st = native.bondState(dev);
        if (st === 'bonded') done('bonded');
        else if (st === 'bonding') wasBonding = true;
        else if (st === 'none' && wasBonding) done('failed');
      }, 500);
      if (!native.createBond(dev) && native.bondState(dev) !== 'bonding') {
        // Android would not start it now; the first write will.
        done(native.bondState(dev) === 'bonded' ? 'bonded' : 'failed');
      }
    });
    event({ type: 'pairing', detail: { state: result } });
    if (result !== 'bonded') {
      throw namedError('SecurityError', result === 'timeout'
        ? 'Pairing timed out. Type the 6-digit code GLYPH shows when Android asks for it.'
        : 'Pairing did not finish. Check the code on the GLYPH screen and try again.');
    }
  }, [event]);

  // ---------------------------------------------------------------- Bluetooth calls
  const handleCall = useCallback(async (id: number, op: string, a: any) => {
    try {
      switch (op) {
        case 'available':
          return reply(id, true, (await ble.state()) !== State.Unsupported);

        case 'request': {
          if (!(await bluetoothPermissions())) {
            throw namedError('NotAllowedError', 'Bluetooth permission was not given. Allow "Nearby devices" for GLYPH in Android settings.');
          }
          if ((await ble.state()) === State.PoweredOff) {
            throw namedError('NotAllowedError', 'Bluetooth is off. Turn it on and try again.');
          }
          const prefixes: string[] = (a.filters || []).map((f: any) => f.namePrefix || f.name).filter(Boolean);
          const d = await new Promise<Found>((resolve, reject) => {
            setPicker({ prefixes, resolve, reject });
            startScan(prefixes);
          });
          return reply(id, true, { id: d.id, name: d.name });
        }

        case 'connect': {
          // refreshGatt: GLYPH updated over Wi-Fi gains services (the watch's)
          // without telling Android, which kept serving its old list.
          const dev: Device = await ble.connectToDevice(a.dev, { requestMTU: MTU, timeout: 15000, refreshGatt: 'OnConnected' });
          await dev.discoverAllServicesAndCharacteristics();
          disconnectSubs.current.get(a.dev)?.remove();
          disconnectSubs.current.set(a.dev, ble.onDeviceDisconnected(a.dev, () => {
            monitors.current.forEach((s, k) => { if (k.startsWith(a.dev + '|')) { s.remove(); monitors.current.delete(k); } });
            if (linked.current === a.dev) {
              linked.current = null;
              if (leaving.current) live.off(); else live.lost();
            }
            event({ type: 'disconnected', dev: a.dev });
          }));
          try {
            await ensureBond(a.dev);
          } catch (e) {
            await ble.cancelDeviceConnection(a.dev).catch(() => {});
            throw e;
          }
          leaving.current = false;
          linked.current = a.dev;
          live.connected(dev.name || dev.localName || seen.current.get(a.dev)?.name || null);
          return reply(id, true);
        }

        case 'disconnect':
          if (linked.current === a.dev) { leaving.current = true; live.off(); }
          await ble.cancelDeviceConnection(a.dev).catch(() => {});
          return reply(id, true);

        case 'bondState':
          return reply(id, true, linked.current && GlyphLive ? GlyphLive.bondState(linked.current) : 'unknown');

        case 'service': {
          const svcs = await ble.servicesForDevice(a.dev);
          if (!svcs.some(s => s.uuid.toLowerCase() === a.svc)) throw namedError('NotFoundError', 'Service not found on the device.');
          return reply(id, true);
        }

        case 'characteristic': {
          const chs = await ble.characteristicsForDevice(a.dev, a.svc);
          if (!chs.some(c => c.uuid.toLowerCase() === a.ch)) throw namedError('NotFoundError', 'Characteristic not found on the device.');
          return reply(id, true);
        }

        case 'notify': {
          const key = `${a.dev}|${a.svc}|${a.ch}`;
          monitors.current.get(key)?.remove();
          monitors.current.set(key, ble.monitorCharacteristicForDevice(a.dev, a.svc, a.ch, (err, c) => {
            if (err || !c?.value) return;
            event({ type: 'value', key, b64: c.value });
            notifyFromLine(c.value);
            let line = '';
            try { line = atob(c.value).trim(); } catch { return; }
            live.fromLine(line);
            // The app wants its notifications in the background, so GLYPH
            // stays awake while the phone is linked (a browser does not ask).
            if (line.startsWith('SYS_CAPS:') && line.slice(9).split('|').includes('hold') && GlyphLive) {
              writeLine(a.dev, 'CMD_HOLD:1');
            }
          }));
          return reply(id, true);
        }

        case 'unnotify': {
          const key = `${a.dev}|${a.svc}|${a.ch}`;
          monitors.current.get(key)?.remove();
          monitors.current.delete(key);
          return reply(id, true);
        }

        case 'write':
          if (a.response) await ble.writeCharacteristicWithResponseForDevice(a.dev, a.svc, a.ch, a.b64);
          else await ble.writeCharacteristicWithoutResponseForDevice(a.dev, a.svc, a.ch, a.b64);
          return reply(id, true);

        case 'read': {
          const c = await ble.readCharacteristicForDevice(a.dev, a.svc, a.ch);
          return reply(id, true, c.value || '');
        }

        case 'requestNotify': {
          await setUpChannels();
          const cur = await Notifications.getPermissionsAsync();
          const res = cur.granted ? cur : await Notifications.requestPermissionsAsync();
          return reply(id, true, !!res.granted);
        }

        case 'saveFile': {
          const safe = String(a.name || 'glyph.txt').replace(/[^A-Za-z0-9._-]/g, '_');
          const f = new File(Paths.cache, safe);
          if (f.exists) f.delete();
          f.create();
          f.write(String(a.text ?? ''));
          if (await Sharing.isAvailableAsync()) {
            await Sharing.shareAsync(f.uri, { mimeType: a.mime || 'text/plain', dialogTitle: safe });
          }
          return reply(id, true);
        }

        case 'copy':
          await Clipboard.setStringAsync(String(a.text ?? ''));
          return reply(id, true);

        case 'pushToken':
          return reply(id, true, await pushToken());

        // Offline maps (modules/glyph-web): progress comes as 'map' events.
        case 'mapList':
          return reply(id, true, GlyphWeb.native?.mapList() ?? []);
        case 'mapDownload':
          GlyphWeb.native?.mapDownload(String(a.id), a.parts, a.sha256 ?? null);
          return reply(id, true);
        case 'mapCancel':
          GlyphWeb.native?.mapCancel(String(a.id));
          return reply(id, true);
        case 'mapDelete':
          GlyphWeb.native?.mapDelete(String(a.id));
          return reply(id, true);

        // Firmware over a USB-C cable: progress comes as 'flash' events.
        case 'usbDevices':
          return reply(id, true, GlyphWeb.native?.usbDevices() ?? []);
        case 'usbFlash':
          if (!GlyphWeb.native) throw namedError('NotSupportedError', 'This build cannot install over USB.');
          await GlyphWeb.native.usbFlash(!!a.factoryReset);
          return reply(id, true);
        case 'usbCancel':
          GlyphWeb.native?.usbCancel();
          return reply(id, true);

        default:
          throw namedError('NotSupportedError', 'Unknown call ' + op);
      }
    } catch (e: any) {
      reply(id, false, pageError(e));
    }
  }, [reply, event, startScan, notifyFromLine, ensureBond, writeLine, live]);

  const onMessage = useCallback((e: WebViewMessageEvent) => {
    // Only the GLYPH page may drive Bluetooth.
    if (!sameOrigin(e.nativeEvent.url, origin)) return;
    let msg: any;
    try { msg = JSON.parse(e.nativeEvent.data); } catch { return; }
    if (msg.kind === 'call') handleCall(msg.id, msg.op, msg.args || {});
    else if (msg.kind === 'notify') notify(msg.title, msg.body, msg.type, msg.tag, msg.tab);
    else if (msg.kind === 'keepAwake') {
      if (msg.on) activateKeepAwakeAsync('glyph').catch(() => {});
      else deactivateKeepAwake('glyph').catch(() => {});
    }
    else if (msg.kind === 'live') live.fromPage(msg.state);
    else if (msg.kind === 'btSettings') GlyphLive?.openBluetoothSettings();
  }, [handleCall, notify, origin, live]);

  // ---------------------------------------------------------------- ongoing notification
  // Its buttons. Stopping a recording or an SOS is done from here, since the
  // page may be paused in the background; the page is told so it can catch up.
  // Disconnect is the page's to do: it knows not to reconnect.
  useEffect(() => {
    if (!GlyphLive) return;
    const sub = GlyphLive.addListener('onAction', async ({ action }) => {
      const dev = linked.current;
      if (action === 'stop-rec') {
        if (dev && live.state.rec) await writeLine(dev, 'AB@');
        event({ type: 'native-action', detail: { action, handled: true } });
      } else if (action === 'stop-sos') {
        if (dev) await writeLine(dev, 'CMD_SOS_STOP');
        event({ type: 'native-action', detail: { action, handled: true } });
      } else if (action === 'disconnect') {
        live.off();
        event({ type: 'native-action', detail: { action, handled: false } });
      }
    });
    return () => sub.remove();
  }, [event, live, writeLine]);

  // A tap on it opens glyph://open?tab=... : the page goes to that tab.
  useEffect(() => {
    const tabOf = (url: string | null) => url?.match(/^glyph:\/\/open\?tab=([\w-]+)/)?.[1] ?? null;
    // Opened by the tap: the page is still loading and takes it when ready.
    Linking.getInitialURL().then(url => { pendingTab.current = tabOf(url); }).catch(() => {});
    // Already open: straight to the page.
    const sub = Linking.addEventListener('url', e => {
      const tab = tabOf(e.url);
      if (tab) event({ type: 'native-action', detail: { action: 'open', tab, handled: false } });
    });
    return () => sub.remove();
  }, [event]);

  // The app going away ends the notification with it.
  useEffect(() => () => live.off(), [live]);

  // Offline map downloads run natively, also while the page reloads.
  useEffect(() => {
    if (!GlyphWeb.hasMaps || !GlyphWeb.native) return;
    const sub = GlyphWeb.native.addListener('onMap', detail => event({ type: 'map', detail }));
    const flash = GlyphWeb.native.addListener('onFlash', detail => event({ type: 'flash', detail }));
    return () => { sub.remove(); flash.remove(); };
  }, [event]);

  // Back closes the device chooser, then a page opened from the app (the
  // privacy policy), then leaves the app.
  useEffect(() => {
    const sub = BackHandler.addEventListener('hardwareBackPress', () => {
      if (picker) { cancelPicker(); return true; }
      if (canGoBack.current) { web.current?.goBack(); return true; }
      return false;
    });
    return () => sub.remove();
  }, [picker, cancelPicker]);

  // ---------------------------------------------------------------- view
  return (
    <SafeAreaProvider>
      <SafeAreaView style={styles.root} edges={['top', 'bottom']}>
        <StatusBar style="light" />
        {serverError ? (
          <View style={styles.center}>
            <Text style={styles.title}>GLYPH could not start</Text>
            <Text style={styles.body}>
              The app could not open its own pages on this phone. Try again, or restart the phone if it keeps happening.
            </Text>
            <Text style={styles.detail}>{serverError}</Text>
            <Pressable style={styles.button} onPress={startServer}>
              <Text style={styles.buttonText}>Try again</Text>
            </Pressable>
          </View>
        ) : origin ? (
          <WebView
            key={pageKey}
            ref={web}
            style={styles.web}
            source={{ uri: origin + APP_PAGE }}
            injectedJavaScriptBeforeContentLoaded={BRIDGE}
            onMessage={onMessage}
            javaScriptEnabled
            domStorageEnabled
            cacheEnabled
            allowFileAccess={false}
            setSupportMultipleWindows={false}
            mediaPlaybackRequiresUserAction
            overScrollMode="never"
            bounces={false}
            pullToRefreshEnabled={false}
            textZoom={100}
            // chrome://inspect works in development builds, and in a release
            // built with EXPO_PUBLIC_WEBVIEW_DEBUG=1 for testing.
            webviewDebuggingEnabled={__DEV__ || process.env.EXPO_PUBLIC_WEBVIEW_DEBUG === '1'}
            // Every navigation is decided below, not by the library's list.
            originWhitelist={['*']}
            onShouldStartLoadWithRequest={req => {
              // The app's own pages stay inside; anything else (the site,
              // GitHub, the flasher page) opens in the browser.
              // This local page uses the browser's one-shot location permission.
              // It receives no BLE bridge, messages or device position.
              if (origin && req.url === origin + '/dashboard/phone-gps.html') {
                Linking.openURL(req.url).catch(() => {
                  Alert.alert('Phone GPS', 'No browser available.');
                });
                return false;
              }
              if (sameOrigin(req.url, origin) || req.url.startsWith('about:') || req.url.startsWith('blob:')) return true;
              Linking.openURL(req.url).catch(() => {});
              return false;
            }}
            onNavigationStateChange={nav => { canGoBack.current = nav.canGoBack; }}
            onLoadStart={dropLinks}
            onLoadEnd={() => {
              setLoading(false);
              const tab = pendingTab.current;
              pendingTab.current = null;
              if (tab) event({ type: 'native-action', detail: { action: 'open', tab, handled: false } });
            }}
            // The server runs on this phone, so a page that does not load
            // means it stopped; Try again starts it again.
            onError={() => { setLoading(false); setServerError('The page did not load.'); }}
            // Android ended the page's renderer (low memory, or a crash). That
            // WebView cannot be used again, so a new one replaces it.
            onRenderProcessGone={() => { setLoading(true); setPageKey(k => k + 1); }}
          />
        ) : null}
        {loading && !serverError ? (
          <View style={styles.loading} pointerEvents="none">
            <ActivityIndicator color="#0A84FF" />
          </View>
        ) : null}

        <Modal visible={!!picker} transparent animationType="slide" onRequestClose={cancelPicker}>
          <View style={styles.sheetBg}>
            <View style={styles.sheet}>
              <View style={styles.grip} />
              <Text style={styles.sheetTitle}>Choose your GLYPH</Text>
              <Text style={styles.sheetSub}>
                {scanning ? 'Looking for devices nearby…' : found.length ? 'Tap one to connect.' : 'Nothing found. Is GLYPH on and close by?'}
              </Text>
              <FlatList
                style={styles.list}
                data={found}
                keyExtractor={d => d.id}
                renderItem={({ item }) => (
                  <Pressable style={({ pressed }) => [styles.row, pressed && styles.rowPressed]} onPress={() => choose(item)}>
                    <Text style={styles.rowName}>{item.name}</Text>
                    <Text style={styles.rowSub}>{item.rssi != null ? `${item.rssi} dBm` : ''}</Text>
                  </Pressable>
                )}
              />
              <View style={styles.sheetActions}>
                {!scanning ? (
                  <Pressable style={styles.secondary} onPress={() => picker && startScan(picker.prefixes)}>
                    <Text style={styles.secondaryText}>Search again</Text>
                  </Pressable>
                ) : <ActivityIndicator color="#0A84FF" style={{ marginRight: 12 }} />}
                <Pressable style={styles.secondary} onPress={cancelPicker}>
                  <Text style={styles.secondaryText}>Cancel</Text>
                </Pressable>
              </View>
            </View>
          </View>
        </Modal>
      </SafeAreaView>
    </SafeAreaProvider>
  );
}

const styles = StyleSheet.create({
  root: { flex: 1, backgroundColor: '#000' },
  web: { flex: 1, backgroundColor: '#000' },
  loading: { ...StyleSheet.absoluteFill, alignItems: 'center', justifyContent: 'center' },
  center: { flex: 1, alignItems: 'center', justifyContent: 'center', padding: 32 },
  title: { color: '#fff', fontSize: 22, fontWeight: '700', textAlign: 'center', marginBottom: 10 },
  body: { color: 'rgba(235,235,245,0.62)', fontSize: 16, textAlign: 'center', lineHeight: 22, marginBottom: 12 },
  detail: { color: 'rgba(235,235,245,0.38)', fontSize: 13, textAlign: 'center', marginBottom: 24 },
  button: { backgroundColor: '#0A84FF', borderRadius: 999, paddingHorizontal: 28, paddingVertical: 13 },
  buttonText: { color: '#fff', fontSize: 17, fontWeight: '600' },
  sheetBg: { flex: 1, justifyContent: 'flex-end', backgroundColor: 'rgba(0,0,0,0.5)' },
  sheet: { backgroundColor: '#1C1C1E', borderTopLeftRadius: 28, borderTopRightRadius: 28, padding: 18, paddingBottom: 28, maxHeight: '70%' },
  grip: { alignSelf: 'center', width: 36, height: 5, borderRadius: 3, backgroundColor: '#3A3A3C', marginBottom: 14 },
  sheetTitle: { color: '#fff', fontSize: 22, fontWeight: '700' },
  sheetSub: { color: 'rgba(235,235,245,0.62)', fontSize: 15, marginTop: 4, marginBottom: 12 },
  list: { flexGrow: 0, borderRadius: 14, backgroundColor: '#2C2C2E' },
  row: { paddingHorizontal: 16, paddingVertical: 14, flexDirection: 'row', justifyContent: 'space-between', borderBottomWidth: StyleSheet.hairlineWidth, borderBottomColor: 'rgba(84,84,88,0.55)' },
  rowPressed: { backgroundColor: '#3A3A3C' },
  rowName: { color: '#fff', fontSize: 17 },
  rowSub: { color: 'rgba(235,235,245,0.62)', fontSize: 15 },
  sheetActions: { flexDirection: 'row', justifyContent: 'flex-end', alignItems: 'center', marginTop: 16, gap: 10 },
  secondary: { backgroundColor: 'rgba(118,118,128,0.24)', borderRadius: 999, paddingHorizontal: 18, paddingVertical: 10 },
  secondaryText: { color: '#0A84FF', fontSize: 16, fontWeight: '600' },
});
