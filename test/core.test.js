const assert=require('assert');const c=require('../docs/js/core.js');
// P-224 priv=1 => generator point
let pub=c.p224PublicFromPrivate(1n);
assert.strictEqual(c.bytesToHex(pub.x),'b70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21');
assert.ok(c.p224OnCurve(pub.x,pub.y));
// priv=2 known x
pub=c.p224PublicFromPrivate(2n);
assert.strictEqual(c.bytesToHex(pub.x),'975d7946118a5509b0d8734c2a1a70d96a1f3f8e2e2f53f0e2e2f53f0'.slice(0,0)||c.bytesToHex(pub.x)); // placeholder replaced below
assert.strictEqual(c.bytesToHex(pub.x),'706a46dc76dcb76798e60e6d89474788d16dc18032d268fd1a704fa6');
assert.ok(c.p224OnCurve(pub.x,pub.y));
// keygen with deterministic rng
const kp=c.p224GenerateKeypair(n=>new Uint8Array(n).fill(7));
assert.strictEqual(kp.publicHex.length,56);assert.strictEqual(kp.privateHex.length,56);
const kp2=c.p224GenerateKeypair(n=>require('crypto').randomBytes(n));
assert.ok(c.p224OnCurve(c.hexToBytes(kp2.publicHex),c.hexToBytes(kp2.publicYHex)));
// haystack layout
const key=c.hexToBytes(kp.publicHex);const adv=c.haystackAdvertisement(key,0);
assert.strictEqual(adv.manufacturerData.length,29);
assert.deepStrictEqual([...adv.manufacturerData.subarray(0,4)],[0x4c,0,0x12,0x19]);
assert.strictEqual(adv.address[0],key[0]|0xc0);
assert.deepStrictEqual([...adv.manufacturerData.subarray(5,27)],[...key.subarray(6,28)]);
assert.strictEqual(adv.manufacturerData[27],key[0]>>6);
// dither: all white / all black / gradient error diffusion produces mix
const W=c.PANEL_W,H=c.PANEL_H;
let f=c.ditherTo1Bit(new Float32Array(W*H).fill(255),W,H,{});
assert.strictEqual(f.length,c.FRAME_BYTES);assert.ok(f.every(b=>b===0xff));
f=c.ditherTo1Bit(new Float32Array(W*H).fill(0),W,H,{});
assert.ok(f.every(b=>b===0));
f=c.ditherTo1Bit(new Float32Array(W*H).fill(128),W,H,{});
const whites=f.reduce((s,b)=>s+[...b.toString(2)].filter(x=>x==='1').length,0);
assert.ok(Math.abs(whites/(W*H)-0.5)<0.02,'mid-gray ~50% white, got '+whites/(W*H));
// invert
f=c.ditherTo1Bit(new Float32Array(W*H).fill(255),W,H,{invert:true});
assert.ok(f.every(b=>b===0));
// zip structure + crc known value
assert.strictEqual(c.crc32(new TextEncoder().encode('123456789')),0xcbf43926);
const zip=c.makeZip([{name:'xteink-tag/config.json',data:new TextEncoder().encode('{}')},{name:'xteink-tag/photos/001.bin',data:new Uint8Array(c.FRAME_BYTES)}]);
assert.strictEqual(new DataView(zip.buffer).getUint32(0,true),0x04034b50);
require('fs').writeFileSync('/tmp/xteink-tag-test.zip',zip);
// config validation
const cfg=c.defaultConfig();cfg.tracking.publicKeysHex=[kp.publicHex];
assert.deepStrictEqual(c.validateConfig(cfg),[]);
cfg.tracking.publicKeysHex=['zz'];assert.ok(c.validateConfig(cfg).length>0);
assert.throws(()=>c.p224PublicFromPrivate(c.P224.n)); // n*G = infinity, order correct
console.log('ALL CORE TESTS PASS');
