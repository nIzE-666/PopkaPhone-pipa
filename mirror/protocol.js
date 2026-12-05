// TCP и SSH передают один и тот же протокол из shell/stream/stream_protocol.h.
const crypto = require('node:crypto');
const MAX_MESSAGE = 32 * 1024 * 1024;   // вместе с байтом типа, с запасом для опорных кадров

function message(type, body) {
  const packet = Buffer.alloc(5 + body.length);
  packet.writeUInt32LE(1 + body.length, 0);
  packet[4] = type;
  body.copy(packet, 5);
  return packet;
}

function input(sequence, type, body) {
  const packet = Buffer.alloc(5 + body.length);
  packet.writeUInt32LE(sequence, 0);
  packet[4] = type;
  body.copy(packet, 5);
  return packet;
}

function readMessages(buffer, handle) {
  let at = 0;
  while (buffer.length - at >= 4) {
    const size = buffer.readUInt32LE(at);
    if (size < 1 || size > MAX_MESSAGE) throw new RangeError('Неверная длина сообщения трансляции');
    const end = at + 4 + size;
    if (end > buffer.length) break;
    handle(buffer[at + 4], buffer.subarray(at + 5, end));
    at = end;
  }
  return buffer.subarray(at);
}

const UDP_VIDEO_HEADER = 31;
const UDP_MAX_PAYLOAD = 1200;
const UDP_FLAG_KEY = 1;
const UDP_FLAG_HEVC = 2;
const UDP_FLAG_10BIT = 4;

function parseUdpOffer(body) {
  if (!Buffer.isBuffer(body) || body.length < 22) return null;
  const ip = `${body[0]}.${body[1]}.${body[2]}.${body[3]}`;
  const port = body.readUInt16LE(4);
  if (port === 0 || (body[0] === 0 && body[1] === 0 && body[2] === 0 && body[3] === 0)) return null;
  const token = Buffer.from(body.subarray(6, 22));
  return { ip, port, token };
}

function buildUdpHello(token) {
  const pkt = Buffer.alloc(18);
  pkt[0] = 0x4e; // 'N'
  pkt[1] = 0x48; // 'H'
  token.copy(pkt, 2, 0, 16);
  return pkt;
}

// Аутентифицированный UDP Hello ('N','A' + tok4 + nonce[8] + HMAC-SHA256(token, "NA"||nonce)[0..15]):
// сам секретный token никогда не передаётся открытым текстом по Wi-Fi.
function buildUdpAuthHello(token) {
  const nonce = crypto.randomBytes(8);
  const mac = crypto.createHmac('sha256', token).update(Buffer.concat([Buffer.from('NA'), nonce])).digest();
  const pkt = Buffer.alloc(30);
  pkt[0] = 0x4e; // 'N'
  pkt[1] = 0x41; // 'A'
  token.copy(pkt, 2, 0, 4);
  nonce.copy(pkt, 6, 0, 8);
  mac.copy(pkt, 14, 0, 16);
  return pkt;
}

function buildUdpNack(token, frameId, missingIndices) {
  const count = Math.min(64, missingIndices.length);
  const pkt = Buffer.alloc(12 + count * 2);
  pkt[0] = 0x4e; // 'N'
  pkt[1] = 0x4b; // 'K'
  token.copy(pkt, 2, 0, 4);
  pkt.writeUInt32LE(frameId >>> 0, 6);
  pkt.writeUInt16LE(count, 10);
  for (let i = 0; i < count; i++) {
    pkt.writeUInt16LE(missingIndices[i] & 0xffff, 12 + i * 2);
  }
  return pkt;
}

function parseUdpVideoPacket(pkt, expectedToken) {
  if (!Buffer.isBuffer(pkt) || pkt.length <= UDP_VIDEO_HEADER) return null;
  const isEnc = pkt[0] === 0x4e && pkt[1] === 0x45; // 'N','E' (AES-128-GCM)
  const isPlain = pkt[0] === 0x4e && pkt[1] === 0x55; // 'N','U' (legacy/unit test)
  if (!isEnc && !isPlain) return null;
  if (expectedToken && (pkt[2] !== expectedToken[0] || pkt[3] !== expectedToken[1]
      || pkt[4] !== expectedToken[2] || pkt[5] !== expectedToken[3])) {
    return null;
  }
  const frameId = pkt.readUInt32LE(6);
  const fragIdx = pkt.readUInt16LE(10);
  const fragCnt = pkt.readUInt16LE(12);
  if (frameId === 0 || fragCnt === 0 || fragIdx >= fragCnt) return null;
  const flags = pkt[14];
  const captureUs = pkt.readBigUInt64LE(15);
  const encodedUs = pkt.readBigUInt64LE(23);
  let payload;
  if (isEnc) {
    if (!expectedToken || expectedToken.length < 16 || pkt.length <= UDP_VIDEO_HEADER + 16) return null;
    const nonce = Buffer.alloc(12);
    expectedToken.copy(nonce, 0, 4, 8);
    nonce.writeUInt32LE(frameId >>> 0, 4);
    nonce.writeUInt16LE(fragIdx & 0xffff, 8);
    nonce[10] = 0x00;
    nonce[11] = 0x01;
    const aad = pkt.subarray(0, UDP_VIDEO_HEADER);
    const ct = pkt.subarray(UDP_VIDEO_HEADER, pkt.length - 16);
    const tag = pkt.subarray(pkt.length - 16);
    try {
      const dec = crypto.createDecipheriv('aes-128-gcm', expectedToken.subarray(0, 16), nonce);
      dec.setAAD(aad);
      dec.setAuthTag(tag);
      payload = Buffer.concat([dec.update(ct), dec.final()]);
    } catch {
      return null;
    }
  } else {
    payload = Buffer.from(pkt.subarray(UDP_VIDEO_HEADER));
  }
  return { frameId, fragIdx, fragCnt, flags, captureUs, encodedUs, payload };
}

