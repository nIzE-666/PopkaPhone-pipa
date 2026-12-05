// TCP и SSH передают один и тот же протокол из shell/stream/stream_protocol.h.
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
  if (pkt[0] !== 0x4e || pkt[1] !== 0x55) return null; // 'N','U'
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
  const payload = Buffer.from(pkt.subarray(UDP_VIDEO_HEADER));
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
    this.stats = { rxPackets: 0, completeFrames: 0, nacksSent: 0, droppedFrames: 0 };
  }

  reset() {
    this.frames.clear();
    this.lastDelivered = 0;
    this.lastKeyReqMs = 0;
  }

  onPacket(pkt, nowMs) {
    this.stats.rxPackets++;
    if (pkt.frameId <= this.lastDelivered && this.lastDelivered - pkt.frameId < 0x80000000) {
      return null;
    }
    let entry = this.frames.get(pkt.frameId);
    if (!entry) {
      if (this.frames.size >= this.maxInFlight) {
        const oldestKey = this.frames.keys().next().value;
        this.frames.delete(oldestKey);
        this.stats.droppedFrames++;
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
      };
      this.frames.set(pkt.frameId, entry);
    }
    if (entry.fragCnt !== pkt.fragCnt) return null;
    if (!entry.parts[pkt.fragIdx]) {
      entry.parts[pkt.fragIdx] = pkt.payload;
      entry.received++;
      entry.totalBytes += pkt.payload.length;
    }
    if (entry.received < entry.fragCnt) return null;

    // Сборка в формат тела сообщения T.VIDEO: u64 captureUs + u64 encodedUs + u8 keyFlag + Annex B
    const body = Buffer.allocUnsafe(17 + entry.totalBytes);
    body.writeBigUInt64LE(entry.captureUs, 0);
    body.writeBigUInt64LE(entry.encodedUs, 8);
    body[16] = entry.flags & UDP_FLAG_KEY;
    let off = 17;
    for (let i = 0; i < entry.fragCnt; i++) {
      entry.parts[i].copy(body, off);
      off += entry.parts[i].length;
    }
    this.frames.delete(pkt.frameId);
    for (const id of [...this.frames.keys()]) {
      if (id < pkt.frameId && pkt.frameId - id < 0x80000000) {
        this.frames.delete(id);
        this.stats.droppedFrames++;
      }
    }
    this.lastDelivered = pkt.frameId;
    this.stats.completeFrames++;
    return { body, frameId: pkt.frameId, flags: entry.flags, captureUs: Number(entry.captureUs) };
  }

  tick(nowMs, sendNack, requestKeyFrame) {
    let droppedAny = false;
    for (const [id, entry] of [...this.frames.entries()]) {
      const age = nowMs - entry.firstMs;
      if (age >= this.dropAfterMs) {
        this.frames.delete(id);
        this.stats.droppedFrames++;
        droppedAny = true;
        continue;
      }
      if (age >= this.nackAfterMs && entry.nackCount < this.maxNacks
          && (entry.lastNackMs === 0 || nowMs - entry.lastNackMs >= this.nackRepeatMs)) {
        const missing = [];
        for (let i = 0; i < entry.fragCnt && missing.length < 64; i++) {
          if (!entry.parts[i]) missing.push(i);
        }
        if (missing.length) {
          entry.lastNackMs = nowMs;
          entry.nackCount++;
          this.stats.nacksSent++;
          sendNack(id, missing);
        }
      }
    }
    if (droppedAny && requestKeyFrame && nowMs - this.lastKeyReqMs >= 250) {
      this.lastKeyReqMs = nowMs;
      requestKeyFrame();
    }
  }
}

module.exports = {
  message, input, readMessages,
  UDP_VIDEO_HEADER, UDP_MAX_PAYLOAD, UDP_FLAG_KEY, UDP_FLAG_HEVC, UDP_FLAG_10BIT,
  parseUdpOffer, buildUdpHello, buildUdpNack, parseUdpVideoPacket, UdpReassembler,
};
