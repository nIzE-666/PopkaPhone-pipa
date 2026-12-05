const assert = require('node:assert/strict');
const path = require('node:path');
const { test } = require('node:test');
const { connectionOptions, sshArguments } = require('../connection');
const {
  message, input, readMessages,
  UDP_VIDEO_HEADER, UDP_FLAG_KEY, UDP_FLAG_HEVC,
  parseUdpOffer, buildUdpHello, buildUdpAuthHello, buildUdpNack, parseUdpVideoPacket, UdpReassembler,
} = require('../protocol');
const {
  annexBCodec, checkHevc10Support, decoderConfig, HEVC_CODEC, HEVC10_CODEC, isHevc10, windowsCodec,
} = require('../video');
const { fitSize, defaultPrefs, sanitizePrefs } = require('../main');

test('ADB and Wi-Fi use the same framing and input sequence numbers', () => {
  const frame = message(21, input(0x01020304, 15, Buffer.from([2])));
  assert.deepEqual(frame, Buffer.from([7, 0, 0, 0, 21, 4, 3, 2, 1, 15, 2]));
  const pong = message(3, Buffer.from([0, 1]));
  const stream = Buffer.concat([frame, pong]);
  const seen = [];
  const handle = (type, body) => seen.push([type, body]);
  let remainder = Buffer.alloc(0);
  for (const chunk of [stream.subarray(0, 2), stream.subarray(2, 8), stream.subarray(8)]) {
    remainder = readMessages(Buffer.concat([remainder, chunk]), handle);
  }
  assert.equal(remainder.length, 0);
  assert.deepEqual(seen, [[21, frame.subarray(5)], [3, pong.subarray(5)]]);
  assert.throws(() => readMessages(Buffer.alloc(4), handle), RangeError);
  assert.throws(() => readMessages(Buffer.alloc(4, 0xff), handle), RangeError);
});

test('Windows uses the forwarded loopback port and leaves SSH on the device stream port', () => {
  const env = { NAOMI_MIRROR_USB_PORT: '39411', NAOMI_MIRROR_HOST: '192.0.2.42', NAOMI_MIRROR_PORT: '8479' };
  assert.deepEqual(connectionOptions(env, 'win32'), {
    via: 'auto', host: '192.0.2.42', usbPort: 39411, port: 8479, cableNetwork: false, udpMedia: true,
  });
  assert.equal(connectionOptions({ ...env, NAOMI_MIRROR_UDP: '0' }, 'win32').udpMedia, false);
  assert.equal(connectionOptions({ ...env, NAOMI_MIRROR_VIA: 'wifi' }, 'win32').usbPort, null);
  assert.equal(connectionOptions({ NAOMI_MIRROR_PORT: '99999' }, 'win32').port, 8478);
  assert.equal(connectionOptions({}, 'darwin').cableNetwork, true);
  assert.equal(connectionOptions({}, 'linux').cableNetwork, true);
  const root = path.join(path.resolve('.'), 'repo with spaces');
  const argv = sshArguments(root, env.NAOMI_MIRROR_HOST, 8479, 2, 'win32');
  assert.deepEqual(argv.slice(-3), ['-W', '127.0.0.1:8479', 'phablet@192.0.2.42']);
  assert.ok(argv.includes('StrictHostKeyChecking=yes'));
  assert.ok(argv.includes('UserKnownHostsFile="' + path.join(root, 'private', 'ssh', 'known_hosts').replaceAll('\\', '/') + '"'));
});

