/* XTEINK-Tag core logic — pure functions, no DOM. Works in browser and Node.
 * Everything here runs locally: photos and private keys never leave the device. */
(function (global) {
  'use strict';

  var PANEL_W = 528, PANEL_H = 792;
  var FRAME_BYTES = PANEL_W * PANEL_H / 8; // 52272, 1 bit per pixel, MSB first, 1 = white

  /* ---------- P-224 (secp224r1) key generation with BigInt ----------
   * OpenHaystack / Apple offline finding uses P-224 public keys (28 bytes X coordinate). */
  var P224 = {
    p:  (1n << 224n) - (1n << 96n) + 1n,
    a:  null, // p - 3, filled below
    b:  BigInt('0xb4050a850c04b3abf54132565044b0b7d7bfd8ba270b39432355ffb4'),
    gx: BigInt('0xb70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21'),
    gy: BigInt('0xbd376388b5f723fb4c22dfe6cd4375a05a07476444d5819985007e34'),
    n:  BigInt('0xffffffffffffffffffffffffffff16a2e0b8f03e13dd29455c5c2a3d')
  };
  P224.a = P224.p - 3n;

  function mod(x, m) { var r = x % m; return r < 0n ? r + m : r; }
  function modInv(x, m) {
    var a = mod(x, m), b = m, u = 1n, v = 0n;
    while (a !== 0n) {
      var q = b / a;
      var t = b - q * a; b = a; a = t;
      t = v - q * u; v = u; u = t;
    }
    return mod(v, m);
  }
  function pointAdd(P, Q) {
    if (!P) return Q;
    if (!Q) return P;
    var p = P224.p, lam;
    if (P.x === Q.x) {
      if (mod(P.y + Q.y, p) === 0n) return null; // P + (-P)
      lam = mod(3n * P.x * P.x + P224.a, p) * modInv(2n * P.y, p) % p;
    } else {
      lam = mod(Q.y - P.y, p) * modInv(Q.x - P.x, p) % p;
    }
    var x = mod(lam * lam - P.x - Q.x, p);
    var y = mod(lam * (P.x - x) - P.y, p);
    return { x: x, y: y };
  }
  function pointMul(k, P) {
    var R = null, Q = P;
    while (k > 0n) {
      if (k & 1n) R = pointAdd(R, Q);
      Q = pointAdd(Q, Q);
      k >>= 1n;
    }
    return R;
  }
  function bigIntToBytes(x, len) {
    var out = new Uint8Array(len);
    for (var i = len - 1; i >= 0; i--) { out[i] = Number(x & 0xffn); x >>= 8n; }
    return out;
  }
  function bytesToHex(bytes) {
    return Array.from(bytes, function (b) { return b.toString(16).padStart(2, '0'); }).join('');
  }
  function hexToBytes(hex) {
    var out = new Uint8Array(hex.length / 2);
    for (var i = 0; i < out.length; i++) out[i] = parseInt(hex.substr(i * 2, 2), 16);
    return out;
  }
  function bytesToBase64(bytes) {
    var s = '';
    bytes.forEach(function (b) { s += String.fromCharCode(b); });
    return (typeof btoa !== 'undefined') ? btoa(s) : Buffer.from(bytes).toString('base64');
  }
  /* Derive the 28-byte public key (X coordinate) from a private key BigInt. */
  function p224PublicFromPrivate(priv) {
    var pub = pointMul(priv, { x: P224.gx, y: P224.gy });
    return { x: bigIntToBytes(pub.x, 28), y: bigIntToBytes(pub.y, 28), point: pub };
  }
  /* Generate one keypair. randomBytes(n) must return a Uint8Array of n secure random bytes. */
  function p224GenerateKeypair(randomBytes) {
    var priv, tries = 0;
    do {
      if (++tries > 100) throw new Error('random source produced invalid private keys repeatedly');
      var raw = randomBytes(28);
      priv = 0n;
      raw.forEach(function (b) { priv = (priv << 8n) | BigInt(b); });
    } while (priv === 0n || priv >= P224.n);
    var pub = p224PublicFromPrivate(priv);
    return {
      privateHex: bytesToHex(bigIntToBytes(priv, 28)),
      publicHex: bytesToHex(pub.x),          // 28 bytes, this is what the tag broadcasts
      publicYHex: bytesToHex(pub.y),
      publicBase64: bytesToBase64(pub.x)
    };
  }
  /* Verify a point is on the curve (used by tests / import checks). */
  function p224OnCurve(xBytes, yBytes) {
    var x = 0n, y = 0n;
    xBytes.forEach(function (b) { x = (x << 8n) | BigInt(b); });
    yBytes.forEach(function (b) { y = (y << 8n) | BigInt(b); });
    var p = P224.p;
    return mod(y * y, p) === mod(x * x * x + P224.a * x + P224.b, p);
  }

  /* ---------- OpenHaystack advertisement payload ----------
   * Apple offline-finding BLE advertisement (see docs/HARDWARE.md for sources):
   *  - BLE address = first 6 bytes of the public key, with top two bits set (static random).
   *  - Manufacturer data: 4C 00 (Apple) 12 (offline finding) 19 (length 25)
   *    <status byte> <public key bytes 6..27 (22 bytes)> <top 2 bits of key byte 0> <hint 0x00>
   * Returns { address: Uint8Array(6), manufacturerData: Uint8Array(29) }. */
  function haystackAdvertisement(publicKey28, statusByte) {
    if (publicKey28.length !== 28) throw new Error('public key must be 28 bytes');
    var address = new Uint8Array(6);
    address.set(publicKey28.subarray(0, 6));
    address[0] |= 0xc0;
    var md = new Uint8Array(29);
    md[0] = 0x4c; md[1] = 0x00; md[2] = 0x12; md[3] = 0x19;
    md[4] = statusByte || 0x00;
    md.set(publicKey28.subarray(6, 28), 5);
    md[27] = publicKey28[0] >> 6;
    md[28] = 0x00;
    return { address: address, manufacturerData: md };
  }

  /* ---------- Floyd–Steinberg dithering to 1-bit ----------
   * gray: Float32Array/Uint8ClampedArray of luminance 0..255, length w*h.
   * opts: { brightness: -100..100, contrast: -100..100, invert: bool, threshold: 0..255 }
   * Returns Uint8Array packed MSB-first, 1 = white pixel. */
  function ditherTo1Bit(gray, w, h, opts) {
    opts = opts || {};
    var brightness = opts.brightness || 0;
    var contrast = opts.contrast || 0;
    var invert = !!opts.invert;
    var threshold = (opts.threshold == null) ? 128 : opts.threshold;
    var factor = (259 * (contrast + 255)) / (255 * (259 - contrast));
    var buf = new Float32Array(w * h);
    for (var i = 0; i < w * h; i++) {
      var v = factor * (gray[i] - 128) + 128 + brightness;
      buf[i] = invert ? 255 - v : v;
    }
    var out = new Uint8Array(Math.ceil(w * h / 8));
    for (var y = 0; y < h; y++) {
      for (var x = 0; x < w; x++) {
        var idx = y * w + x;
        var old = buf[idx];
        var white = old >= threshold;
        if (white) out[idx >> 3] |= (0x80 >> (idx & 7));
        var err = old - (white ? 255 : 0);
        if (x + 1 < w) buf[idx + 1] += err * 7 / 16;
        if (y + 1 < h) {
          if (x > 0) buf[idx + w - 1] += err * 3 / 16;
          buf[idx + w] += err * 5 / 16;
          if (x + 1 < w) buf[idx + w + 1] += err * 1 / 16;
        }
      }
    }
    return out;
  }
  /* Unpack 1-bit frame to RGBA for preview. */
  function frameToRGBA(frame, w, h) {
    var rgba = new Uint8ClampedArray(w * h * 4);
    for (var i = 0; i < w * h; i++) {
      var white = (frame[i >> 3] >> (7 - (i & 7))) & 1;
      var v = white ? 245 : 25;
      rgba[i * 4] = v; rgba[i * 4 + 1] = v; rgba[i * 4 + 2] = v; rgba[i * 4 + 3] = 255;
    }
    return rgba;
  }

  /* ---------- CRC32 + store-only ZIP writer (SD card pack) ---------- */
  var CRC_TABLE = null;
  function crc32(bytes) {
    if (!CRC_TABLE) {
      CRC_TABLE = new Int32Array(256);
      for (var n = 0; n < 256; n++) {
        var c = n;
        for (var k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
        CRC_TABLE[n] = c;
      }
    }
    var crc = -1;
    for (var i = 0; i < bytes.length; i++) crc = (crc >>> 8) ^ CRC_TABLE[(crc ^ bytes[i]) & 0xff];
    return (crc ^ -1) >>> 0;
  }
  /* files: [{name: 'xteink-tag/photos/001.bin', data: Uint8Array}] -> Uint8Array zip (stored, no compression) */
  function makeZip(files) {
    var enc = new TextEncoder();
    var chunks = [], central = [], offset = 0;
    files.forEach(function (f) {
      var name = enc.encode(f.name);
      var crc = crc32(f.data);
      var local = new DataView(new ArrayBuffer(30));
      local.setUint32(0, 0x04034b50, true);
      local.setUint16(4, 20, true);
      local.setUint16(6, 0x0800, true); // UTF-8 filename flag
      local.setUint16(8, 0, true);      // store
      local.setUint32(14, crc, true);
      local.setUint32(18, f.data.length, true);
      local.setUint32(22, f.data.length, true);
      local.setUint16(26, name.length, true);
      chunks.push(new Uint8Array(local.buffer), name, f.data);

      var cen = new DataView(new ArrayBuffer(46));
      cen.setUint32(0, 0x02014b50, true);
      cen.setUint16(4, 20, true); cen.setUint16(6, 20, true);
      cen.setUint16(8, 0x0800, true);
      cen.setUint32(16, crc, true);
      cen.setUint32(20, f.data.length, true);
      cen.setUint32(24, f.data.length, true);
      cen.setUint16(28, name.length, true);
      cen.setUint32(42, offset, true);
      central.push(new Uint8Array(cen.buffer), name);
      offset += 30 + name.length + f.data.length;
    });
    var centralSize = central.reduce(function (s, c) { return s + c.length; }, 0);
    var end = new DataView(new ArrayBuffer(22));
    end.setUint32(0, 0x06054b50, true);
    end.setUint16(8, files.length, true);
    end.setUint16(10, files.length, true);
    end.setUint32(12, centralSize, true);
    end.setUint32(16, offset, true);
    var all = chunks.concat(central, [new Uint8Array(end.buffer)]);
    var total = all.reduce(function (s, c) { return s + c.length; }, 0);
    var out = new Uint8Array(total), pos = 0;
    all.forEach(function (c) { out.set(c, pos); pos += c.length; });
    return out;
  }

  /* ---------- config.json (shared contract: web writes, firmware reads) ---------- */
  function defaultConfig() {
    return {
      version: 1,
      device: 'x3',
      deviceName: 'XTEINK-Tag',
      owner: { name: '', phone: '', email: '', message: '', url: '' },
      photos: { album: 'default', shuffle: false, autoRotateMinutes: 0 },
      schedule: [],            // [{date:'MM-DD', file:'schedule/12-25.bin', label:'聖誕節'}]
      tracking: {
        enabled: true,
        publicKeysHex: [],     // 28-byte P-224 public keys, hex; rotated on device
        rotateMinutes: 15,
        advertiseSeconds: 10,  // burst length per wake cycle
        sleepSeconds: 50       // deep-sleep between bursts
      },
      gestures: { doubleClickNext: true, longPressLostCard: true, shakeNext: true, fivePressToggleTracking: true },
      display: { showBattery: true, showClock: false, invert: false },
      ble: { nearFindName: 'XTEINK-Tag' }
    };
  }
  function validateConfig(cfg) {
    var errors = [];
    if (!cfg || cfg.version !== 1) errors.push('version 必須是 1');
    (cfg.tracking.publicKeysHex || []).forEach(function (k, i) {
      if (!/^[0-9a-fA-F]{56}$/.test(k)) errors.push('tracking.publicKeysHex[' + i + '] 不是 28 bytes hex');
    });
    (cfg.schedule || []).forEach(function (s, i) {
      if (!/^\d{2}-\d{2}$/.test(s.date || '')) errors.push('schedule[' + i + '].date 格式要是 MM-DD');
    });
    return errors;
  }

  var api = {
    PANEL_W: PANEL_W, PANEL_H: PANEL_H, FRAME_BYTES: FRAME_BYTES,
    P224: P224, p224PublicFromPrivate: p224PublicFromPrivate,
    p224GenerateKeypair: p224GenerateKeypair, p224OnCurve: p224OnCurve,
    haystackAdvertisement: haystackAdvertisement,
    ditherTo1Bit: ditherTo1Bit, frameToRGBA: frameToRGBA,
    crc32: crc32, makeZip: makeZip,
    defaultConfig: defaultConfig, validateConfig: validateConfig,
    bytesToHex: bytesToHex, hexToBytes: hexToBytes, bytesToBase64: bytesToBase64
  };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  global.XteinkTagCore = api;
})(typeof window !== 'undefined' ? window : globalThis);
