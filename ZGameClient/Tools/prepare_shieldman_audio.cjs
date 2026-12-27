'use strict';
/**
 * Register 步兵 attack and run for both forms of 1001, or attack only for knight (1006).
 *
 * Input (read-only):
 *   - SrcTexture/character2/步兵/{attack,run}.wav (48 kHz stereo 16-bit PCM)
 *
 * Output:
 *   - SrcTexture/character2/步兵/animation_source_registered/sfx/attack.wav
 *     (32 kHz mono 16-bit PCM, 600 ms, 38444 bytes, peak aligned to hitTimeMs = 80 ms)
 *   - Same folder, run.wav (24 kHz mono, one stride, footfalls in frames 2 and 5)
 *   - With --heavy, 重装步兵/animation_source_registered/sfx/ (576 ms attack, 664 ms run)
 *   - With --knight, reads 人族重装骑兵/attack.wav and writes 重装骑兵/animation_source_registered/sfx/attack.wav (640 ms, hit at 200 ms)
 *
 * Usage:
 *   node Tools/prepare_shieldman_audio.cjs
 *   node Tools/prepare_shieldman_audio.cjs --check
 *   node Tools/prepare_shieldman_audio.cjs --heavy [--check]
 *   node Tools/prepare_shieldman_audio.cjs --knight [--check]
 */

const fs = require('fs');
const path = require('path');

const PROJECT = path.resolve(__dirname, '..');
const REPO_ROOT = path.resolve(PROJECT, '..', '..', '..');
const CHARACTERS = path.join(REPO_ROOT, 'SrcTexture', 'character2');
const KNIGHT = process.argv.includes('--knight');
const HEAVY = process.argv.includes('--heavy');
if (KNIGHT && HEAVY) throw new Error('Choose --knight or --heavy, not both');
const [name, unit] = KNIGHT ? ['重装骑兵', 'knight'] :
  HEAVY ? ['重装步兵', 'shieldman_v2'] : ['步兵', 'shieldman'];
const MASTER_DIR = path.join(CHARACTERS, KNIGHT ? '人族重装骑兵' : '步兵');
const REGISTERED_DIR = path.join(CHARACTERS, name, 'animation_source_registered', 'sfx');
const ANIM_JSON_PATH = path.join(
  PROJECT,
  'Content',
  'B',
  'battleunits',
  unit,
  'frames137',
  'animation.json'
);

// The blade contact follows the windup of each animation at the original pitch.
const CONTACT_MS = KNIGHT ? 390 : 565;
const ATTACK = KNIGHT
  ? { rate: 32000, gain: 1.48, fadeIn: 12, fadeOut: 16 }
  : { rate: 32000, gain: 1.42, fadeIn: 20, fadeOut: 12 };
const RUN = { rate: 24000, gain: 3, fadeIn: 6, fadeOut: 6 };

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
  const halfLen = 16 * maxRate; // 48 for 2:3 -> 97 taps total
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

function decodeMaster(masterBuf) {
  const decoded = decodeWav16(masterBuf);
  if (decoded.sampleRate !== 48000 || decoded.channels.length !== 2 || decoded.bitsPerSample !== 16) {
    throw new Error('Master WAV must be 48 kHz stereo 16-bit PCM');
  }
  const corr = pearsonCorr(decoded.channels[0], decoded.channels[1]);
  if (!(corr > 0.999)) {
    throw new Error(`Stereo correlation too low: ${corr.toFixed(6)}`);
  }

  const fullMono = new Float64Array(decoded.frameCount);
  let masterPeak = 0;
  let masterPeakIdx = 0;
  for (let i = 0; i < decoded.frameCount; i++) {
    const s = 0.5 * (decoded.channels[0][i] + decoded.channels[1][i]);
    fullMono[i] = s;
    const a = Math.abs(s);
    if (a > masterPeak) {
      masterPeak = a;
      masterPeakIdx = i;
    }
  }
  const masterPeakMs = masterPeakIdx / 48;
  return { fullMono, corr, masterPeakMs };
}