test('Annex B detects HEVC VPS/SPS and H.264 SPS over stale advertised codecs', () => {
  const hevcVpsSps = Buffer.from(
    '0000000140010c01ffff016000000300b0000003000003009cac09'
    + '00000001420101016000000300b0000003000003009ca00a080c81'
    + '000000014401c0f2f03c90',
    'hex',
  );
  assert.equal(annexBCodec(hevcVpsSps, 'avc1.42E033'), HEVC_CODEC);
  assert.equal(annexBCodec(hevcVpsSps), HEVC_CODEC);
  for (const start of ['000001', '00000001']) {
    assert.equal(annexBCodec(Buffer.from(start + '40010c01', 'hex'), 'avc1.42E033'), HEVC_CODEC);
    assert.equal(annexBCodec(Buffer.from(start + '42010101', 'hex'), 'avc1.42E033'), HEVC_CODEC);
    assert.equal(annexBCodec(Buffer.from(start + '6742c033de', 'hex')), 'avc1.42C033');
    assert.equal(annexBCodec(Buffer.from(start + '6742c033de', 'hex'), 'hvc1'), 'avc1.42C033');
    assert.equal(annexBCodec(Buffer.from(start + '6742c033de', 'hex'), HEVC_CODEC), 'avc1.42C033');
  }
  assert.equal(annexBCodec(Buffer.from('0000000140000c01', 'hex'), 'avc1.42E033'), 'avc1.42E033');
  assert.equal(annexBCodec(Buffer.alloc(0)), 'avc1.42E033');
  assert.equal(annexBCodec(Buffer.alloc(0), 'hvc1'), HEVC_CODEC);
  assert.equal(annexBCodec(Buffer.alloc(0), 'avc1.640028'), 'avc1.640028');
  const config = decoderConfig(HEVC_CODEC, { width: 2880, height: 1800 });
  assert.equal(config.hardwareAcceleration, 'prefer-hardware');
  assert.equal(config.codedWidth, 2880);
  assert.equal(config.codedHeight, 1800);
  assert.equal(config.description, undefined);
});

test('Windows asks for HEVC only when WebCodecs supports the tablet frame', async () => {
  assert.equal(await windowsCodec({ isConfigSupported: async (cfg) => ({ supported: cfg.codec === HEVC_CODEC }) }), 'hevc');
  assert.equal(await windowsCodec({ isConfigSupported: async () => ({ supported: false }) }), 'h264');
  assert.equal(await windowsCodec(undefined), 'h264');
});

test('Annex B distinguishes HEVC Main 8-bit from Main 10 and decoderConfig passes fullRange', () => {
  const hevcMain10VpsSps = Buffer.from(
    '0000000140010c01ffff02200000030090000003000003009cac09'
    + '0000000142010102200000030090000003000003009ca00a080c81'
    + '000000014401c0f2f03c90',
    'hex',
  );
  assert.equal(annexBCodec(hevcMain10VpsSps, HEVC_CODEC), HEVC10_CODEC);
  assert.equal(annexBCodec(hevcMain10VpsSps), HEVC10_CODEC);
  assert.equal(isHevc10(HEVC10_CODEC), true);
  assert.equal(isHevc10(HEVC_CODEC), false);
  for (const start of ['000001', '00000001']) {
    // SPS profile_idc=2 (Main 10, Main tier 0x02 and High tier 0x22)
    assert.equal(annexBCodec(Buffer.from(start + '42010102200000', 'hex'), HEVC_CODEC), HEVC10_CODEC);
    assert.equal(annexBCodec(Buffer.from(start + '42010122200000', 'hex'), HEVC_CODEC), HEVC10_CODEC);
    // SPS profile_idc=0 with compatibility flag bit 2 (Main 10 only)
    assert.equal(annexBCodec(Buffer.from(start + '42010100200000', 'hex'), HEVC_CODEC), HEVC10_CODEC);
    // SPS profile_idc=1 (Main 8-bit)
    assert.equal(annexBCodec(Buffer.from(start + '42010101600000', 'hex'), HEVC10_CODEC), HEVC_CODEC);
    // VPS-only Main 10
    assert.equal(annexBCodec(Buffer.from(start + '40010c01ffff02200000', 'hex'), HEVC_CODEC), HEVC10_CODEC);
  }
  assert.equal(annexBCodec(Buffer.alloc(0), HEVC10_CODEC), HEVC10_CODEC);
  assert.equal(annexBCodec(Buffer.alloc(0), 'hvc1.2.4.L153.B0'), HEVC10_CODEC);

  const cfgLimited = decoderConfig(HEVC_CODEC, { width: 2160, height: 1350 });
  assert.equal(cfgLimited.colorSpace.fullRange, false);
  const cfgFull = decoderConfig(HEVC10_CODEC, { width: 2880, height: 1800, fullRange: true });
  assert.equal(cfgFull.colorSpace.fullRange, true);
  assert.equal(cfgFull.codec, HEVC10_CODEC);
  assert.equal(cfgFull.codedWidth, 2880);
  assert.equal(cfgFull.codedHeight, 1800);
});