class UdpReassembler {
  constructor(opts = {}) {
    this.nackAfterMs = opts.nackAfterMs ?? 12;
    this.nackRepeatMs = opts.nackRepeatMs ?? 15;
    this.maxNacks = opts.maxNacks ?? 3;
    this.dropAfterMs = opts.dropAfterMs ?? 70;
    this.maxInFlight = opts.maxInFlight ?? 12;
    this.frames = new Map();
    this.lastDelivered = 0;
    this.lastKeyReqMs = 0;
    this.waitingKey = false;
    this.stats = { rxPackets: 0, completeFrames: 0, nacksSent: 0, droppedFrames: 0 };
  }

  reset() {
    this.frames.clear();
    this.lastDelivered = 0;
    this.lastKeyReqMs = 0;
    this.waitingKey = false;
  }

  _sendMissingFor(entry, nowMs, sendNack) {
    if (!sendNack || entry.complete || entry.nackCount >= this.maxNacks) return;
    if (entry.lastNackMs !== 0 && nowMs - entry.lastNackMs < this.nackRepeatMs) return;
    const missing = [];
    for (let i = 0; i < entry.fragCnt && missing.length < 64; i++) {
      if (!entry.parts[i]) missing.push(i);
    }
    if (missing.length) {
      entry.lastNackMs = nowMs;
      entry.nackCount++;
      this.stats.nacksSent++;
      sendNack(entry.frameId, missing);
    }
  }

  _maybeReqKey(nowMs, requestKeyFrame) {
    if (requestKeyFrame && (this.lastKeyReqMs === 0 || nowMs - this.lastKeyReqMs >= 250)) {
      this.lastKeyReqMs = nowMs;
      requestKeyFrame();
    }
  }

  _buildAssembled(entry) {
    const body = Buffer.allocUnsafe(17 + entry.totalBytes);
    body.writeBigUInt64LE(entry.captureUs, 0);
    body.writeBigUInt64LE(entry.encodedUs, 8);
    body[16] = entry.flags & UDP_FLAG_KEY;
    let off = 17;
    for (let i = 0; i < entry.fragCnt; i++) {
      entry.parts[i].copy(body, off);
      off += entry.parts[i].length;
    }
    return { body, frameId: entry.frameId, flags: entry.flags, captureUs: Number(entry.captureUs) };
  }

  _sortedIds() {
    return [...this.frames.keys()].sort((a, b) => ((a - b) << 0));
  }

  drainReady(nowMs = 0, requestKeyFrame = null) {
    const out = [];
    for (const id of this._sortedIds()) {
      const entry = this.frames.get(id);
      if (!entry) continue;
      if (id <= this.lastDelivered && this.lastDelivered - id < 0x80000000) {
        this.frames.delete(id);
        continue;
      }
      if (!entry.complete) break; // ждём NACK для самого раннего неполного кадра
      const isKey = (entry.flags & UDP_FLAG_KEY) !== 0;
      if (!isKey && this.waitingKey) {
        this.frames.delete(id);
        continue;
      }
      if (!isKey && this.lastDelivered > 0 && id > this.lastDelivered + 1 && id - this.lastDelivered < 0x80000000) {
        // Предыдущий кадр пропал целиком (0 фрагментов дошло) — не кормим декодер битым P-кадром при бесконечном GOP!
        this.waitingKey = true;
        this.frames.delete(id);
        this.stats.droppedFrames++;
        this._maybeReqKey(nowMs, requestKeyFrame);
        continue;
      }
      if (isKey) this.waitingKey = false;
      this.frames.delete(id);
      this.lastDelivered = id;
      this.stats.completeFrames++;
      out.push(entry.assembled);
    }
    return out;
  }

