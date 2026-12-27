// Expand idle frames for the 10 undead MP4 masters using their existing
// closed-loop windows and camera registration from source.json.
// Enforces a silhouette IoU + RGB MAE regression gate against existing
// approved ArtSource frames before writing any output.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {spawnSync} = require('node:child_process');
const {createHash} = require('node:crypto');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname, 'card_art')]}));

const project = path.resolve(__dirname, '..');
const repoRoot = path.resolve(project, '../../..');
const artRoot = path.join(project, 'ArtSource/battleunits');
const ffmpeg = process.env.FFMPEG || 'ffmpeg';
const sha = b => createHash('sha256').update(b).digest('hex');
const clamp = v => Math.max(0, Math.min(1, v));

const TARGETS = [
  {dir:'skeleton',    name:'骷髅兵',     count:14, key:'black'},
  {dir:'skeleton_v2', name:'骷髅勇士',   count:12, key:'green', floorY:602},
  {dir:'zombie',      name:'丧尸',       count:10, key:'zombie'},
  {dir:'zombie_v2',   name:'尸王',       count:12, key:'zombie'},
  {dir:'ghost',       name:'鬼魂',       count:12, key:'green'},
  {dir:'ghost_v2',    name:'怨灵',       count:14, key:'green'},
  {dir:'gargoyle',    name:'石像鬼',     count:14, key:'gargoyle'},
  {dir:'gargoyle_v2', name:'黑曜石石像鬼', count:14, key:'gargoyle'},
  {dir:'vampire',     name:'吸血鬼',     count:16, key:'vampire'},
  {dir:'vampire_v2',  name:'吸血鬼伯爵', count:18, key:'vampire'},
];

const select = process.argv.slice(2).filter(s => !s.startsWith('--'));
const dryRun = process.argv.includes('--check') || process.argv.includes('--dry-run');

function decodeWindow(videoFile, from, to) {
  const filter = `select=between(n\\,${from}\\,${to})`;
  const res = spawnSync(ffmpeg, [
    '-nostdin', '-loglevel', 'error', '-i', videoFile,
    '-vf', filter, '-fps_mode', 'passthrough',
    '-pix_fmt', 'rgb24', '-f', 'rawvideo', '-'
  ], {maxBuffer: 512 << 20});
  if (res.error) throw res.error;
  assert.equal(res.status, 0, res.stderr.toString().slice(-800));
  const probe = spawnSync(ffmpeg, ['-i', videoFile], {encoding:'utf8'});
  const m = /Stream.*Video.*?\s(\d{2,5})x(\d{2,5})\b/.exec(probe.stderr || '');
  assert(m, 'Cannot determine video size: ' + videoFile);
  const w = Number(m[1]), h = Number(m[2]), n = to - from + 1, stride = w * h * 3;
  assert.equal(res.stdout.length, n * stride, `Decoded byte mismatch ${videoFile} ${from}..${to}: ${res.stdout.length} vs ${n*stride}`);
  return {w, h, n, stride, buf: res.stdout};
}

