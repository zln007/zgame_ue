'use strict';
/**
 * Prepare and register 《闪闪军团》 cartoon-fantasy UI button SFX
 * (warm wood + brass + parchment palette).
 *
 * Outputs (stored outside Content/ to prevent auto-import and UFS duplication):
 *   Masters (48 kHz stereo 16-bit PCM, corr > 0.999):
 *     - SrcTexture/ui/sfx/click.wav
 *     - SrcTexture/ui/sfx/confirm.wav
 *     - SrcTexture/ui/sfx/cancel.wav
 *     - SrcTexture/ui/sfx/card.wav (approved, pre-faded input, never overwritten)
 *   Registered (32 kHz mono 16-bit PCM, Kaiser beta=9 2:3 polyphase):
 *     - SrcTexture/ui/sfx/registered/click.wav   (90 ms,  5804 B, peak ~ -7.5 dBFS, < 6 ms)
 *     - SrcTexture/ui/sfx/registered/confirm.wav (200 ms, 12844 B, peak ~ -6.5 dBFS, < 10 ms)
 *     - SrcTexture/ui/sfx/registered/cancel.wav  (120 ms, 7724 B, peak ~ -8.0 dBFS, < 10 ms)
 *     - SrcTexture/ui/sfx/registered/card.wav    (120 ms, 7724 B, peak ~ -6.8 dBFS, < 10 ms)
 *
 * Usage:
 *   node Tools/prepare_ui_audio.cjs
 *   node Tools/prepare_ui_audio.cjs --check
 */

const fs = require('fs');
const path = require('path');

const PROJECT = path.resolve(__dirname, '..');
const REPO_ROOT = path.resolve(PROJECT, '..', '..', '..');
const SFX_DIR = path.join(REPO_ROOT, 'SrcTexture', 'ui', 'sfx');
const REGISTERED_DIR = path.join(SFX_DIR, 'registered');

const MASTER_RATE = 48000;
const TARGET_RATE = 32000;
const FADE_IN_MS = 1.5;
const FADE_OUT_MS = 8.0;

const CUES = [
  { name: 'click', durationMs: 90, targetPeakDbfs: -7.5, maxPeakMs: 6.0 },
  { name: 'confirm', durationMs: 200, targetPeakDbfs: -6.5, maxPeakMs: 10.0 },
  { name: 'cancel', durationMs: 120, targetPeakDbfs: -8.0, maxPeakMs: 10.0 },
  { name: 'card', durationMs: 120, targetPeakDbfs: -6.8, maxPeakMs: 10.0, preFadedMaster: true },
];

