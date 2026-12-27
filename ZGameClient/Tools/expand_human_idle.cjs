// Upgrade idle frames for the 14 human appearances without raw idle video.
//   4A (2 units): Single-master smooth sinusoidal breathing warp
//      - shieldman (12 frames, 1200ms) -> SrcTexture/character2/人族盾兵/idle_0001..0012.png
//      - archer    (12 frames, 1200ms) -> ArtSource/battleunits/archer/{,hd3/}idle/1..12.png
//   4B (6 units): Articulated master rigs from card_art/poses.cjs (with IoU+MAE gate;
//      auto-falls back to 4C optical-flow in-betweening if appearance doesn't match)
//      - shieldman_v2, archer_v2, monk, monk_v2, archmage, archmage_v2
//   4C (6 units): Bidirectional dense optical-flow in-betweening (keyframe + crisp midpoint)
//      - pikeman, pikeman_v2, knight, knight_v2 (from HD masters -> idle_12/ + ArtSource)
//      - deathsworn, deathsworn_v2 (from approved ArtSource 1x idle -> preserves foot line y=72)
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname, 'card_art')]}));
const {rigs, poses} = require('./card_art/poses.cjs');

const project = path.resolve(__dirname, '..');
const repoRoot = path.resolve(project, '../../..');
const artRoot = path.join(project, 'ArtSource/battleunits');
process.chdir(repoRoot);
const python = process.env.ZGAME_PYTHON || 'python';
const flowScript = path.join(__dirname, 'interp_rgba_flow.py');
const only = process.argv.slice(2).filter(s => !s.startsWith('--'));
const wanted = dir => !only.length || only.includes(dir);

const sum = xs => xs.reduce((a, b) => a + b, 0);
const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
const smoothstep = (e0, e1, x) => {
  const t = clamp((x - e0) / (e1 - e0), 0, 1);
  return t * t * (3 - 2 * t);
};
function distributeMs(total, count) {
  const out = [];
  let prev = 0;
  for (let i = 1; i <= count; i++) {
    const next = Math.round(i * total / count);
    out.push(next - prev);
    prev = next;
  }
  return out;
}
function splitDurations(durs) {
  const out = [];
  for (const d of durs) {
    const a = Math.floor(d / 2);
    out.push(a, d - a);
  }
  return out;
}
function alphaBounds(data, w, h, thresh = 1) {
  let l = w, t = h, r = 0, b = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    if (data[(y * w + x) * 4 + 3] >= thresh) {
      if (x < l) l = x; if (x >= r) r = x + 1;
      if (y < t) t = y; if (y >= b) b = y + 1;
    }
  }
  assert(r > l && b > t, 'Empty frame');
  return [l, t, r, b];
}
function padBox([l, t, r, b], W, H, pad = 1) {
  return [Math.max(0, l - pad), Math.max(0, t - pad), Math.min(W, r + pad), Math.min(H, b + pad)];
}
function clearPngs(dir) {
  fs.mkdirSync(dir, {recursive: true});
  for (const f of fs.readdirSync(dir)) if (/^\d+\.png$/.test(f)) fs.unlinkSync(path.join(dir, f));
}
function bilinearSample(src, w, h, sx, sy) {
  const x = clamp(sx, 0, w - 1.001), y = clamp(sy, 0, h - 1.001);
  const x0 = Math.floor(x), y0 = Math.floor(y);
  const x1 = Math.min(x0 + 1, w - 1), y1 = Math.min(y0 + 1, h - 1);
  const fx = x - x0, fy = y - y0;
  const w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
  const i00 = (y0 * w + x0) * 4, i10 = (y0 * w + x1) * 4, i01 = (y1 * w + x0) * 4, i11 = (y1 * w + x1) * 4;
  // Premultiplied interpolation
  const a00 = src[i00 + 3] / 255, a10 = src[i10 + 3] / 255, a01 = src[i01 + 3] / 255, a11 = src[i11 + 3] / 255;
  const a = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
  if (a < 1 / 512) return [0, 0, 0, 0];
  const r = (src[i00]*a00*w00 + src[i10]*a10*w10 + src[i01]*a01*w01 + src[i11]*a11*w11) / a;
  const g = (src[i00+1]*a00*w00 + src[i10+1]*a10*w10 + src[i01+1]*a01*w01 + src[i11+1]*a11*w11) / a;
  const b = (src[i00+2]*a00*w00 + src[i10+2]*a10*w10 + src[i01+2]*a01*w01 + src[i11+2]*a11*w11) / a;
  return [Math.round(clamp(r, 0, 255)), Math.round(clamp(g, 0, 255)), Math.round(clamp(b, 0, 255)), Math.round(clamp(a * 255, 0, 255))];
}