function keyFrame(rgb, w, h, cfg) {
  const out = Buffer.alloc(w * h * 4);
  const kind = cfg.key;
  // Estimate background colour from corner border pixels (inside any film gate).
  const sx = w < 900 ? 110 : 165, sy = 90;
  let br = 0, bg = 0, bb = 0, bc = 0;
  for (let y = sy; y < sy + 12; y++) for (let x = sx; x < sx + 12; x++) {
    const p = (y * w + x) * 3;
    br += rgb[p]; bg += rgb[p+1]; bb += rgb[p+2]; bc++;
  }
  br /= bc; bg /= bc; bb /= bc;
  const bgDom = Math.max(20, bg - Math.max(br, bb));

  if (kind === 'black') {
    for (let i = 0; i < w * h; i++) {
      const p = i * 3, q = i * 4;
      const r = rgb[p], g = rgb[p+1], b = rgb[p+2];
      const mx = Math.max(r, g, b);
      const a = clamp((mx - 5) / 17);
      if (a <= 0.02) continue;
      out[q] = r; out[q+1] = g; out[q+2] = b; out[q+3] = Math.round(a * 255);
    }
  } else {
    // Flood-fill background from border seeds (respecting dark outlines and non-green bodies)
    const total = w * h;
    const isBarrier = new Uint8Array(total);
    const gateL = w < 900 ? 104 : 154, gateR = w - 60;
    const maxDiff = kind === 'zombie' ? 34 : 30;
    const gdomThresh = kind === 'gargoyle' || kind === 'vampire' ? 10 : 12;

    for (let i = 0; i < total; i++) {
      const x = i % w, y = (i / w) | 0;
      if (x < gateL || x > gateR) continue;
      const p = i * 3;
      const r = rgb[p], g = rgb[p+1], b = rgb[p+2];
      const mx = Math.max(r, g, b);
      const rb = Math.max(r, b);
      const gdom = g - rb;
      const diff = Math.max(Math.abs(r - br), Math.abs(g - bg), Math.abs(b - bb));
      if (cfg.floorY && y >= cfg.floorY && gdom > 4) continue;
      if (kind === 'gargoyle' || kind === 'vampire') {
        const darkGreenFringe = mx < 45 && gdom > 12;
        if (!darkGreenFringe && (mx < 45 || gdom <= gdomThresh || (diff >= 55 && gdom <= 18))) {
          isBarrier[i] = 1;
        }
      } else {
        if (diff > maxDiff && gdom <= gdomThresh) isBarrier[i] = 1;
        else if (kind === 'zombie' && diff > 45 && gdom < bgDom * 0.55 && mx > 35) isBarrier[i] = 1;
        else if (mx < 40 && gdom <= 18) isBarrier[i] = 1;
      }
    }

    const bgMask = new Uint8Array(total);
    const queue = new Int32Array(total);
    let qEnd = 0;
    const push = idx => {
      if (bgMask[idx] || isBarrier[idx]) return;
      bgMask[idx] = 1; queue[qEnd++] = idx;
    };
    for (let x = 0; x < w; x++) { push(x); push((h - 1) * w + x); }
    for (let y = 0; y < h; y++) { push(y * w); push(y * w + w - 1); }
    // Also seed from known clear background margins inside film gate
    for (let y = 20; y < h - 20; y += 20) { push(y * w + gateL + 2); push(y * w + gateR - 2); }
    for (let qi = 0; qi < qEnd; qi++) {
      const idx = queue[qi], x = idx % w, y = (idx / w) | 0;
      if (x > 0) push(idx - 1);
      if (x + 1 < w) push(idx + 1);
      if (y > 0) push(idx - w);
      if (y + 1 < h) push(idx + w);
    }

    // Flood-fill interior green gaps only if clearly green screen (large enough and matches bg)
    for (let i = 0; i < total; i++) {
      if (bgMask[i] || isBarrier[i]) continue;
      let start = 0, end = 1, greenSum = 0;
      const hole = [i];
      bgMask[i] = 2;
      for (let hi = 0; hi < hole.length; hi++) {
        const cur = hole[hi], cx = cur % w, cy = (cur / w) | 0, p = cur * 3;
        const gdom = rgb[p+1] - Math.max(rgb[p], rgb[p+2]);
        if (gdom > 18) greenSum++;
        const nbrs = [];
        if (cx > 0) nbrs.push(cur - 1);
        if (cx + 1 < w) nbrs.push(cur + 1);
        if (cy > 0) nbrs.push(cur - w);
        if (cy + 1 < h) nbrs.push(cur + w);
        for (const nb of nbrs) {
          if (!bgMask[nb] && !isBarrier[nb]) {
            bgMask[nb] = 2; hole.push(nb);
          }
        }
      }
      const ratio = greenSum / hole.length;
      const mark = (hole.length >= 25 && ratio > 0.72) ? 1 : 0;
      for (const cur of hole) bgMask[cur] = mark;
    }

    // Build RGBA with smooth edge alpha + green spill suppression
    for (let i = 0; i < total; i++) {
      if (bgMask[i]) continue;
      const p = i * 3, q = i * 4;
      let r = rgb[p], g = rgb[p+1], b = rgb[p+2];
      const rb = Math.max(r, b);
      const gdom = g - rb;
      const x = i % w, y = (i / w) | 0;
      const nearBg = (x > 0 && bgMask[i-1]) || (x+1 < w && bgMask[i+1]) || (y > 0 && bgMask[i-w]) || (y+1 < h && bgMask[i+w]);
      let a = 1;
      if (cfg.floorY && y >= cfg.floorY && gdom > 4) {
        a = clamp(1 - (gdom - 4) / 22);
        g = Math.min(g, rb + 4);
      } else if (nearBg && gdom > 10) {
        a = clamp(1 - (gdom - 10) / Math.max(40, bgDom * 0.72));
        g = Math.min(g, rb + 6);
      } else if (kind === 'gargoyle' || kind === 'vampire') {
        const lim = kind === 'gargoyle' ? 10 : 8;
        if (gdom > lim) g = Math.min(g, rb + lim);
      } else if (kind === 'green') {
        if (nearBg && gdom > 6) g = Math.min(g, rb + 6);
        else if (gdom > 20) g = Math.min(g, rb + 10);
      }
      if (a <= 0.02) continue;
      out[q] = r; out[q+1] = g; out[q+2] = b; out[q+3] = Math.round(a * 255);
    }
  }

  // Remove tiny isolated matte islands
  const total = w * h, seen = new Uint8Array(total), q = new Int32Array(total);
  const minArea = Math.max(16, Math.round(total * 0.000055));
  for (let i = 0; i < total; i++) {
    if (seen[i] || out[i*4+3] < 16) continue;
    let end = 1; seen[i] = 1; q[0] = i;
    for (let k = 0; k < end; k++) {
      const a = q[k], x = a % w, y = (a / w) | 0;
      if (x > 0 && !seen[a-1] && out[(a-1)*4+3] >= 16) { seen[a-1]=1; q[end++]=a-1; }
      if (x+1 < w && !seen[a+1] && out[(a+1)*4+3] >= 16) { seen[a+1]=1; q[end++]=a+1; }
      if (y > 0 && !seen[a-w] && out[(a-w)*4+3] >= 16) { seen[a-w]=1; q[end++]=a-w; }
      if (y+1 < h && !seen[a+w] && out[(a+w)*4+3] >= 16) { seen[a+w]=1; q[end++]=a+w; }
    }
    if (end < minArea) for (let k = 0; k < end; k++) out[q[k]*4+3] = 0;
  }
  for (let i = 0; i < out.length; i += 4) if (out[i+3] < 10) out.fill(0, i, i+4);
  return out;
}