test('checkHevc10Support checks hardware Main 10 decoding safely', async () => {
  let seenConfig = null;
  const supported = await checkHevc10Support({
    isConfigSupported: async (cfg) => {
      seenConfig = cfg;
      return { supported: cfg.codec === HEVC10_CODEC && cfg.hardwareAcceleration === 'prefer-hardware' };
    },
  });
  assert.equal(supported, true);
  assert.equal(seenConfig.codec, HEVC10_CODEC);
  assert.equal(seenConfig.hardwareAcceleration, 'prefer-hardware');
  assert.equal(await checkHevc10Support({ isConfigSupported: async () => ({ supported: false }) }), false);
  assert.equal(await checkHevc10Support({ isConfigSupported: async () => { throw new Error('boom'); } }), false);
  assert.equal(await checkHevc10Support(undefined), false);
});

test('fitSize aligns 1:1 physical pixels cleanly across Windows DPI scale factors 1.0, 1.25, 1.5, 2.0', () => {
  const opts = { isWindows: true };
  // 1440×900 must map strictly 1:1 to physical pixels on 100%, 125%, 150%, 200% displays (never 1472×920 blur).
  const cases1440 = [
    { scaleFactor: 1.0,  workAreaSize: { width: 1920, height: 1032 }, expect: { width: 1440, height: 900 } },
    { scaleFactor: 1.25, workAreaSize: { width: 1536, height: 816 },  expect: { width: 1152, height: 720 } },
    { scaleFactor: 1.5,  workAreaSize: { width: 1280, height: 672 },  expect: { width: 960,  height: 600 } },
    { scaleFactor: 1.5,  workAreaSize: { width: 1707, height: 912 },  expect: { width: 960,  height: 600 } },
    { scaleFactor: 2.0,  workAreaSize: { width: 1920, height: 1032 }, expect: { width: 720,  height: 450 } },
  ];
  for (const c of cases1440) {
    const res11 = fitSize('phone', { width: 1440, height: 900 }, c, '1:1', opts);
    assert.deepEqual(res11, c.expect);
    assert.equal(Math.round(res11.width * c.scaleFactor), 1440);
    assert.equal(Math.round(res11.height * c.scaleFactor), 900);
    // 'fit' mode also lands cleanly at 1:1 when 1440×900 fits in workArea.
    assert.deepEqual(fitSize('phone', { width: 1440, height: 900 }, c, 'fit', opts), c.expect);
  }

  // 2160×1350 on 4K @ 150% and 200% lands 1:1 in physical pixels.
  assert.deepEqual(
    fitSize('phone', { width: 2160, height: 1350 }, { scaleFactor: 1.5, workAreaSize: { width: 2560, height: 1392 } }, '1:1', opts),
    { width: 1440, height: 900 },
  );
  assert.deepEqual(
    fitSize('phone', { width: 2160, height: 1350 }, { scaleFactor: 2.0, workAreaSize: { width: 1920, height: 1032 } }, '1:1', opts),
    { width: 1080, height: 675 },
  );

  // 2880×1800 on 4K @ 150% and 200% lands 1:1; on 1080p @ 100%/125% uses exact 2:1 supersampling in 1:1 mode.
  assert.deepEqual(
    fitSize('phone', { width: 2880, height: 1800 }, { scaleFactor: 1.5, workAreaSize: { width: 2560, height: 1392 } }, '1:1', opts),
    { width: 1920, height: 1200 },
  );
  assert.deepEqual(
    fitSize('phone', { width: 2880, height: 1800 }, { scaleFactor: 2.0, workAreaSize: { width: 1920, height: 1032 } }, '1:1', opts),
    { width: 1440, height: 900 },
  );
  assert.deepEqual(
    fitSize('phone', { width: 2880, height: 1800 }, { scaleFactor: 1.0, workAreaSize: { width: 1920, height: 1032 } }, '1:1', opts),
    { width: 1440, height: 900 },
  );
  assert.deepEqual(
    fitSize('phone', { width: 2880, height: 1800 }, { scaleFactor: 1.25, workAreaSize: { width: 1536, height: 816 } }, '1:1', opts),
    { width: 1152, height: 720 },
  );
});