// ---------------------------------------------------------------------------
// 4A.1: shieldman (1001 步兵) — smooth sinusoidal breathing on 1024x1024 master
// ---------------------------------------------------------------------------
async function expandShieldman() {
  const dir = path.join(repoRoot, 'SrcTexture/character2/人族盾兵');
  const baseFile = path.join(dir, 'idle_0001.png');
  const origBytes = fs.readFileSync(baseFile);
  const {data: src, info: {width: w, height: h}} = await sharp(origBytes).ensureAlpha().raw().toBuffer({resolveWithObject: true});
  assert.deepEqual([w, h], [1024, 1024]);
  const count = 12;
  const times = Array(count).fill(100);
  // Smooth C∞ periodic curve through [0, -7, 0, +5.5] matching measured idle_0001..0004
  const names = [];
  for (let i = 0; i < count; i++) {
    const name = `idle_${String(i + 1).padStart(4, '0')}.png`;
    names.push(name);
    if (i === 0) continue; // keep idle_0001.png byte-identical
    const t = 2 * Math.PI * i / count;
    const amp = -6.25 * Math.sin(t) + 0.75 * (Math.cos(2 * t) - 1) / 2;
    const dst = Buffer.alloc(w * h * 4);
    for (let y = 0; y < h; y++) {
      // Top rigid up to y=360, smooth transition 360..760, feet planted >= 760
      const weight = 1 - smoothstep(360, 760, y);
      const sy = y - amp * weight;
      for (let x = 0; x < w; x++) {
        const [r, g, b, a] = bilinearSample(src, w, h, x, sy);
        const o = (y * w + x) * 4;
        dst[o] = r; dst[o+1] = g; dst[o+2] = b; dst[o+3] = a;
      }
    }
    const png = await sharp(dst, {raw: {width: w, height: h, channels: 4}}).png({compressionLevel: 9}).toBuffer();
    fs.writeFileSync(path.join(dir, name), png);
  }
  const idleJsonPath = path.join(dir, 'idle.json');
  const idleJson = JSON.parse(fs.readFileSync(idleJsonPath, 'utf8'));
  idleJson.frame_count = count;
  idleJson.duration_ms_per_frame = times;
  idleJson.loop_duration_ms = sum(times);
  idleJson.frame_order = names;
  fs.writeFileSync(idleJsonPath, JSON.stringify(idleJson, null, 2) + '\n');

  const animPath = path.join(artRoot, 'shieldman/animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  anim.actions.idle = {
    ...anim.actions.idle,
    frameCount: count,
    frames: names.map((_, i) => (i + 1) + '.png'),
    durationMs: times,
    loop: true,
  };
  fs.writeFileSync(animPath, JSON.stringify(anim, null, 2) + '\n');
  console.log('shieldman: wrote 12 frames (1200ms) from idle_0001.png breathing warp');
}