async function sampleRegistered(rgba, w, h, reg, density, canvas, origin) {
  const [refCx, groundY, scale] = reg;
  const k = 1 / scale; // source px per logical px
  const [cw, ch] = canvas;
  const [ox, oy] = origin;
  const x0 = refCx - (38 - ox) * k;
  const y0 = groundY - (74 - oy) * k;
  const sw = Math.round(cw * k), sh = Math.round(ch * k);
  const left = Math.round(x0), top = Math.round(y0);
  const plane = Buffer.alloc(sw * sh * 4);
  const bx0 = Math.max(0, -left), bx1 = Math.min(sw, w - left);
  for (let row = 0; row < sh; row++) {
    const sy = top + row;
    if (sy >= 0 && sy < h && bx1 > bx0) {
      rgba.copy(plane, (row * sw + bx0) * 4, (sy * w + left + bx0) * 4, (sy * w + left + bx1) * 4);
    }
  }
  const W = cw * density, H = ch * density;
  const buf = await sharp(plane, {raw:{width:sw, height:sh, channels:4}})
    .resize(W, H, {fit:'fill', kernel:'lanczos3'}).raw().toBuffer();
  for (let i = 0; i < buf.length; i += 4) if (!buf[i+3]) buf[i] = buf[i+1] = buf[i+2] = 0;
  return {buf, W, H};
}

function cropBox(buf, W, H, pad = 1) {
  let l = W, t = H, r = 0, b = 0;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (buf[(y * W + x) * 4 + 3] > 0) {
      if (x < l) l = x; if (x >= r) r = x + 1;
      if (y < t) t = y; if (y >= b) b = y + 1;
    }
  }
  assert(r > l && b > t, 'Empty frame');
  return [Math.max(0, l - pad), Math.max(0, t - pad), Math.min(W, r + pad), Math.min(H, b + pad)];
}

async function compareAgainstOld(dir, oldAnim, newFull1x, idx) {
  const box = oldAnim.frameCropBoxes[idx];
  const [l, t, r, b] = box;
  const oldFile = path.join(artRoot, dir, 'idle', (idx + 1) + '.png');
  const {data: oldData, info:{width: ow, height: oh}} = await sharp(oldFile).ensureAlpha().raw().toBuffer({resolveWithObject:true});
  assert.deepEqual([ow, oh], [r - l, b - t], oldFile);
  const {buf, W, H} = newFull1x;
  let inter = 0, union = 0, err = 0, cnt = 0;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const na = buf[(y * W + x) * 4 + 3];
    const inOld = x >= l && x < r && y >= t && y < b;
    const oi = inOld ? ((y - t) * ow + (x - l)) * 4 : -1;
    const oa = inOld ? oldData[oi + 3] : 0;
    if (na >= 96 || oa >= 96) union++;
    if (na >= 96 && oa >= 96) inter++;
    if (na > 210 && oa > 210) {
      const ni = (y * W + x) * 4;
      err += Math.abs(buf[ni] - oldData[oi]) + Math.abs(buf[ni+1] - oldData[oi+1]) + Math.abs(buf[ni+2] - oldData[oi+2]);
      cnt += 3;
    }
  }
  return {iou: inter / Math.max(1, union), mae: err / Math.max(1, cnt)};
}