// Deterministic PRNG (Mulberry32)
function createRng(seed) {
  let a = seed >>> 0;
  return function next() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function createGaussian(rng) {
  let spare = null;
  return () => {
    if (spare !== null) {
      const v = spare;
      spare = null;
      return v;
    }
    let u = 0;
    let v = 0;
    while (u === 0) u = rng();
    while (v === 0) v = rng();
    const mag = Math.sqrt(-2.0 * Math.log(u));
    spare = mag * Math.sin(2.0 * Math.PI * v);
    return mag * Math.cos(2.0 * Math.PI * v);
  };
}

function clamp01(v) {
  return v < 0 ? 0 : v > 1 ? 1 : v;
}

function smoothstep(edge0, edge1, x) {
  const t = clamp01((x - edge0) / (edge1 - edge0));
  return t * t * (3 - 2 * t);
}

// Direct Form II Transposed biquad filter
function makeBiquad() {
  let z1 = 0;
  let z2 = 0;
  return {
    bandpass(x, freq, Q, sr) {
      const f = Math.max(20, Math.min(sr * 0.45, freq));
      const w0 = (2 * Math.PI * f) / sr;
      const cosW0 = Math.cos(w0);
      const alpha = Math.sin(w0) / (2 * Math.max(0.2, Q));
      const invA0 = 1 / (1 + alpha);
      const b0 = alpha * invA0;
      const b2 = -b0;
      const a1 = -2 * cosW0 * invA0;
      const a2 = (1 - alpha) * invA0;
      const y = b0 * x + z1;
      z1 = z2 - a1 * y;
      z2 = b2 * x - a2 * y;
      return y;
    },
    highpass(x, freq, Q, sr) {
      const f = Math.max(20, Math.min(sr * 0.45, freq));
      const w0 = (2 * Math.PI * f) / sr;
      const cosW0 = Math.cos(w0);
      const alpha = Math.sin(w0) / (2 * Math.max(0.2, Q));
      const invA0 = 1 / (1 + alpha);
      const b0 = ((1 + cosW0) * 0.5) * invA0;
      const b1 = -(1 + cosW0) * invA0;
      const b2 = b0;
      const a1 = -2 * cosW0 * invA0;
      const a2 = (1 - alpha) * invA0;
      const y = b0 * x + z1;
      z1 = b1 * x - a1 * y + z2;
      z2 = b2 * x - a2 * y;
      return y;
    },
  };
}

// Modified Bessel function of the first kind, order 0 (for Kaiser window)
function besselI0(x) {
  let sum = 1;
  let term = 1;
  const y = (x * x) / 4;
  for (let k = 1; k <= 30; k++) {
    term *= y / (k * k);
    sum += term;
    if (term < sum * 1e-15) break;
  }
  return sum;
}

function sinc(x) {
  if (Math.abs(x) < 1e-12) return 1;
  const px = Math.PI * x;
  return Math.sin(px) / px;
}

// Rational polyphase resampler matching scipy.signal.resample_poly with Kaiser(beta=9)
function resamplePoly(input, up, down, beta = 9) {
  const g = (a, b) => (b === 0 ? a : g(b, a % b));
  const d = g(up, down);
  const u = up / d;
  const dn = down / d;
  const maxRate = Math.max(u, dn);
  const halfLen = 16 * maxRate;
  const ntaps = 2 * halfLen + 1;
  const fc = 1 / maxRate;
  const denom = besselI0(beta);
  const h = new Float64Array(ntaps);
  let sum = 0;
  for (let n = 0; n < ntaps; n++) {
    const k = n - halfLen;
    const x = (2 * n) / (ntaps - 1) - 1;
    const win = besselI0(beta * Math.sqrt(Math.max(0, 1 - x * x))) / denom;
    const val = fc * sinc(k * fc) * win;
    h[n] = val;
    sum += val;
  }
  const scale = u / sum;
  for (let n = 0; n < ntaps; n++) h[n] *= scale;

  const outLen = Math.ceil((input.length * u) / dn);
  const output = new Float64Array(outLen);
  for (let m = 0; m < outLen; m++) {
    const pos = m * dn;
    const offset = pos + halfLen;
    let acc = 0;
    let p = offset % u;
    if (p < 0) p += u;
    for (let tap = p; tap < ntaps; tap += u) {
      const idx = (offset - tap) / u;
      if (idx >= 0 && idx < input.length) {
        acc += h[tap] * input[idx];
      }
    }
    output[m] = acc;
  }
  return output;
}

function pearsonCorr(left, right) {
  const n = left.length;
  let meanL = 0;
  let meanR = 0;
  for (let i = 0; i < n; i++) {
    meanL += left[i];
    meanR += right[i];
  }
  meanL /= n;
  meanR /= n;
  let num = 0;
  let denL = 0;
  let denR = 0;
  for (let i = 0; i < n; i++) {
    const dl = left[i] - meanL;
    const dr = right[i] - meanR;
    num += dl * dr;
    denL += dl * dl;
    denR += dr * dr;
  }
  return num / Math.sqrt(denL * denR);
}

function encodeWav({ sampleRate, channels, samplesInterleaved }) {
  const bytesPerSample = 2;
  const dataSize = samplesInterleaved.length * bytesPerSample;
  const buf = Buffer.alloc(44 + dataSize);
  buf.write('RIFF', 0, 'ascii');
  buf.writeUInt32LE(36 + dataSize, 4);
  buf.write('WAVE', 8, 'ascii');
  buf.write('fmt ', 12, 'ascii');
  buf.writeUInt32LE(16, 16);
  buf.writeUInt16LE(1, 20);
  buf.writeUInt16LE(channels, 22);
  buf.writeUInt32LE(sampleRate, 24);
  buf.writeUInt32LE(sampleRate * channels * bytesPerSample, 28);
  buf.writeUInt16LE(channels * bytesPerSample, 32);
  buf.writeUInt16LE(16, 34);
  buf.write('data', 36, 'ascii');
  buf.writeUInt32LE(dataSize, 40);
  for (let i = 0; i < samplesInterleaved.length; i++) {
    buf.writeInt16LE(samplesInterleaved[i], 44 + i * 2);
  }
  return buf;
}

function decodeWav16(buf) {
  if (buf.toString('ascii', 0, 4) !== 'RIFF' || buf.toString('ascii', 8, 12) !== 'WAVE') {
    throw new Error('Not a valid RIFF/WAVE file');
  }
  let off = 12;
  let fmt = null;
  let dataOff = -1;
  let dataLen = 0;
  while (off + 8 <= buf.length) {
    const id = buf.toString('ascii', off, off + 4);
    const sz = buf.readUInt32LE(off + 4);
    if (id === 'fmt ') {
      fmt = {
        audioFormat: buf.readUInt16LE(off + 8),
        channels: buf.readUInt16LE(off + 10),
        sampleRate: buf.readUInt32LE(off + 12),
        bitsPerSample: buf.readUInt16LE(off + 22),
      };
    } else if (id === 'data') {
      dataOff = off + 8;
      dataLen = sz;
    }
    off += 8 + sz + (sz & 1);
  }
  if (!fmt || dataOff < 0) throw new Error('Incomplete WAV headers');
  if (fmt.audioFormat !== 1 || fmt.bitsPerSample !== 16) {
    throw new Error(`Expected 16-bit PCM WAV, got format=${fmt.audioFormat} bits=${fmt.bitsPerSample}`);
  }
  const frameCount = dataLen / (2 * fmt.channels);
  const channels = Array.from({ length: fmt.channels }, () => new Float64Array(frameCount));
  for (let i = 0; i < frameCount; i++) {
    for (let c = 0; c < fmt.channels; c++) {
      channels[c][i] = buf.readInt16LE(dataOff + (i * fmt.channels + c) * 2);
    }
  }
  return { ...fmt, channels, frameCount };
}

function finalizeMaster(dry, sr) {
  const n = dry.length;
  // Subtle matched room sheen (high correlation > 0.999)
  const tapL = [
    { ms: 4.2, g: 0.018 },
    { ms: 9.1, g: -0.011 },
  ];
  const tapR = [
    { ms: 4.4, g: 0.017 },
    { ms: 9.5, g: -0.010 },
  ];

  const left = new Float64Array(n);
  const right = new Float64Array(n);
  let maxAbs = 0;

  for (let i = 0; i < n; i++) {
    let wetL = 0;
    let wetR = 0;
    for (let k = 0; k < tapL.length; k++) {
      const dL = Math.round((tapL[k].ms * sr) / 1000);
      const dR = Math.round((tapR[k].ms * sr) / 1000);
      if (i >= dL) wetL += dry[i - dL] * tapL[k].g;
      if (i >= dR) wetR += dry[i - dR] * tapR[k].g;
    }
    const sL = Math.tanh((dry[i] + wetL) * 1.12);
    const sR = Math.tanh((dry[i] * 0.999 + wetR) * 1.12);
    left[i] = sL;
    right[i] = sR;
    const a = Math.max(Math.abs(sL), Math.abs(sR));
    if (a > maxAbs) maxAbs = a;
  }

  const masterFadeIn = Math.round((1.0 * sr) / 1000);
  const masterFadeOut = Math.round((5.0 * sr) / 1000);
  const peakLinear = Math.pow(10, -2.5 / 20);
  const scale = peakLinear / maxAbs;
  const interleaved = new Int16Array(n * 2);

  for (let i = 0; i < n; i++) {
    let env = 1;
    if (i < masterFadeIn) env = Math.sin((Math.PI * 0.5 * i) / masterFadeIn) ** 2;
    else if (i >= n - masterFadeOut) env = Math.sin((Math.PI * 0.5 * (n - 1 - i)) / masterFadeOut) ** 2;
    interleaved[i * 2] = Math.max(-32767, Math.min(32767, Math.round(left[i] * scale * env * 32767)));
    interleaved[i * 2 + 1] = Math.max(-32767, Math.min(32767, Math.round(right[i] * scale * env * 32767)));
  }

  return encodeWav({ sampleRate: sr, channels: 2, samplesInterleaved: interleaved });
}

// 1. click: crisp warm wooden button knock + subtle brass latch glint (90 ms, peak ~ 2.5 ms)
function synthesizeClick(durationMs) {
  const n = (MASTER_RATE * durationMs) / 1000;
  const dry = new Float64Array(n);
  const rng = createRng(0x55490001);
  const gauss = createGaussian(rng);
  const bpSnap = makeBiquad();
  const bpEdge = makeBiquad();

  let p1 = 0, p2 = 0, p3 = 0, pb1 = 0, pb2 = 0;
  for (let i = 0; i < n; i++) {
    const t = i / MASTER_RATE;
    const tMs = t * 1000;

    // Initial wooden latch transient peaking near 2.4 ms
    const attack = smoothstep(0.0, 2.0, tMs);
    const snapEnv = attack * Math.exp(-Math.max(0, tMs - 2.0) / 3.2);
    const edgeEnv = attack * Math.exp(-Math.max(0, tMs - 1.8) / 1.8);
    const noiseSnap = bpSnap.bandpass(gauss(), 2800, 1.35, MASTER_RATE) * snapEnv * 1.15;
    const noiseEdge = bpEdge.bandpass(gauss(), 4100, 1.6, MASTER_RATE) * edgeEnv * 0.55;

    // Warm wooden cavity modes (380 / 680 / 1140 Hz) with slight pitch drop
    const drop = 1.0 + 0.14 * Math.exp(-t / 0.011);
    p1 += (2 * Math.PI * 380 * drop) / MASTER_RATE;
    p2 += (2 * Math.PI * 680 * drop) / MASTER_RATE;
    p3 += (2 * Math.PI * 1140 * drop) / MASTER_RATE;
    const wood =
      attack *
      (Math.sin(p1) * Math.exp(-t / 0.024) * 0.52 +
       Math.sin(p2) * Math.exp(-t / 0.018) * 0.38 +
       Math.sin(p3) * Math.exp(-t / 0.012) * 0.22);

    // Subtle brass latch overtones (3150 / 4680 Hz)
    pb1 += (2 * Math.PI * 3150) / MASTER_RATE;
    pb2 += (2 * Math.PI * 4680) / MASTER_RATE;
    const brass =
      smoothstep(0.4, 2.2, tMs) *
      (Math.sin(pb1) * Math.exp(-t / 0.016) * 0.13 +
       Math.sin(pb2) * Math.exp(-t / 0.011) * 0.07);

    dry[i] = noiseSnap + noiseEdge + wood + brass;
  }
  return finalizeMaster(dry, MASTER_RATE);
}

// 2. confirm: solid wooden press + warm ascending fifth brass/celesta chime D5->A5 (200 ms, peak ~ 4 ms)
function synthesizeConfirm(durationMs) {
  const n = (MASTER_RATE * durationMs) / 1000;
  const dry = new Float64Array(n);
  const rng = createRng(0x55490002);
  const gauss = createGaussian(rng);
  const bpWood = makeBiquad();
  const bpBrass = makeBiquad();

  let pw1 = 0, pw2 = 0;
  let pd1 = 0, pd2 = 0, pd3 = 0;
  let pa1 = 0, pa2 = 0, pa3 = 0;

  for (let i = 0; i < n; i++) {
    const t = i / MASTER_RATE;
    const tMs = t * 1000;

    // Firm wooden press transient peaking at ~3.5 ms
    const pressIn = smoothstep(0.0, 2.6, tMs);
    const pressEnv = pressIn * Math.exp(-Math.max(0, tMs - 2.6) / 4.2);
    const knock =
      bpWood.bandpass(gauss(), 2400, 1.1, MASTER_RATE) * pressEnv * 1.15 +
      bpBrass.bandpass(gauss(), 4300, 1.8, MASTER_RATE) * pressEnv * 0.45;

    const wDrop = 1.0 + 0.16 * Math.exp(-t / 0.014);
    pw1 += (2 * Math.PI * 305 * wDrop) / MASTER_RATE;
    pw2 += (2 * Math.PI * 620 * wDrop) / MASTER_RATE;
    const woodBody =
      pressIn *
      (Math.sin(pw1) * Math.exp(-t / 0.028) * 0.46 +
       Math.sin(pw2) * Math.exp(-t / 0.019) * 0.24);

    // Note 1: D5 (587.33 Hz) warm brass/celesta starting softly right at press
    const dEnv = smoothstep(0.5, 4.5, tMs) * Math.exp(-t / 0.068);
    pd1 += (2 * Math.PI * 587.33) / MASTER_RATE;
    pd2 += (2 * Math.PI * 1174.66) / MASTER_RATE;
    pd3 += (2 * Math.PI * 1761.99) / MASTER_RATE;
    const noteD =
      dEnv *
      (Math.sin(pd1) * 0.34 +
       Math.sin(pd2) * Math.exp(-t / 0.045) * 0.14 +
       Math.sin(pd3) * Math.exp(-t / 0.030) * 0.05);

    // Note 2: A5 (880.00 Hz) bright fifth arriving at 48 ms
    let noteA = 0;
    const t2Ms = tMs - 48.0;
    if (t2Ms >= 0) {
      const t2 = t2Ms / 1000;
      const aEnv = smoothstep(0.0, 5.0, t2Ms) * Math.exp(-t2 / 0.068);
      pa1 += (2 * Math.PI * 880.0) / MASTER_RATE;
      pa2 += (2 * Math.PI * 1760.0) / MASTER_RATE;
      pa3 += (2 * Math.PI * 2640.0) / MASTER_RATE;
      noteA =
        aEnv *
        (Math.sin(pa1) * 0.36 +
         Math.sin(pa2) * Math.exp(-t2 / 0.042) * 0.15 +
         Math.sin(pa3) * Math.exp(-t2 / 0.025) * 0.05);
    }

    dry[i] = knock + woodBody + noteD + noteA;
  }
  return finalizeMaster(dry, MASTER_RATE);
}

// 3. cancel: softer descending two-step wooden settle 460 -> 310 Hz + 210 Hz low cavity (120 ms, peak ~ 4 ms)
function synthesizeCancel(durationMs) {
  const n = (MASTER_RATE * durationMs) / 1000;
  const dry = new Float64Array(n);
  const rng = createRng(0x55490003);
  const gauss = createGaussian(rng);
  const bpSoft = makeBiquad();

  let ph1 = 0, ph2 = 0, phLow = 0;
  for (let i = 0; i < n; i++) {
    const t = i / MASTER_RATE;
    const tMs = t * 1000;

    // Gentle muted wooden tap peaking ~3.6 ms
    const tapIn = smoothstep(0.0, 2.8, tMs);
    const tapEnv = tapIn * Math.exp(-Math.max(0, tMs - 2.8) / 4.5);
    const tapNoise = bpSoft.bandpass(gauss(), 1350, 1.05, MASTER_RATE) * tapEnv * 0.72;

    // Step 1: 460 Hz wooden knock settling quickly
    const s1Env = smoothstep(0.5, 3.6, tMs) * Math.exp(-t / 0.032);
    ph1 += (2 * Math.PI * (460 - 30 * smoothstep(0, 32, tMs))) / MASTER_RATE;
    const step1 = Math.sin(ph1) * s1Env * 0.62;

    // Step 2: 310 Hz lower return tone starting around 28 ms
    let step2 = 0;
    const t2Ms = tMs - 28.0;
    if (t2Ms >= 0) {
      const t2 = t2Ms / 1000;
      const s2Env = smoothstep(0.0, 4.5, t2Ms) * Math.exp(-t2 / 0.036);
      ph2 += (2 * Math.PI * (310 - 18 * smoothstep(0, 50, t2Ms))) / MASTER_RATE;
      step2 = Math.sin(ph2) * s2Env * 0.48;
    }

    // Soft 210 Hz bottom wooden body cavity
    phLow += (2 * Math.PI * 210) / MASTER_RATE;
    const cavity = tapIn * Math.sin(phLow) * Math.exp(-t / 0.040) * 0.34;

    dry[i] = tapNoise + step1 + step2 + cavity;
  }
  return finalizeMaster(dry, MASTER_RATE);
}

function synthesizeMaster(name, durationMs) {
  switch (name) {
    case 'click': return synthesizeClick(durationMs);
    case 'confirm': return synthesizeConfirm(durationMs);
    case 'cancel': return synthesizeCancel(durationMs);
    default: throw new Error(`Unknown cue: ${name}`);
  }
}

function renderRegisteredFromMaster(masterBuf, cue) {
  const decoded = decodeWav16(masterBuf);
  if (decoded.sampleRate !== MASTER_RATE || decoded.channels.length !== 2 || decoded.bitsPerSample !== 16) {
    throw new Error(`${cue.name}: Master WAV must be 48 kHz stereo 16-bit PCM`);
  }
  const corr = pearsonCorr(decoded.channels[0], decoded.channels[1]);
  if (!(corr > 0.999)) {
    throw new Error(`${cue.name}: Stereo correlation too low: ${corr.toFixed(6)}`);
  }

  const expectedMasterFrames = (cue.durationMs * MASTER_RATE) / 1000;
  if (decoded.frameCount !== expectedMasterFrames) {
    throw new Error(`${cue.name}: Master length ${decoded.frameCount} != ${expectedMasterFrames}`);
  }

  const mono = new Float64Array(decoded.frameCount);
  for (let i = 0; i < decoded.frameCount; i++) {
    mono[i] = 0.5 * (decoded.channels[0][i] + decoded.channels[1][i]);
  }

  // Downsample 48 kHz -> 32 kHz (2:3 polyphase, Kaiser beta=9)
  const pcm = resamplePoly(mono, 2, 3, 9);
  const expectedSamples = Math.round((cue.durationMs * TARGET_RATE) / 1000);
  if (pcm.length !== expectedSamples) {
    throw new Error(`${cue.name}: Unexpected resampled length ${pcm.length} vs ${expectedSamples}`);
  }

  // Short 1.5 ms sin^2 fade-in preserves transient; 8 ms sin^2 fade-out prevents clicks
  const fadeInLen = cue.preFadedMaster ? 0 : Math.floor((TARGET_RATE * FADE_IN_MS) / 1000);
  const fadeOutLen = cue.preFadedMaster ? 0 : Math.floor((TARGET_RATE * FADE_OUT_MS) / 1000);
  for (let i = 0; i < fadeInLen; i++) {
    pcm[i] *= Math.sin(((Math.PI * 0.5) * i) / (fadeInLen - 1)) ** 2;
  }
  for (let i = 0; i < fadeOutLen; i++) {
    pcm[pcm.length - 1 - i] *= Math.sin(((Math.PI * 0.5) * i) / (fadeOutLen - 1)) ** 2;
  }

  let peak = 0;
  for (let i = 0; i < pcm.length; i++) {
    const a = Math.abs(pcm[i]);
    if (a > peak) peak = a;
  }
  const targetPeak = Math.pow(10, cue.targetPeakDbfs / 20) * 32768;
  const gain = targetPeak / peak;

  const outSamples = new Int16Array(pcm.length);
  let outPeak = 0;
  let outPeakIdx = 0;
  let sumSq = 0;
  for (let i = 0; i < pcm.length; i++) {
    const val = Math.max(-32767, Math.min(32767, Math.round(pcm[i] * gain)));
    outSamples[i] = val;
    const a = Math.abs(val);
    if (a > outPeak) {
      outPeak = a;
      outPeakIdx = i;
    }
    const norm = val / 32768;
    sumSq += norm * norm;
  }

  const peakMs = (outPeakIdx * 1000) / TARGET_RATE;
  const peakDbfs = 20 * Math.log10(outPeak / 32768);
  const rmsDbfs = 10 * Math.log10(sumSq / outSamples.length);

  if (!(outPeak > 100 && outPeak < 32767)) {
    throw new Error(`${cue.name}: Invalid peak level ${outPeak}`);
  }
  if (Math.abs(peakDbfs - cue.targetPeakDbfs) > 0.3) {
    throw new Error(`${cue.name}: Peak dBFS ${peakDbfs.toFixed(2)} != ${cue.targetPeakDbfs}`);
  }
  if (!(peakMs < cue.maxPeakMs)) {
    throw new Error(`${cue.name}: Peak transient too late: ${peakMs.toFixed(2)} ms >= ${cue.maxPeakMs} ms`);
  }

  const wavBuf = encodeWav({
    sampleRate: TARGET_RATE,
    channels: 1,
    samplesInterleaved: outSamples,
  });
  if (wavBuf.length !== 44 + expectedSamples * 2) {
    throw new Error(`${cue.name}: Unexpected WAV byte size ${wavBuf.length}`);
  }

  return { wavBuf, corr, peakMs, peakDbfs, rmsDbfs };
}

function writeIfChanged(filePath, buf) {
  if (fs.existsSync(filePath) && fs.readFileSync(filePath).equals(buf)) {
    return false;
  }
  fs.writeFileSync(filePath, buf);
  return true;
}

function main() {
  const check = process.argv.includes('--check');
  let totalMaster = 0;
  let totalReg = 0;

  for (const cue of CUES) {
    const masterPath = path.join(SFX_DIR, `${cue.name}.wav`);
    const regPath = path.join(REGISTERED_DIR, `${cue.name}.wav`);

    if (check) {
      if (!fs.existsSync(masterPath)) throw new Error(`Missing master WAV: ${masterPath}`);
      if (!fs.existsSync(regPath)) throw new Error(`Missing registered WAV: ${regPath}`);
      const masterBuf = fs.readFileSync(masterPath);
      const res = renderRegisteredFromMaster(masterBuf, cue);
      const diskBuf = fs.readFileSync(regPath);
      if (!diskBuf.equals(res.wavBuf)) {
        throw new Error(`Out of sync: ${regPath}`);
      }
      totalMaster += masterBuf.length;
      totalReg += res.wavBuf.length;
      console.log(
        `CHECK OK ${cue.name}: ${cue.durationMs} ms, ${TARGET_RATE} Hz, mono, ` +
          `corr=${res.corr.toFixed(6)}, peak=${res.peakMs.toFixed(1)} ms (${res.peakDbfs.toFixed(1)} dBFS), ` +
          `rms=${res.rmsDbfs.toFixed(1)} dBFS, ${masterBuf.length} -> ${res.wavBuf.length} B`
      );
    } else {
      const masterBuf = cue.preFadedMaster
        ? fs.readFileSync(masterPath)
        : synthesizeMaster(cue.name, cue.durationMs);
      const res = renderRegisteredFromMaster(masterBuf, cue);
      fs.mkdirSync(SFX_DIR, { recursive: true });
      fs.mkdirSync(REGISTERED_DIR, { recursive: true });
      if (!cue.preFadedMaster) writeIfChanged(masterPath, masterBuf);
      writeIfChanged(regPath, res.wavBuf);
      totalMaster += masterBuf.length;
      totalReg += res.wavBuf.length;
      console.log(
        `${cue.name}: ${cue.durationMs} ms, ${TARGET_RATE} Hz, mono, ` +
          `corr=${res.corr.toFixed(6)}, peak=${res.peakMs.toFixed(1)} ms (${res.peakDbfs.toFixed(1)} dBFS), ` +
          `rms=${res.rmsDbfs.toFixed(1)} dBFS, ${masterBuf.length} -> ${res.wavBuf.length} B`
      );
    }
  }

  console.log(
    `${check ? 'CHECK OK ' : ''}total: ${totalMaster} -> ${totalReg} bytes ` +
      `(${((1 - totalReg / totalMaster) * 100).toFixed(2)}% saved)`
  );
}

main();