// ---------------------------------------------------------------------------
// 4A.2: archer (1003 弓兵) — smooth sinusoidal breathing from archer master
// ---------------------------------------------------------------------------
async function expandArcher() {
  const stillFile = path.join(repoRoot, 'outputs/弓兵_站立_握弓修正版_预览.png');
  const altStill = path.join(repoRoot, 'SrcTexture/demo/人族弓兵/弓兵_站立_握弓定稿.png');
  const master = fs.existsSync(stillFile) ? stillFile : altStill;
  const {data: src, info: {width: w, height: h}} = await sharp(master).ensureAlpha().raw().toBuffer({resolveWithObject: true});
  const animPath = path.join(artRoot, 'archer/animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  const idleArt = anim.actions.idle;
  const [cw, ch] = idleArt.sourceCanvas || [76, 76];
  const origin = idleArt.canvasOrigin || [0, 0];
  const count = 12;
  const times = Array(count).fill(100);
  // Same exact transform as export_battle_hd.cjs for archer idle
  const [rx, ry, k] = [100, 84, 862 / 76];
  // Original breath was [0, -0.4, -0.84, -0.4, 0, 0.26]
  const breaths = Array.from({length: count}, (_, i) => {
    const t = 2 * Math.PI * i / count;
    return -0.55 * Math.sin(t) + 0.29 * (Math.cos(2 * t) - 1) / 2;
  });

  // First verify alignment of frame 0 against existing archer/hd3/idle/1.png
  async function renderArcher(breath, density) {
    const W = cw * density, H = ch * density;
    const left = Math.round(rx + k * origin[0]);
    const top = Math.round(ry + k * origin[1]);
    const sw = Math.round(cw * k), sh = Math.round(ch * k);
    const plane = Buffer.alloc(sw * sh * 4);
    const bx0 = Math.max(0, -left), bx1 = Math.min(sw, w - left);
    for (let row = 0; row < sh; row++) {
      const ease = clamp((62 - origin[1] - row / k) / 17, 0, 1);
      const sy = top + row - Math.round(breath * k * ease * ease * (3 - 2 * ease));
      if (sy >= 0 && sy < h && bx1 > bx0) {
        src.copy(plane, (row * sw + bx0) * 4, (sy * w + left + bx0) * 4, (sy * w + left + bx1) * 4);
      }
    }
    const buf = await sharp(plane, {raw: {width: sw, height: sh, channels: 4}})
      .resize(W, H, {fit: 'fill', kernel: 'lanczos3'}).raw().toBuffer();
    for (let i = 0; i < buf.length; i += 4) if (!buf[i + 3]) buf.fill(0, i, i + 3);
    return {buf, W, H};
  }

  // Gate check against existing hd3/idle/1.png
  const oldBox = idleArt.frameCropBoxes[0];
  const oldHd = await sharp(path.join(artRoot, 'archer/hd3/idle/1.png')).ensureAlpha().raw().toBuffer({resolveWithObject: true});
  const test0 = await renderArcher(0, 3);
  let inter = 0, union = 0;
  for (let y = 0; y < test0.H; y++) for (let x = 0; x < test0.W; x++) {
    const na = test0.buf[(y * test0.W + x) * 4 + 3];
    const inOld = x >= oldBox[0]*3 && x < oldBox[2]*3 && y >= oldBox[1]*3 && y < oldBox[3]*3;
    const oa = inOld ? oldHd.data[((y - oldBox[1]*3) * oldHd.info.width + (x - oldBox[0]*3)) * 4 + 3] : 0;
    if (na >= 96 || oa >= 96) union++;
    if (na >= 96 && oa >= 96) inter++;
  }
  const iou = inter / Math.max(1, union);
  console.log(`archer: using ${path.basename(master)}, frame0 IoU=${iou.toFixed(4)}`);
  if (iou < 0.90) {
    console.log('  -> archer master IoU below 0.90, falling back to optical flow!');
    return expandByFlow1x('archer', 12, times);
  }

  const boxes = [], f1s = [], f3s = [];
  for (let i = 0; i < count; i++) {
    const f1 = await renderArcher(breaths[i], 1);
    const f3 = await renderArcher(breaths[i], 3);
    f1s.push(f1); f3s.push(f3);
    boxes.push(padBox(alphaBounds(f1.buf, f1.W, f1.H, 1), f1.W, f1.H, 1));
  }
  const dir1 = path.join(artRoot, 'archer/idle'), dir3 = path.join(artRoot, 'archer/hd3/idle');
  clearPngs(dir1); clearPngs(dir3);
  for (let i = 0; i < count; i++) {
    const [l, t, r, b] = boxes[i];
    await sharp(f1s[i].buf, {raw: {width: f1s[i].W, height: f1s[i].H, channels: 4}})
      .extract({left: l, top: t, width: r - l, height: b - t}).png({compressionLevel: 9})
      .toFile(path.join(dir1, (i + 1) + '.png'));
    await sharp(f3s[i].buf, {raw: {width: f3s[i].W, height: f3s[i].H, channels: 4}})
      .extract({left: l*3, top: t*3, width: (r-l)*3, height: (b-t)*3}).png({compressionLevel: 9})
      .toFile(path.join(dir3, (i + 1) + '.png'));
  }
  const unionBox = [0, 1, 2, 3].map(k => (k < 2 ? Math.min : Math.max)(...boxes.map(x => x[k])));
  anim.actions.idle = {
    ...idleArt,
    frameCount: count,
    frames: Array.from({length: count}, (_, i) => (i + 1) + '.png'),
    durationMs: times,
    cropBox: unionBox,
    frameCropBoxes: boxes,
    textureSize: [unionBox[2] - unionBox[0], unionBox[3] - unionBox[1]],
    spriteOffset: [origin[0] + (unionBox[0] + unionBox[2]) / 2 - 38, 38 - origin[1] - (unionBox[1] + unionBox[3]) / 2],
    loop: true,
  };
  fs.writeFileSync(animPath, JSON.stringify(anim, null, 2) + '\n');
  console.log('archer: wrote 12 frames (1200ms) with hd3');
}

// ---------------------------------------------------------------------------
// Flow helper: interpolate arbitrary cropped/canvas PNGs on a unified canvas
// ---------------------------------------------------------------------------
async function expandByFlow1x(dir, targetCount, newTimes) {
  const animPath = path.join(artRoot, dir, 'animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  const idleArt = anim.actions.idle;
  const [cw, ch] = idleArt.sourceCanvas || [76, 76];
  const origin = idleArt.canvasOrigin || [0, 0];
  const oldN = idleArt.frameCount;
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'zflow-'));
  try {
    // Reassemble existing keyframes onto full canvas
    const fullFrames = [];
    for (let i = 0; i < oldN; i++) {
      const box = idleArt.frameCropBoxes?.[i] || idleArt.cropBox;
      const [l, t, r, b] = box;
      const {data, info: {width: pw, height: ph}} = await sharp(path.join(artRoot, dir, 'idle', (i + 1) + '.png'))
        .ensureAlpha().raw().toBuffer({resolveWithObject: true});
      const buf = Buffer.alloc(cw * ch * 4);
      for (let y = 0; y < ph; y++) data.copy(buf, ((t + y) * cw + l) * 4, y * pw * 4, (y + 1) * pw * 4);
      const p = path.join(tmp, `k_${i}.png`);
      await sharp(buf, {raw: {width: cw, height: ch, channels: 4}}).png().toFile(p);
      fullFrames.push(p);
    }
    // Schedule targetCount frames across cyclic oldN keyframes
    const jobs = [];
    const outFiles = [];
    for (let j = 0; j < targetCount; j++) {
      const pos = j * oldN / targetCount;
      const a = Math.floor(pos) % oldN;
      const b = (a + 1) % oldN;
      const frac = pos - Math.floor(pos);
      if (frac < 1e-4) {
        outFiles.push(fullFrames[a]);
      } else {
        const outP = path.join(tmp, `m_${j}.png`);
        jobs.push({a: fullFrames[a], b: fullFrames[b], out: outP, t: frac});
        outFiles.push(outP);
      }
    }
    if (jobs.length) {
      const jobFile = path.join(tmp, 'jobs.json');
      fs.writeFileSync(jobFile, JSON.stringify(jobs));
      execFileSync(python, [flowScript, '--batch', jobFile], {stdio: 'inherit'});
    }
    const dir1 = path.join(artRoot, dir, 'idle');
    clearPngs(dir1);
    const boxes = [];
    for (let j = 0; j < targetCount; j++) {
      const {data} = await sharp(outFiles[j]).ensureAlpha().raw().toBuffer({resolveWithObject: true});
      const box = padBox(alphaBounds(data, cw, ch, 1), cw, ch, 1);
      boxes.push(box);
      const [l, t, r, b] = box;
      await sharp(data, {raw: {width: cw, height: ch, channels: 4}})
        .extract({left: l, top: t, width: r - l, height: b - t})
        .png({compressionLevel: 9})
        .toFile(path.join(dir1, (j + 1) + '.png'));
    }
    const unionBox = [0, 1, 2, 3].map(k => (k < 2 ? Math.min : Math.max)(...boxes.map(x => x[k])));
    anim.actions.idle = {
      ...idleArt,
      frameCount: targetCount,
      frames: Array.from({length: targetCount}, (_, i) => (i + 1) + '.png'),
      durationMs: newTimes,
      cropBox: unionBox,
      frameCropBoxes: boxes,
      textureSize: [unionBox[2] - unionBox[0], unionBox[3] - unionBox[1]],
      spriteOffset: [origin[0] + (unionBox[0] + unionBox[2]) / 2 - 38, 38 - origin[1] - (unionBox[1] + unionBox[3]) / 2],
      loop: true,
    };
    fs.writeFileSync(animPath, JSON.stringify(anim, null, 2) + '\n');
    console.log(`${dir}: wrote ${targetCount} flow-interpolated 1x frames (${sum(newTimes)}ms)`);
  } finally {
    fs.rmSync(tmp, {recursive: true, force: true});
  }
}