function distributeMs(totalMs, count) {
  const out = [];
  let prev = 0;
  for (let i = 1; i <= count; i++) {
    const next = Math.round(i * totalMs / count);
    out.push(next - prev);
    prev = next;
  }
  assert.equal(out.reduce((a, b) => a + b, 0), totalMs);
  return out;
}

function pickArcLength(framesRgba, w, h, count, winFrom) {
  const n = framesRgba.length;
  assert(n >= count, `Window too short: ${n} < ${count}`);
  // Compute L1 pose distance on 1/8 downsampled foreground RGBA
  const dw = Math.floor(w / 8), dh = Math.floor(h / 8);
  const thumbs = framesRgba.map(buf => {
    const t = new Float32Array(dw * dh * 4);
    for (let y = 0; y < dh; y++) for (let x = 0; x < dw; x++) {
      const p = ((y * 8 + 4) * w + (x * 8 + 4)) * 4;
      const q = (y * dw + x) * 4;
      const a = buf[p+3] / 255;
      t[q] = buf[p] * a; t[q+1] = buf[p+1] * a; t[q+2] = buf[p+2] * a; t[q+3] = buf[p+3];
    }
    return t;
  });
  const dist = (a, b) => {
    let s = 0;
    for (let i = 0; i < a.length; i++) s += Math.abs(a[i] - b[i]);
    return s;
  };
  const cum = [0];
  for (let i = 1; i < n; i++) cum.push(cum[i-1] + dist(thumbs[i-1], thumbs[i]));
  const total = cum[n-1] + dist(thumbs[n-1], thumbs[0]);
  const picked = [0];
  for (let k = 1; k < count; k++) {
    const target = total * k / count;
    let best = picked[k-1] + 1;
    const maxIdx = n - (count - k);
    for (let i = best; i <= maxIdx; i++) {
      if (Math.abs(cum[i] - target) < Math.abs(cum[best] - target)) best = i;
    }
    picked.push(best);
  }
  return picked.map(i => ({local: i, src: winFrom + i}));
}