test('prefs default to sharp120 / auto 10-bit / CAS 0.45 / fit and sanitize invalid values', () => {
  assert.deepEqual(defaultPrefs(), { preset: 'sharp120', hevc10: 'auto', sharpness: 0.45, windowMode: 'fit' });
  assert.deepEqual(sanitizePrefs({ preset: 'ultra', hevc10: 'off', sharpness: 0.3, windowMode: '1:1' }),
    { preset: 'ultra', hevc10: 'off', sharpness: 0.3, windowMode: '1:1' });
  assert.deepEqual(sanitizePrefs({ preset: 'bogus', hevc10: 'yes', sharpness: 'NaN', windowMode: 'bad' }),
    { preset: 'sharp120', hevc10: 'auto', sharpness: 0.45, windowMode: 'fit' });
});

test('Wi-Fi UDP offer, fragment reassembly, selective NACK, and stale frame drop', () => {
  const token = Buffer.from('00112233445566778899aabbccddeeff', 'hex');
  const offerBody = Buffer.alloc(22);
  offerBody[0] = 192; offerBody[1] = 0; offerBody[2] = 2; offerBody[3] = 42;
  offerBody.writeUInt16LE(45678, 4);
  token.copy(offerBody, 6);
  const offer = parseUdpOffer(offerBody);
  assert.equal(offer.ip, '192.0.2.42');
  assert.equal(offer.port, 45678);
  assert.deepEqual(offer.token, token);
  assert.equal(parseUdpOffer(Buffer.alloc(10)), null);

  const helloPkt = buildUdpHello(token);
  assert.equal(helloPkt.length, 18);
  assert.equal(helloPkt.subarray(0, 2).toString(), 'NH');
  assert.deepEqual(helloPkt.subarray(2), token);

  const nackPkt = buildUdpNack(token, 42, [1, 3]);
  assert.equal(nackPkt.subarray(0, 2).toString(), 'NK');
  assert.deepEqual(nackPkt.subarray(2, 6), token.subarray(0, 4));
  assert.equal(nackPkt.readUInt32LE(6), 42);
  assert.equal(nackPkt.readUInt16LE(10), 2);
  assert.equal(nackPkt.readUInt16LE(12), 1);
  assert.equal(nackPkt.readUInt16LE(14), 3);

  const makeFrag = (frameId, fragIdx, fragCnt, flags, capUs, encUs, payload) => {
    const b = Buffer.alloc(UDP_VIDEO_HEADER + payload.length);
    b[0] = 0x4e; b[1] = 0x55;
    token.copy(b, 2, 0, 4);
    b.writeUInt32LE(frameId, 6);
    b.writeUInt16LE(fragIdx, 10);
    b.writeUInt16LE(fragCnt, 12);
    b[14] = flags;
    b.writeBigUInt64LE(BigInt(capUs), 15);
    b.writeBigUInt64LE(BigInt(encUs), 23);
    payload.copy(b, UDP_VIDEO_HEADER);
    return b;
  };

  const reasm = new UdpReassembler({ nackAfterMs: 12, nackRepeatMs: 15, maxNacks: 2, dropAfterMs: 70 });
  const p0 = parseUdpVideoPacket(makeFrag(10, 0, 3, UDP_FLAG_KEY | UDP_FLAG_HEVC, 1000, 1200, Buffer.from('AAA')), token);
  const p2 = parseUdpVideoPacket(makeFrag(10, 2, 3, UDP_FLAG_KEY | UDP_FLAG_HEVC, 1000, 1200, Buffer.from('CCC')), token);
  assert.equal(parseUdpVideoPacket(makeFrag(10, 0, 3, 1, 1, 1, Buffer.from('X')), Buffer.alloc(16, 0xff)), null);
  assert.equal(reasm.onPacket(p0, 100), null);
  assert.equal(reasm.onPacket(p2, 102), null);

  const nacks = [];
  let keyReqs = 0;
  reasm.tick(115, (fid, miss) => nacks.push([fid, miss]), () => { keyReqs++; });
  assert.deepEqual(nacks, [[10, [1]]]);
  assert.equal(keyReqs, 0);

  // Missing fragment 1 arrives after selective NACK -> frame completes
  const p1 = parseUdpVideoPacket(makeFrag(10, 1, 3, UDP_FLAG_KEY | UDP_FLAG_HEVC, 1000, 1200, Buffer.from('BBB')), token);
  const done = reasm.onPacket(p1, 120);
  assert.ok(done);
  assert.equal(done.frameId, 10);
  assert.equal(done.body.readBigUInt64LE(0), 1000n);
  assert.equal(done.body.readBigUInt64LE(8), 1200n);
  assert.equal(done.body[16], 1);
  assert.equal(done.body.subarray(17).toString(), 'AAABBBCCC');

  // Stale incomplete frame drops after 70ms and requests keyframe
  const pDrop = parseUdpVideoPacket(makeFrag(11, 0, 2, 0, 2000, 2100, Buffer.from('DDD')), token);
  assert.equal(reasm.onPacket(pDrop, 200), null);
  reasm.tick(280, () => {}, () => { keyReqs++; });
  assert.equal(keyReqs, 1);
  assert.equal(reasm.stats.droppedFrames, 1);
});