// ---------------------------------------------------------------------------
// 4B: Articulated rigs via poses.cjs with alignment/appearance gate
// ---------------------------------------------------------------------------
async function expandRigUnit(id, dir, totalMs) {
  const count = 12;
  const times = distributeMs(totalMs, count);
  const animPath = path.join(artRoot, dir, 'animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  const idleArt = anim.actions.idle;
  const [cw, ch] = idleArt.sourceCanvas || [76, 76];
  const origin = idleArt.canvasOrigin || [0, 0];

  // Reassemble existing battle idle/1 onto full canvas
  const b0 = idleArt.frameCropBoxes?.[0] || idleArt.cropBox;
  const oldPng = await sharp(path.join(artRoot, dir, 'idle/1.png')).ensureAlpha().raw().toBuffer({resolveWithObject: true});
  const oldBuf = Buffer.alloc(cw * ch * 4);
  for (let y = 0; y < oldPng.info.height; y++) {
    oldPng.data.copy(oldBuf, ((b0[1] + y) * cw + b0[0]) * 4, y * oldPng.info.width * 4, (y + 1) * oldPng.info.width * 4);
  }
  const [ol, ot, or, ob] = alphaBounds(oldBuf, cw, ch, 96);

  // Render all 12 frames from poses.cjs at SVG resolution
  const svgs = await poses(id, count);
  const raw0 = await sharp(svgs[0]).ensureAlpha().raw().toBuffer({resolveWithObject: true});
  const [rl, rt, rr, rb] = alphaBounds(raw0.data, raw0.info.width, raw0.info.height, 96);

  // Fit uniform scale & translation matching foot bottom (ob) and visible height (ob - ot)
  const scale = (ob - ot) / (rb - rt);
  const dx = ((ol + or) / 2) - ((rl + rr) / 2) * scale;
  const dy = ob - rb * scale;

  async function renderFitted(svgBuf, density) {
    const W = cw * density, H = ch * density;
    const s = scale * density;
    const sw = Math.round(raw0.info.width * s), sh = Math.round(raw0.info.height * s);
    const resized = await sharp(svgBuf).resize(sw, sh, {kernel: 'lanczos3'}).ensureAlpha().raw().toBuffer();
    const out = Buffer.alloc(W * H * 4);
    const ox = Math.round(dx * density), oy = Math.round(dy * density);
    for (let y = 0; y < sh; y++) {
      const ty = y + oy;
      if (ty < 0 || ty >= H) continue;
      for (let x = 0; x < sw; x++) {
        const tx = x + ox;
        if (tx < 0 || tx >= W) continue;
        const si = (y * sw + x) * 4, di = (ty * W + tx) * 4;
        if (resized[si + 3] > 0) {
          out[di] = resized[si]; out[di+1] = resized[si+1]; out[di+2] = resized[si+2]; out[di+3] = resized[si+3];
        }
      }
    }
    return {buf: out, W, H};
  }

  // Gate check at 1x
  const f0 = await renderFitted(svgs[0], 1);
  let inter = 0, union = 0, err = 0, cnt = 0;
  for (let i = 0; i < cw * ch; i++) {
    const na = f0.buf[i * 4 + 3], oa = oldBuf[i * 4 + 3];
    if (na >= 96 || oa >= 96) union++;
    if (na >= 96 && oa >= 96) inter++;
    if (na > 210 && oa > 210) {
      err += Math.abs(f0.buf[i*4] - oldBuf[i*4]) + Math.abs(f0.buf[i*4+1] - oldBuf[i*4+1]) + Math.abs(f0.buf[i*4+2] - oldBuf[i*4+2]);
      cnt += 3;
    }
  }
  const iou = inter / Math.max(1, union), mae = err / Math.max(1, cnt);
  console.log(`${dir.padEnd(14)} rig gate: IoU=${iou.toFixed(4)} MAE=${mae.toFixed(2)}`);
  if (iou < 0.88 || mae > 22) {
    console.log(`  -> ${dir} rig did not meet gate (IoU>=0.88, MAE<=22); falling back to optical flow`);
    return expandByFlow1x(dir, count, times);
  }

  const dir1 = path.join(artRoot, dir, 'idle');
  const dir3 = path.join(artRoot, dir, 'hd3/idle');
  clearPngs(dir1); clearPngs(dir3);
  const boxes = [];
  for (let i = 0; i < count; i++) {
    const f1 = await renderFitted(svgs[i], 1);
    const f3 = await renderFitted(svgs[i], 3);
    const box = padBox(alphaBounds(f1.buf, f1.W, f1.H, 1), f1.W, f1.H, 1);
    boxes.push(box);
    const [l, t, r, b] = box;
    await sharp(f1.buf, {raw: {width: f1.W, height: f1.H, channels: 4}})
      .extract({left: l, top: t, width: r - l, height: b - t}).png({compressionLevel: 9})
      .toFile(path.join(dir1, (i + 1) + '.png'));
    await sharp(f3.buf, {raw: {width: f3.W, height: f3.H, channels: 4}})
      .extract({left: l*3, top: t*3, width: (r-l)*3, height: (b-t)*3}).png({compressionLevel: 9})
      .toFile(path.join(dir3, (i + 1) + '.png'));
  }
  const unionBox = [0, 1, 2, 3].map(k => (k < 2 ? Math.min : Math.max)(...boxes.map(x => x[k])));
  anim.actions.idle = {
    ...idleArt,
    frameCount: count,
    frames: Array.from({length: count}, (_, i) => (i + 1) + '.png'),
    durationMs: times,
    cropBox: unionBox,
    frameCropBoxes: boxes,
    textureSize: [unionBox[2] - unionBox[0], unionBox[3] - unionBox[1]],
    spriteOffset: [origin[0] + (unionBox[0] + unionBox[2]) / 2 - 38, 38 - origin[1] - (unionBox[1] + unionBox[3]) / 2],
    loop: true,
  };
  fs.writeFileSync(animPath, JSON.stringify(anim, null, 2) + '\n');
  console.log(`  -> ${dir}: wrote 12 rig frames with hd3 (${totalMs}ms)`);
}

// ---------------------------------------------------------------------------
// 4C: Optical-flow in-betweening on HD masters (pikeman, pikeman_v2, knight, knight_v2)
// ---------------------------------------------------------------------------
async function expandHdMasterFlow(cfg) {
  const {dir, masterDir, outDir, reg} = cfg;
  const animPath = path.join(artRoot, dir, 'animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  const idleArt = anim.actions.idle;
  const oldN = idleArt.frameCount;
  assert.equal(oldN, 6, dir);
  const newTimes = splitDurations(idleArt.durationMs);
  const count = newTimes.length;
  const [cw, ch] = idleArt.sourceCanvas;
  const origin = idleArt.canvasOrigin || [0, 0];

  // Build 12-frame HD master folder (idle_12), preserving original idle/ intact
  fs.mkdirSync(outDir, {recursive: true});
  clearPngs(outDir);
  const jobs = [];
  for (let k = 0; k < oldN; k++) {
    const srcA = path.join(masterDir, `${k + 1}.png`);
    const srcB = path.join(masterDir, `${((k + 1) % oldN) + 1}.png`);
    fs.copyFileSync(srcA, path.join(outDir, `${k * 2 + 1}.png`));
    jobs.push({a: srcA, b: srcB, out: path.join(outDir, `${k * 2 + 2}.png`), t: 0.5});
  }
  const tmpJob = path.join(os.tmpdir(), `zflow-${dir}.json`);
  fs.writeFileSync(tmpJob, JSON.stringify(jobs));
  try {
    execFileSync(python, [flowScript, '--batch', tmpJob], {stdio: 'inherit'});
  } finally {
    fs.unlinkSync(tmpJob);
  }

  // Sample HD masters into ArtSource/battleunits/<dir>/{,hd3/}idle using exact reg transform
  const [rx, ry, k] = reg;
  async function sampleFromMaster(file, density) {
    const {data: src, info: {width: mw, height: mh}} = await sharp(file).ensureAlpha().raw().toBuffer({resolveWithObject: true});
    const W = cw * density, H = ch * density;
    const left = Math.round(rx + k * origin[0]);
    const top = Math.round(ry + k * origin[1]);
    const sw = Math.round(cw * k), sh = Math.round(ch * k);
    const plane = Buffer.alloc(sw * sh * 4);
    const bx0 = Math.max(0, -left), bx1 = Math.min(sw, mw - left);
    for (let row = 0; row < sh; row++) {
      const sy = top + row;
      if (sy >= 0 && sy < mh && bx1 > bx0) {
        src.copy(plane, (row * sw + bx0) * 4, (sy * mw + left + bx0) * 4, (sy * mw + left + bx1) * 4);
      }
    }
    const buf = await sharp(plane, {raw: {width: sw, height: sh, channels: 4}})
      .resize(W, H, {fit: 'fill', kernel: 'lanczos3'}).raw().toBuffer();
    for (let i = 0; i < buf.length; i += 4) if (!buf[i + 3]) buf.fill(0, i, i + 3);
    return {buf, W, H};
  }

  const boxes = [], f1s = [], f3s = [];
  for (let i = 0; i < count; i++) {
    const f = path.join(outDir, `${i + 1}.png`);
    const f1 = await sampleFromMaster(f, 1);
    const f3 = await sampleFromMaster(f, 3);
    f1s.push(f1); f3s.push(f3);
    boxes.push(padBox(alphaBounds(f1.buf, f1.W, f1.H, 1), f1.W, f1.H, 1));
  }
  const dir1 = path.join(artRoot, dir, 'idle'), dir3 = path.join(artRoot, dir, 'hd3/idle');
  clearPngs(dir1); clearPngs(dir3);
  for (let i = 0; i < count; i++) {
    const [l, t, r, b] = boxes[i];
    await sharp(f1s[i].buf, {raw: {width: f1s[i].W, height: f1s[i].H, channels: 4}})
      .extract({left: l, top: t, width: r - l, height: b - t}).png({compressionLevel: 9})
      .toFile(path.join(dir1, (i + 1) + '.png'));
    await sharp(f3s[i].buf, {raw: {width: f3s[i].W, height: f3s[i].H, channels: 4}})
      .extract({left: l*3, top: t*3, width: (r-l)*3, height: (b-t)*3}).png({compressionLevel: 9})
      .toFile(path.join(dir3, (i + 1) + '.png'));
  }
  const unionBox = [0, 1, 2, 3].map(k => (k < 2 ? Math.min : Math.max)(...boxes.map(x => x[k])));
  anim.actions.idle = {
    ...idleArt,
    frameCount: count,
    frames: Array.from({length: count}, (_, i) => (i + 1) + '.png'),
    durationMs: newTimes,
    cropBox: unionBox,
    frameCropBoxes: boxes,
    textureSize: [unionBox[2] - unionBox[0], unionBox[3] - unionBox[1]],
    spriteOffset: [origin[0] + (unionBox[0] + unionBox[2]) / 2 - 38, 38 - origin[1] - (unionBox[1] + unionBox[3]) / 2],
    loop: true,
  };
  fs.writeFileSync(animPath, JSON.stringify(anim, null, 2) + '\n');
  console.log(`${dir}: wrote 12 HD flow-interpolated frames + idle_12/ (${sum(newTimes)}ms)`);
}

(async () => {
  const anchor = (x, y, s) => [x - 38 / s, y - 74 / s, 1 / s];
  const knightSrc = JSON.parse(fs.readFileSync(path.join(repoRoot, 'SrcTexture/character2/人族重装骑兵/animation_source_hd/source.json'), 'utf8')).clips.idle;
  const kk = knightSrc.sourcePxPerGamePx, ks = kk / 1.15;
  const knightReg = [knightSrc.logicalOriginSourcePx[0] + 38 * (kk - ks), knightSrc.logicalOriginSourcePx[1] + 72 * (kk - ks), ks];
  const royalSpec = JSON.parse(fs.readFileSync(path.join(repoRoot, 'SrcTexture/demo/人族皇家骑兵/animation_source_hd/source.json'), 'utf8'));
  const royalReg = [-royalSpec.plateOrigin[0] * royalSpec.platesPixelsPerLogicalPixel, -royalSpec.plateOrigin[1] * royalSpec.platesPixelsPerLogicalPixel, royalSpec.platesPixelsPerLogicalPixel];

  if (wanted('shieldman')) await expandShieldman();
  if (wanted('archer')) await expandArcher();

  for (const [id, dir, totalMs] of [
    ['1001_v2', 'shieldman_v2', 1200],
    ['1003_v2', 'archer_v2', 1000],
    ['1004',    'monk', 1440],
    ['1004_v2', 'monk_v2', 1440],
    ['1007',    'archmage', 1060],
    ['1007_v2', 'archmage_v2', 1060],
  ]) {
    if (wanted(dir)) await expandRigUnit(id, dir, totalMs);
  }

  for (const cfg of [
    {dir: 'pikeman', masterDir: path.join(repoRoot, 'SrcTexture/demo/人族枪兵/approved_blade_sweep/idle'),
     outDir: path.join(repoRoot, 'SrcTexture/demo/人族枪兵/approved_blade_sweep/idle_12'), reg: anchor(395, 676, 0.112)},
    {dir: 'pikeman_v2', masterDir: path.join(repoRoot, 'SrcTexture/demo/人族重装枪兵/animation_source/idle'),
     outDir: path.join(repoRoot, 'SrcTexture/demo/人族重装枪兵/animation_source/idle_12'), reg: anchor(401, 679, 0.112)},
    {dir: 'knight', masterDir: path.join(repoRoot, 'SrcTexture/character2/人族重装骑兵/animation_source_hd/idle'),
     outDir: path.join(repoRoot, 'SrcTexture/character2/人族重装骑兵/animation_source_hd/idle_12'), reg: knightReg},
    {dir: 'knight_v2', masterDir: path.join(repoRoot, 'SrcTexture/demo/人族皇家骑兵/animation_source_hd/idle'),
     outDir: path.join(repoRoot, 'SrcTexture/demo/人族皇家骑兵/animation_source_hd/idle_12'), reg: royalReg},
  ]) {
    if (wanted(cfg.dir)) await expandHdMasterFlow(cfg);
  }

  for (const dir of ['deathsworn', 'deathsworn_v2']) {
    if (!wanted(dir)) continue;
    const anim = JSON.parse(fs.readFileSync(path.join(artRoot, dir, 'animation.json'), 'utf8'));
    await expandByFlow1x(dir, 12, splitDurations(anim.actions.idle.durationMs));
  }
})().catch(e => { console.error(e); process.exitCode = 1; });