async function processUnit(cfg) {
  const {dir, name, count} = cfg;
  const charDir = path.join(repoRoot, 'SrcTexture/character2', name);
  const srcJsonPath = path.join(charDir, 'animation_source_registered/source.json');
  const artAnimPath = path.join(artRoot, dir, 'animation.json');
  const srcJson = JSON.parse(fs.readFileSync(srcJsonPath, 'utf8'));
  const artAnim = JSON.parse(fs.readFileSync(artAnimPath, 'utf8'));
  const idleSrc = srcJson.actions.idle;
  const idleArt = artAnim.actions.idle;
  const win = idleSrc.window;
  const videoFile = path.join(charDir, 'idle.mp4');
  const reg = [idleSrc.referenceCx, idleSrc.groundRow, idleSrc.scale];
  const canvas = idleArt.sourceCanvas;
  const origin = idleArt.canvasOrigin || [0, 0];
  const totalMs = idleArt.durationMs.reduce((a, b) => a + b, 0);

  const decoded = decodeWindow(videoFile, win.from, win.to);
  const keyed = [];
  for (let i = 0; i < decoded.n; i++) {
    const rgb = decoded.buf.subarray(i * decoded.stride, (i + 1) * decoded.stride);
    keyed.push(keyFrame(rgb, decoded.w, decoded.h, cfg));
  }

  // Regression gate on existing sourceFrames0
  let minIoU = 1, maxMae = 0;
  for (let i = 0; i < idleSrc.sourceFrames0.length; i++) {
    const sf = idleSrc.sourceFrames0[i];
    const local = sf - win.from;
    assert(local >= 0 && local < decoded.n, `${dir} frame ${sf} outside ${win.from}..${win.to}`);
    const full1 = await sampleRegistered(keyed[local], decoded.w, decoded.h, reg, 1, canvas, origin);
    const {iou, mae} = await compareAgainstOld(dir, idleArt, full1, i);
    minIoU = Math.min(minIoU, iou);
    maxMae = Math.max(maxMae, mae);
  }
  console.log(`${dir.padEnd(12)} gate: minIoU=${minIoU.toFixed(4)} maxMAE=${maxMae.toFixed(2)} (win ${win.from}..${win.to}, ${decoded.n} src frames -> ${count})`);
  if (minIoU < 0.92 || maxMae > 18) {
    throw new Error(`Regression gate FAILED for ${dir}: minIoU=${minIoU.toFixed(4)} maxMAE=${maxMae.toFixed(2)}`);
  }
  if (dryRun) return;

  const picked = pickArcLength(keyed, decoded.w, decoded.h, count, win.from);
  const times = distributeMs(totalMs, count);
  const hasHd3 = fs.existsSync(path.join(artRoot, dir, 'hd3/idle'));
  const boxes = [];
  const full1s = [];
  const hd3s = [];
  for (let i = 0; i < picked.length; i++) {
    const {local} = picked[i];
    const f1 = await sampleRegistered(keyed[local], decoded.w, decoded.h, reg, 1, canvas, origin);
    full1s.push(f1);
    boxes.push(cropBox(f1.buf, f1.W, f1.H, 1));
    if (hasHd3) {
      hd3s.push(await sampleRegistered(keyed[local], decoded.w, decoded.h, reg, 3, canvas, origin));
    }
  }
  // Ensure every crop box fits cleanly inside canvas
  const unionBox = [0, 1, 2, 3].map(k => (k < 2 ? Math.min : Math.max)(...boxes.map(b => b[k])));
  const idleDir1 = path.join(artRoot, dir, 'idle');
  const idleDir3 = path.join(artRoot, dir, 'hd3/idle');
  fs.mkdirSync(idleDir1, {recursive:true});
  for (const f of fs.readdirSync(idleDir1)) if (/^\d+\.png$/.test(f)) fs.unlinkSync(path.join(idleDir1, f));
  if (hasHd3) {
    for (const f of fs.readdirSync(idleDir3)) if (/^\d+\.png$/.test(f)) fs.unlinkSync(path.join(idleDir3, f));
  }
  const srcFramesMeta = [];
  for (let i = 0; i < picked.length; i++) {
    const [l, t, r, b] = boxes[i];
    const f1 = full1s[i];
    const png1 = await sharp(f1.buf, {raw:{width:f1.W, height:f1.H, channels:4}})
      .extract({left:l, top:t, width:r-l, height:b-t})
      .png({compressionLevel:9}).toBuffer();
    fs.writeFileSync(path.join(idleDir1, (i + 1) + '.png'), png1);
    if (hasHd3) {
      const f3 = hd3s[i];
      const png3 = await sharp(f3.buf, {raw:{width:f3.W, height:f3.H, channels:4}})
        .extract({left:l*3, top:t*3, width:(r-l)*3, height:(b-t)*3})
        .png({compressionLevel:9}).toBuffer();
      fs.writeFileSync(path.join(idleDir3, (i + 1) + '.png'), png3);
    }
    srcFramesMeta.push({
      frame: i + 1,
      sourceFrame0: picked[i].src,
      durationMs: times[i],
      sha256: sha(png1),
    });
  }
  artAnim.actions.idle = {
    ...idleArt,
    frameCount: count,
    frames: picked.map((_, i) => (i + 1) + '.png'),
    durationMs: times,
    cropBox: unionBox,
    frameCropBoxes: boxes,
    textureSize: [unionBox[2] - unionBox[0], unionBox[3] - unionBox[1]],
    spriteOffset: [
      origin[0] + (unionBox[0] + unionBox[2]) / 2 - 38,
      38 - origin[1] - (unionBox[1] + unionBox[3]) / 2
    ],
  };
  fs.writeFileSync(artAnimPath, JSON.stringify(artAnim, null, 2) + '\n');

  srcJson.actions.idle = {
    ...idleSrc,
    sourceFrames0: picked.map(p => p.src),
    frames: srcFramesMeta,
    sourceCanvas: canvas,
    canvasOrigin: origin,
    totalMs,
  };
  fs.writeFileSync(srcJsonPath, JSON.stringify(srcJson, null, 2) + '\n');
  console.log(`  -> wrote ${count} frames (hd3=${hasHd3}) ids=[${picked.map(p=>p.src).join(',')}] totalMs=${totalMs}`);
}

(async()=>{
  const jobs = select.length ? TARGETS.filter(t => select.includes(t.dir)) : TARGETS;
  assert(jobs.length, 'No matching undead targets');
  for (const job of jobs) await processUnit(job);
})().catch(e => { console.error(e); process.exitCode = 1; });