function renderSlice(fullMono, startMs, durationMs, hitTimeMs, { rate, gain, fadeIn, fadeOut }) {
  const startSample = startMs * 48;
  const takeSamples = durationMs * 48;
  if (startSample < 0 || startSample + takeSamples > fullMono.length) {
    throw new Error(`Slice [${startMs}, ${startMs + durationMs}] ms out of range`);
  }
  const slice = fullMono.subarray(startSample, startSample + takeSamples);

  const pcm = resamplePoly(slice, rate, 48000);
  const expectedSamples = Math.round((durationMs * rate) / 1000);
  if (pcm.length !== expectedSamples) {
    throw new Error(`Unexpected resampled length: ${pcm.length} vs ${expectedSamples}`);
  }
  for (let i = 0; i < pcm.length; i++) pcm[i] *= gain;

  // Ease smoothly into the leading air whoosh and cleanly out at tail end
  const fadeInLen = Math.floor((rate * fadeIn) / 1000);
  const fadeOutLen = Math.floor((rate * fadeOut) / 1000);
  for (let i = 0; i < fadeInLen; i++) {
    pcm[i] *= Math.sin(((Math.PI / 2) * i) / (fadeInLen - 1)) ** 2;
  }
  for (let i = 0; i < fadeOutLen; i++) {
    pcm[pcm.length - 1 - i] *= Math.sin(((Math.PI / 2) * i) / (fadeOutLen - 1)) ** 2;
  }

  const outSamples = new Int16Array(pcm.length);
  let outPeak = 0;
  let outPeakIdx = 0;
  let sumSq = 0;
  for (let i = 0; i < pcm.length; i++) {
    const val = Math.max(-32767, Math.min(32767, Math.round(pcm[i])));
    outSamples[i] = val;
    const a = Math.abs(val);
    if (a > outPeak) {
      outPeak = a;
      outPeakIdx = i;
    }
    const norm = val / 32768;
    sumSq += norm * norm;
  }

  const peakMs = (outPeakIdx * 1000) / rate;
  const peakDbfs = 20 * Math.log10(outPeak / 32768);
  const rmsDbfs = 10 * Math.log10(sumSq / outSamples.length);

  if (!(outPeak > 100 && outPeak < 32767)) {
    throw new Error(`Invalid peak level: ${outPeak}`);
  }
  if (!(Math.abs(peakMs - hitTimeMs) < 5)) {
    throw new Error(`Peak misaligned: ${peakMs.toFixed(2)} ms vs hitTimeMs=${hitTimeMs} ms`);
  }

  console.log(`  start=${startMs} ms, peak=${peakMs.toFixed(1)} ms (${peakDbfs.toFixed(1)} dBFS), rms=${rmsDbfs.toFixed(1)} dBFS`);
  return outSamples;
}

function register(action, clip, settings) {
  const check = process.argv.includes('--check');
  const master = fs.readFileSync(path.join(MASTER_DIR, action + '.wav'));
  const { fullMono, corr, masterPeakMs } = decodeMaster(master);
  // FBattleFrames::Read converts each frame to integer milliseconds before summing.
  const frames = clip.durationMs.map(Math.trunc);
  const durationMs = frames.reduce((a, b) => a + b, 0);
  const samples = new Int16Array(durationMs * settings.rate / 1000);
  console.log(`${action}: ${durationMs} ms, ${settings.rate} Hz, mono, corr=${corr.toFixed(6)}`);
  if (action === 'run') {
    const half = HEAVY ? 4 : 3;
    if (!clip.loop || frames.length !== 2 * half) throw new Error('Recheck shieldman run contacts');
    // Base lands in frames 2/5. Heavy lands in frames 1/5, just after the fade-in.
    const contacts = [378, 869];
    const split = frames.slice(0, half).reduce((a, b) => a + b, 0);
    for (const [step, start, end] of [[0, 0, split], [1, split, durationMs]]) {
      const lead = HEAVY ? 16 : frames[step * half];
      const part = renderSlice(fullMono, contacts[step] - lead, end - start, lead, settings);
      samples.set(part, start * settings.rate / 1000);
    }
  } else {
    const [minPeak, maxPeak] = KNIGHT ? [387, 393] : [562, 569];
    if (!(masterPeakMs >= minPeak && masterPeakMs <= maxPeak)) {
      throw new Error(`Recheck transient in replacement master: peak=${masterPeakMs.toFixed(2)} ms`);
    }
    samples.set(renderSlice(fullMono, CONTACT_MS - clip.hitTimeMs, durationMs, clip.hitTimeMs, settings));
  }
  const wavBuf = encodeWav({ sampleRate: settings.rate, channels: 1, samplesInterleaved: samples });
  const file = path.join(REGISTERED_DIR, action + '.wav');
  if (!fs.existsSync(file) || !fs.readFileSync(file).equals(wavBuf)) {
    if (check) throw new Error(`Out of sync: ${file}`);
    fs.mkdirSync(REGISTERED_DIR, { recursive: true });
    fs.writeFileSync(file, wavBuf);
  }
  console.log(`${check ? 'CHECK OK' : 'OK'} ${action}: ${master.length} -> ${wavBuf.length} bytes`);
}

const { actions } = JSON.parse(fs.readFileSync(ANIM_JSON_PATH, 'utf8'));
register('attack', actions.attack, ATTACK);
if (!KNIGHT) register('run', actions.run, RUN);