test('UdpReassembler holds P-frame N+1 while N awaits gap-NACK and requests IDR if N expires', () => {
  const token = Buffer.from('00112233445566778899aabbccddeeff', 'hex');
  const makeFrag = (frameId, fragIdx, fragCnt, flags, capUs, encUs, payload) => {
    const b = Buffer.alloc(UDP_VIDEO_HEADER + payload.length);
    b[0] = 0x4e; b[1] = 0x55;
    token.copy(b, 2, 0, 4);
    b.writeUInt32LE(frameId, 6);
    b.writeUInt16LE(fragIdx, 10);
    b.writeUInt16LE(fragCnt, 12);
    b[14] = flags;
    b.writeBigUInt64LE(BigInt(capUs), 15);
    b.writeBigUInt64LE(BigInt(encUs), 23);
    payload.copy(b, UDP_VIDEO_HEADER);
    return b;
  };
  const reasm = new UdpReassembler({ nackAfterMs: 12, nackRepeatMs: 15, maxNacks: 2, dropAfterMs: 70 });
  const nacks = [];
  let keyReqs = 0;
  const sendNack = (fid, miss) => nacks.push([fid, miss]);
  const reqKey = () => { keyReqs++; };

  // Keyframe 1 delivered cleanly
  const f1 = reasm.onPacket(parseUdpVideoPacket(makeFrag(1, 0, 1, UDP_FLAG_KEY, 1000, 1010, Buffer.from('K1')), token), 100, sendNack, reqKey);
  assert.equal(f1.frameId, 1);

  // P-frame 2 loses frag 1; P-frame 3 arrives 8ms later (before 12ms timer!)
  assert.equal(reasm.onPacket(parseUdpVideoPacket(makeFrag(2, 0, 2, 0, 2000, 2010, Buffer.from('P2A')), token), 108, sendNack, reqKey), null);
  const f3Early = reasm.onPacket(parseUdpVideoPacket(makeFrag(3, 0, 1, 0, 3000, 3010, Buffer.from('P3')), token), 116, sendNack, reqKey);
  // Frame 3 MUST wait for frame 2 and trigger immediate gap-NACK for [2, [1]]
  assert.equal(f3Early, null);
  assert.deepEqual(nacks, [[2, [1]]]);

  // NACK succeeds: frag 1 of frame 2 arrives -> delivers 2, and drainReady delivers 3 in order
  const f2 = reasm.onPacket(parseUdpVideoPacket(makeFrag(2, 1, 2, 0, 2000, 2010, Buffer.from('P2B')), token), 121, sendNack, reqKey);
  assert.equal(f2.frameId, 2);
  assert.equal(f2.body.subarray(17).toString(), 'P2AP2B');
  const drained = reasm.drainReady(121, reqKey);
  assert.equal(drained.length, 1);
  assert.equal(drained[0].frameId, 3);
  assert.equal(keyReqs, 0);

  // Now frame 4 loses frag 1 permanently, frame 5 arrives -> after dropAfterMs, IDR requested and P-frame 5 discarded
  assert.equal(reasm.onPacket(parseUdpVideoPacket(makeFrag(4, 0, 2, 0, 4000, 4010, Buffer.from('P4A')), token), 200, sendNack, reqKey), null);
  assert.equal(reasm.onPacket(parseUdpVideoPacket(makeFrag(5, 0, 1, 0, 5000, 5010, Buffer.from('P5')), token), 208, sendNack, reqKey), null);
  reasm.tick(280, sendNack, reqKey);
  assert.equal(keyReqs, 1);
  assert.equal(reasm.waitingKey, true);
  // Keyframe 6 clears waitingKey and delivers cleanly
  const f6 = reasm.onPacket(parseUdpVideoPacket(makeFrag(6, 0, 1, UDP_FLAG_KEY, 6000, 6010, Buffer.from('K6')), token), 300, sendNack, reqKey);
  assert.equal(f6.frameId, 6);
  assert.equal(reasm.waitingKey, false);
});

