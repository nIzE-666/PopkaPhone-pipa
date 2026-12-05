const AVC_CODEC = 'avc1.42E033';
const HEVC_CODEC = 'hev1.1.6.L156.B0';     // Main (8-bit), уровень 5.2 (docs/STREAM.md)
const HEVC10_CODEC = 'hev1.2.4.L156.B0';   // Main 10 (10-bit), уровень 5.2
const isHevc = (codec) => /^(hvc1|hev1|hevc)(\.|$)/i.test(codec || '');
const isHevc10 = (codec) => /^(hvc1|hev1)\.2(\.|$)/i.test(codec || '');
const hex = (value) => value.toString(16).toUpperCase().padStart(2, '0');

// Извлекает первые maxBytes байт RBSP из Annex B NAL-юнита (снимая байты эмуляции 00 00 03).
function readRbsp(data, start, maxBytes) {
  const out = [];
  let zeros = 0;
  for (let i = start; i < data.length && out.length < maxBytes; i++) {
    const b = data[i];
    if (zeros >= 2) {
      if (b === 3) {
        zeros = 0;
        continue;
      }
      if (b === 1 || b === 0) break;   // следующий стартовый код
    }
    out.push(b);
    zeros = b === 0 ? zeros + 1 : 0;
  }
  return out;
}

// Читает general_profile_idc (1 = Main, 2 = Main 10) из profile_tier_level в RBSP VPS/SPS.
function hevcProfileIdc(rbsp, ptlOffset) {
  if (rbsp.length <= ptlOffset) return 0;
  const profileIdc = rbsp[ptlOffset] & 0x1f;
  if (profileIdc !== 0) return profileIdc;
  // Если general_profile_idc == 0, проверяем general_profile_compatibility_flag[1..2] в следующем байте.
  if (rbsp.length > ptlOffset + 1) {
    const compat = rbsp[ptlOffset + 1];
    if ((compat & 0x20) && !(compat & 0x40)) return 2;
    if (compat & 0x40) return 1;
  }
  return 0;
}

function annexBCodec(data, advertised) {
  if (data) {
    // Определяем кодек по NAL в Annex B (3- или 4-байтовый стартовый код) раньше advertised:
    // после Want устройство может переключить кодер или профиль (Main 8-bit ↔ Main 10) без повторного Hello.
    let hevcFallback = null;
    for (let i = 0; i + 4 < data.length; i++) {
      if (data[i] !== 0 || data[i + 1] !== 0 || data[i + 2] !== 1) continue;
      const b0 = data[i + 3];
      const b1 = data[i + 4];
      const hevcType = (b0 >> 1) & 0x3f;
      if ((b0 & 0x81) === 0 && (hevcType === 32 || hevcType === 33) && (b1 & 0x07) >= 1) {
        if (hevcType === 33) {
          // HEVC SPS: 1 байт заголовка (vps_id + max_sub_layers + temporal_id_nesting), затем profile_tier_level.
          const rbsp = readRbsp(data, i + 5, 4);
          const profileIdc = hevcProfileIdc(rbsp, 1);
          if (profileIdc === 2) return HEVC10_CODEC;
          if (profileIdc === 1) return HEVC_CODEC;
          return isHevc10(advertised) ? HEVC10_CODEC : HEVC_CODEC;
        }
        // HEVC VPS: 2 байта заголовка + 2 байта reserved 0xffff, затем profile_tier_level; продолжаем искать SPS.
        const rbsp = readRbsp(data, i + 5, 7);
        const profileIdc = hevcProfileIdc(rbsp, 4);
        hevcFallback = profileIdc === 2 ? HEVC10_CODEC
          : profileIdc === 1 ? HEVC_CODEC
          : (isHevc10(advertised) ? HEVC10_CODEC : HEVC_CODEC);
      }
      if ((b0 & 0x1f) === 7 && i + 6 < data.length)
        return 'avc1.' + hex(b1) + hex(data[i + 5]) + hex(data[i + 6]);
    }
    if (hevcFallback) return hevcFallback;
  }
  if (isHevc10(advertised)) return HEVC10_CODEC;
  if (isHevc(advertised)) return HEVC_CODEC;
  return advertised || AVC_CODEC;
}

function decoderConfig(codec, frame, hardwareAcceleration = 'prefer-hardware') {
  const config = {
    codec,
    optimizeForLatency: true,
    hardwareAcceleration,
    // Annex B: параметры кодека идут с опорным кадром. Цвет и диапазон синхронизируются с Hello (nv12_pack.cpp).
    colorSpace: {
      primaries: 'bt709',
      transfer: 'iec61966-2-1',
      matrix: 'bt709',
      fullRange: Boolean(frame?.fullRange),
    },
  };
  if (frame?.width > 0 && frame?.height > 0) {
    config.codedWidth = frame.width;
    config.codedHeight = frame.height;
  }
  return config;
}

async function windowsCodec(VideoDecoder) {
  try {
    // Проверяем HEVC для рабочего разрешения планшета (1440×900 / 1920×1200) с аппаратным ускорением.
    const { supported } = await VideoDecoder.isConfigSupported(decoderConfig(HEVC_CODEC, { width: 1920, height: 1200 }));
    if (supported) return 'hevc';
  } catch {}
  return 'h264';
}

async function checkHevc10Support(VideoDecoder, frame = { width: 2880, height: 1800 }) {
  try {
    if (!VideoDecoder || typeof VideoDecoder.isConfigSupported !== 'function') return false;
    const { supported } = await VideoDecoder.isConfigSupported(
      decoderConfig(HEVC10_CODEC, frame, 'prefer-hardware'),
    );
    return Boolean(supported);
  } catch {
    return false;
  }
}

module.exports = {
  AVC_CODEC,
  HEVC_CODEC,
  HEVC10_CODEC,
  isHevc,
  isHevc10,
  annexBCodec,
  decoderConfig,
  windowsCodec,
  checkHevc10Support,
};
