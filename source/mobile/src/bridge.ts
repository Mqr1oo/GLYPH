// Runs inside the web page before it loads.
//
// The GLYPH web app talks to the device through Web Bluetooth
// (navigator.bluetooth), which no Android or iOS WebView has. This script
// gives it one: the same small part of the API the app uses, where each call
// is a message to the native side, which does the real Bluetooth work with
// react-native-ble-plx. The web app runs unchanged, in the browser or here.
//
// It also exposes window.GlyphNative for what a page cannot do well inside an
// app: notifications, saving files, copying, keeping the screen on.

export const BRIDGE_JS = String.raw`
(function () {
  if (window.GlyphNative) return;
  var RN = window.ReactNativeWebView;
  var seq = 0;
  var pending = {};

  function post(msg) { RN.postMessage(JSON.stringify(msg)); }

  function call(op, args) {
    return new Promise(function (resolve, reject) {
      var id = ++seq;
      pending[id] = { resolve: resolve, reject: reject };
      post({ kind: 'call', id: id, op: op, args: args || {} });
    });
  }

  window.__glyphReply = function (id, ok, value) {
    var p = pending[id];
    if (!p) return;
    delete pending[id];
    if (ok) p.resolve(value);
    else {
      var e = new Error((value && value.message) || String(value));
      e.name = (value && value.name) || 'NetworkError';
      if (value && typeof value.code === 'number') e.code = value.code;
      p.reject(e);
    }
  };

  function b64ToBytes(b64) {
    var bin = atob(b64), out = new Uint8Array(bin.length);
    for (var i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }
  function bytesToB64(v) {
    var u8 = v instanceof Uint8Array ? v
           : v instanceof ArrayBuffer ? new Uint8Array(v)
           : new Uint8Array(v.buffer, v.byteOffset || 0, v.byteLength);
    var bin = '';
    for (var i = 0; i < u8.length; i++) bin += String.fromCharCode(u8[i]);
    return btoa(bin);
  }
  function low(u) { return String(u).toLowerCase(); }

  var devices = {};
  var watching = {};      // "device|service|characteristic" -> characteristic

  function Characteristic(dev, svc, uuid) {
    var t = new EventTarget();
    t.service = { uuid: svc, device: dev };
    t.uuid = uuid;
    t.value = null;
    t.properties = { read: true, write: true, notify: true, writeWithoutResponse: true };
    t.startNotifications = function () {
      watching[dev.id + '|' + svc + '|' + uuid] = t;
      return call('notify', { dev: dev.id, svc: svc, ch: uuid }).then(function () { return t; });
    };
    t.stopNotifications = function () {
      delete watching[dev.id + '|' + svc + '|' + uuid];
      return call('unnotify', { dev: dev.id, svc: svc, ch: uuid }).then(function () { return t; });
    };
    t.writeValueWithResponse = function (v) {
      return call('write', { dev: dev.id, svc: svc, ch: uuid, b64: bytesToB64(v), response: true });
    };
    t.writeValueWithoutResponse = function (v) {
      return call('write', { dev: dev.id, svc: svc, ch: uuid, b64: bytesToB64(v), response: false });
    };
    t.writeValue = t.writeValueWithResponse;
    t.readValue = function () {
      return call('read', { dev: dev.id, svc: svc, ch: uuid }).then(function (b64) {
        t.value = new DataView(b64ToBytes(b64).buffer);
        return t.value;
      });
    };
    return t;
  }

  function Service(dev, uuid) {
    return {
      uuid: uuid, device: dev, isPrimary: true,
      getCharacteristic: function (ch) {
        ch = low(ch);
        return call('characteristic', { dev: dev.id, svc: uuid, ch: ch })
          .then(function () { return Characteristic(dev, uuid, ch); });
      }
    };
  }

  function Device(id, name) {
    var d = new EventTarget();
    d.id = id;
    d.name = name;
    d.gatt = {
      device: d,
      connected: false,
      connect: function () {
        return call('connect', { dev: id }).then(function () { d.gatt.connected = true; return d.gatt; });
      },
      disconnect: function () {
        call('disconnect', { dev: id }).catch(function () {});
      },
      getPrimaryService: function (svc) {
        svc = low(svc);
        return call('service', { dev: id, svc: svc }).then(function () { return Service(d, svc); });
      }
    };
    return d;
  }

  var bluetooth = {
    getAvailability: function () { return call('available', {}); },
    requestDevice: function (opts) {
      return call('request', opts || {}).then(function (r) {
        var d = devices[r.id] || (devices[r.id] = Device(r.id, r.name));
        d.name = r.name;
        return d;
      });
    }
  };
  try { Object.defineProperty(navigator, 'bluetooth', { value: bluetooth, configurable: true }); }
  catch (e) { navigator.bluetooth = bluetooth; }

  // Events pushed from the native side.
  window.__glyphEvent = function (ev) {
    if (ev.type === 'value') {
      var c = watching[ev.key];
      if (!c) return;
      c.value = new DataView(b64ToBytes(ev.b64).buffer);
      c.dispatchEvent(new Event('characteristicvaluechanged'));
    } else if (ev.type === 'disconnected') {
      var d = devices[ev.dev];
      if (!d) return;
      d.gatt.connected = false;
      d.dispatchEvent(new Event('gattserverdisconnected'));
    } else if (ev.type === 'open-tab' && typeof window.switchTab === 'function') {
      window.switchTab(ev.tab);
    } else if (ev.type === 'native-action') {
      // A button on the ongoing notification, or a tap on it (detail.tab).
      window.dispatchEvent(new CustomEvent('glyph-native-action', { detail: ev.detail }));
    } else if (ev.type === 'pairing') {
      // start | bonded | failed | timeout, while Android pairs with GLYPH.
      window.dispatchEvent(new CustomEvent('glyph-pairing', { detail: ev.detail }));
    } else if (ev.type === 'map') {
      // An offline map download: progress, done, error or cancelled.
      window.dispatchEvent(new CustomEvent('glyph-map', { detail: ev.detail }));
    } else if (ev.type === 'flash') {
      // A step of a firmware install over USB.
      window.dispatchEvent(new CustomEvent('glyph-flash', { detail: ev.detail }));
    }
  };

  window.GlyphNative = {
    isApp: true,
    platform: 'android',
    notify: function (title, body, kind, tag, tab) {
      post({ kind: 'notify', title: title, body: body, type: kind, tag: tag, tab: tab || null });
    },
    requestNotify: function () { return call('requestNotify', {}); },
    saveFile: function (name, text, mime) { return call('saveFile', { name: name, text: text, mime: mime }); },
    copy: function (text) { return call('copy', { text: text }); },
    keepAwake: function (on) { post({ kind: 'keepAwake', on: !!on }); },
    linkState: function (on) { post({ kind: 'link', on: !!on }); },
    // What this build can do; an older app has no 'features' at all.
    features: { live: true, pair: true, maps: __GLYPH_MAPS__, usb: __GLYPH_USB__ },
    // Offline maps, served at /map/<id>.pmtiles: 'world' is inside the app,
    // countries are downloaded (progress comes as 'glyph-map' events).
    maps: {
      list: function () { return call('mapList', {}); },
      download: function (id, parts, sha256) { return call('mapDownload', { id: id, parts: parts, sha256: sha256 || null }); },
      cancel: function (id) { return call('mapCancel', { id: id }); },
      remove: function (id) { return call('mapDelete', { id: id }); }
    },
    // Firmware over a USB-C cable, from the copy inside the app.
    usb: {
      devices: function () { return call('usbDevices', {}); },
      flash: function (opts) { return call('usbFlash', { factoryReset: !!(opts && opts.factoryReset) }); },
      cancel: function () { return call('usbCancel', {}); }
    },
    // The ongoing notification: the page's view of the trip, merged natively
    // with what the device itself reports.
    live: function (state) { post({ kind: 'live', state: state }); },
    // 'none' | 'bonding' | 'bonded' | 'unknown' for the connected GLYPH.
    bondState: function () { return call('bondState', {}); },
    openBluetoothSettings: function () { post({ kind: 'btSettings' }); },
    // The Expo push token, or null when push is not set up in this build.
    pushToken: function () { return call('pushToken', {}); }
  };
})();
true;
`;