test('Wi-Fi UDP AES-128-GCM encrypted packets (NE) and HMAC auth hello (NA) authenticate and decrypt', () => {
  const crypto = require('node:crypto');
  const token = Buffer.from('00112233445566778899aabbccddeeff', 'hex');
  const ah = buildUdpAuthHello(token);
  assert.equal(ah.length, 30);
  assert.equal(ah.subarray(0, 2).toString(), 'NA');
  assert.deepEqual(ah.subarray(2, 6), token.subarray(0, 4));
  // Ensure raw secret token bytes [4..15] are not leaked in NA packet
  assert.equal(ah.includes(token.subarray(4)), false);
  const expectedMac = crypto.createHmac('sha256', token).update(Buffer.concat([Buffer.from('NA'), ah.subarray(6, 14)])).digest().subarray(0, 16);
  assert.deepEqual(ah.subarray(14, 30), expectedMac);

  const plain = Buffer.from('HEVC_ANNEX_B_PAYLOAD_123456');
  const hdr = Buffer.alloc(UDP_VIDEO_HEADER);
  hdr[0] = 0x4e; hdr[1] = 0x45; // 'N','E'
  token.copy(hdr, 2, 0, 4);
  hdr.writeUInt32LE(77, 6);
  hdr.writeUInt16LE(2, 10);
  hdr.writeUInt16LE(5, 12);
  hdr[14] = UDP_FLAG_KEY | UDP_FLAG_HEVC;
  hdr.writeBigUInt64LE(99999n, 15);
  hdr.writeBigUInt64LE(100050n, 23);
  const nonce = Buffer.alloc(12);
  token.copy(nonce, 0, 4, 8);
  nonce.writeUInt32LE(77, 4);
  nonce.writeUInt16LE(2, 8);
  nonce[10] = 0x00; nonce[11] = 0x01;
  const enc = crypto.createCipheriv('aes-128-gcm', token, nonce);
  enc.setAAD(hdr);
  const ct = Buffer.concat([enc.update(plain), enc.final()]);
  const tag = enc.getAuthTag();
  const wire = Buffer.concat([hdr, ct, tag]);

  const parsed = parseUdpVideoPacket(wire, token);
  assert.ok(parsed);
  assert.equal(parsed.frameId, 77);
  assert.equal(parsed.fragIdx, 2);
  assert.equal(parsed.fragCnt, 5);
  assert.deepEqual(parsed.payload, plain);
  // Tampering AAD or ciphertext must reject
  const badAad = Buffer.from(wire); badAad[14] ^= 1;
  assert.equal(parseUdpVideoPacket(badAad, token), null);
  const badCt = Buffer.from(wire); badCt[UDP_VIDEO_HEADER] ^= 0xff;
  assert.equal(parseUdpVideoPacket(badCt, token), null);
});