  onPacket(pkt, nowMs, sendNack = null, requestKeyFrame = null) {
    this.stats.rxPackets++;
    if (pkt.frameId <= this.lastDelivered && this.lastDelivered - pkt.frameId < 0x80000000) {
      return null;
    }
    // Gap-triggered NACK: при приходе фрагмента более нового кадра сразу запрашиваем дыры в предыдущих неполных.
    if (sendNack) {
      for (const [id, older] of this.frames.entries()) {
        if (id < pkt.frameId && pkt.frameId - id < 0x80000000 && !older.complete) {
          this._sendMissingFor(older, nowMs, sendNack);
        }
      }
    }

    let entry = this.frames.get(pkt.frameId);
    if (!entry) {
      if (this.frames.size >= this.maxInFlight) {
        const oldestKey = this._sortedIds()[0];
        this.frames.delete(oldestKey);
        this.stats.droppedFrames++;
        this.waitingKey = true;
        this._maybeReqKey(nowMs, requestKeyFrame);
      }
      entry = {
        frameId: pkt.frameId,
        fragCnt: pkt.fragCnt,
        flags: pkt.flags,
        captureUs: pkt.captureUs,
        encodedUs: pkt.encodedUs,
        parts: new Array(pkt.fragCnt),
        received: 0,
        totalBytes: 0,
        firstMs: nowMs,
        lastNackMs: 0,
        nackCount: 0,
        complete: false,
        assembled: null,
      };
      this.frames.set(pkt.frameId, entry);
    }
    if (entry.complete || entry.fragCnt !== pkt.fragCnt) return null;
    if (!entry.parts[pkt.fragIdx]) {
      entry.parts[pkt.fragIdx] = pkt.payload;
      entry.received++;
      entry.totalBytes += pkt.payload.length;
    }
    if (entry.received < entry.fragCnt) return null;

    const assembled = this._buildAssembled(entry);
    entry.parts = null;
    entry.complete = true;
    entry.assembled = assembled;

    const isKey = (entry.flags & UDP_FLAG_KEY) !== 0;
    if (isKey) {
      this.waitingKey = false;
      this.frames.delete(pkt.frameId);
      for (const id of [...this.frames.keys()]) {
        if (id < pkt.frameId && pkt.frameId - id < 0x80000000) {
          this.frames.delete(id);
          this.stats.droppedFrames++;
        }
      }
      this.lastDelivered = pkt.frameId;
      this.stats.completeFrames++;
      return assembled;
    }

    if (this.waitingKey) {
      this.frames.delete(pkt.frameId);
      this._maybeReqKey(nowMs, requestKeyFrame);
      return null;
    }

    const ready = this.drainReady(nowMs, requestKeyFrame);
    if (!ready.length) return null;
    // Оставляем хвост ready[1..] в буфере или отдаём первый кадр (renderer вызывает drainReady следом).
    for (let i = 1; i < ready.length; i++) {
      this.frames.set(ready[i].frameId, {
        frameId: ready[i].frameId,
        fragCnt: 1,
        flags: ready[i].flags,
        captureUs: BigInt(ready[i].captureUs),
        encodedUs: 0n,
        parts: null,
        received: 1,
        totalBytes: ready[i].body.length - 17,
        firstMs: nowMs,
        lastNackMs: 0,
        nackCount: 0,
        complete: true,
        assembled: ready[i],
      });
      this.lastDelivered = ready[0].frameId;
      this.stats.completeFrames--;
    }
    return ready[0];
  }

  tick(nowMs, sendNack, requestKeyFrame) {
    let droppedAny = false;
    for (const [id, entry] of [...this.frames.entries()]) {
      if (entry.complete) continue;
      const age = nowMs - entry.firstMs;
      if (age >= this.dropAfterMs) {
        this.frames.delete(id);
        this.stats.droppedFrames++;
        this.waitingKey = true;
        droppedAny = true;
        continue;
      }
      if (age >= this.nackAfterMs) {
        this._sendMissingFor(entry, nowMs, sendNack);
      }
    }
    if (droppedAny) {
      // Чистим зависимые P-кадры, буферизованные после потерянного кадра.
      for (const [id, entry] of [...this.frames.entries()]) {
        if (entry.complete && (entry.flags & UDP_FLAG_KEY) === 0) {
          this.frames.delete(id);
          this.stats.droppedFrames++;
        }
      }
      this._maybeReqKey(nowMs, requestKeyFrame);
    }
  }
}

module.exports = {
  message, input, readMessages,
  UDP_VIDEO_HEADER, UDP_MAX_PAYLOAD, UDP_FLAG_KEY, UDP_FLAG_HEVC, UDP_FLAG_10BIT,
  parseUdpOffer, buildUdpHello, buildUdpAuthHello, buildUdpNack, parseUdpVideoPacket, UdpReassembler,
};
