// UE battle sprites. Use the original production cels / decoded takes, never magnify
// the 76px game textures. Their registration and painted mattes are the reference.
const fs = require('node:fs'),
  path = require('node:path'),
  os = require('node:os');
const { execFileSync } = require('node:child_process');
const { createHash } = require('node:crypto');
const sharp = require(require.resolve('sharp', {paths:[__dirname,path.join(__dirname,'card_art')]})),
  assert = require('node:assert/strict');
const project = path.resolve(__dirname, '..'),
  B = path.join(project, 'Content/B');
process.chdir(path.resolve(project, '../../..'));
const data = require(path.join(B, 'config/Landscape.json'));
const json = (p) => JSON.parse(fs.readFileSync(p));
const demo = 'SrcTexture/demo/',
  char = 'SrcTexture/character2/';
const undead = { skeleton: '骷髅兵', zombie: '丧尸', ghost: '鬼魂', gargoyle: '石像鬼', vampire: '吸血鬼',
  skeleton_v2: '骷髅勇士', ghost_v2: '怨灵', gargoyle_v2: '黑曜石石像鬼', vampire_v2: '吸血鬼伯爵' };
const shield = char + '人族盾兵/',
  knight = demo + '人族重装骑兵/animation_source_hd/';
const spear = demo + '人族枪兵/approved_blade_sweep/',
  bow = 'outputs/archer-three-state-20261204/';
const oni = 'outputs/oni-tier1-motion/round2/source-review.json';
const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'z-battle-'));
// Keep the existing 2x fallback intact. Re-decode the original takes for 3x.
const density = Number(process.env.Z_BATTLE_DENSITY || 3);
assert([2, 3].includes(density));

const ffmpeg = (args) => execFileSync(process.env.FFMPEG || 'ffmpeg', ['-loglevel', 'error', '-y', ...args]);
const write = (name, bytes) => {
  fs.mkdirSync(path.dirname(name), { recursive: true });
  fs.writeFileSync(name, bytes);
};
const png = (buffer, width, height) => sharp(buffer, { raw: { width, height, channels: 4 } });
const pixels = (input) => sharp(input).ensureAlpha().raw().toBuffer({ resolveWithObject: true });
function take(file, indices) {
  const order = [...new Set(indices.filter(Number.isInteger))].sort((a, b) => a - b);
  ffmpeg([
    '-i',
    file,
    '-vf',
    'select=' + order.map((n) => 'eq(n\\,' + n + ')').join('+'),
    '-fps_mode',
    'passthrough',
    '-start_number',
    '0',
    temp + '/%d.png',
  ]);
  return indices.map((n) => (n == null ? null : temp + '/' + order.indexOf(n) + '.png'));
}
async function spearFrames(action) {
  const a = json(spear + 'animation.json').actions[action];
  if (action !== 'attack') return a.frames.map((f) => spear + f.file);
  const fx = a.vfxTracks[0].keyframes,
    frames = [];
  let t = 0;
  for (let i = 0; i < a.frames.length; i++) {
    const f = a.frames[i],
      [left, top] = a.visualLunge.perFrameOffsetPx[i];
    const end = t + f.durationMs;
    const breaks = fx.flatMap((v) => [v.startMs, v.endMsExclusive]).filter((x) => x > t && x < end);
    for (const start of [...new Set([t, ...breaks])].sort((a, b) => a - b)) {
      const layer = fx.find((v) => v.startMs <= start && start < v.endMsExclusive);
      const stack = [{ input: spear + f.file, left, top }];
      if (layer) stack.push({ input: spear + layer.file, left: 0, top: 0 });
      const [width, height] = a.presentationCanvas;
      frames.push(
        await sharp({ create: { width, height, channels: 4, background: '#00000000' } })
          .composite(stack)
          .png()
          .toBuffer(),
      );
    }
    t = end;
  }
  return frames;
}
async function sources(dir, act, count, action) {
  let files = Array.from({ length: count }, (_, i) => i + 1),
    video = false,
    reg;
  const anchor = (x, y, scale) => [x - 38 / scale, y - 74 / scale, 1 / scale];
  const skill = act.startsWith('skill/');
  if (undead[dir]) {
    const manifest = json(char + undead[dir] + '/animation_source_registered/source.json');
    const m = skill ? manifest.skillActions?.[act] : manifest.actions[act];
    if (!m) return [];
    reg = anchor(m.referenceCx, m.groundRow, m.scale);
    // Native-alpha takes already include the authored effect and silhouette.
    // Register the entire sheet before trimming so moving crop edges cannot
    // change the subpixel sampling of stationary boots.
    if (m.sourceAlpha) {
      const gif = fs.readFileSync(m.sourceVideo);
      assert.equal(createHash('sha256').update(gif).digest('hex'), m.sourceSha256);
      assert.deepEqual(m.frames.map(f => f.durationMs), action.durationMs);
      assert.deepEqual(m.canvasOrigin, action.canvasOrigin);
      assert.deepEqual(m.sourceCanvas, action.sourceCanvas);
      assert.equal(m.sourceFrames0.length, count);
      return m.sourceFrames0.map((page, i) => ({
        file: { input: gif, page }, reg, canvas: action.sourceCanvas, origin: action.canvasOrigin,
        box: action.frameCropBoxes[i],
      }));
    }
    files = take(m.sourceVideo, m.sourceFrames0);
    video = true;
  } else if (skill) {
    // Use the clean shield masters and the exact registration from export_shield_skill.py.
    // Keep the approved composites when a matching full-resolution FX pass isn't available.
    if (act !== 'skill/skill1' || !['shieldman','shieldman_v2'].includes(dir)) return [];
    const heavy = dir === 'shieldman_v2';
    const base = demo + (heavy ? '人族重装步兵' : '人族盾兵') + '/approved_skill_advance/';
    files = files.map(i=>base+i+'.png');
    reg = heavy ? anchor(404,680,.115) : anchor(401,680,.118);
  } else if (dir === 'oni_samurai') {
    const m = json(oni),
      a = m.takes[act];
    files = take(
      a.sourceVideo,
      a.frames.map((f) => f.sourceFrame0),
    );
    reg = [...m.sourceRegistration.topLeft, m.sourceRegistration.pixelsPerLogicalPx];
    video = true;
  } else if (dir === 'knight_v2') {
    // The final 1x attack has a revised crescent and impact. Keep it until its matching master is available.
    if (act === 'attack') return [];
    const base = demo + '人族皇家骑兵/animation_source_hd/';
    const spec = json(base + 'source.json');
    reg = [-spec.plateOrigin[0] * spec.platesPixelsPerLogicalPixel,
           -spec.plateOrigin[1] * spec.platesPixelsPerLogicalPixel, spec.platesPixelsPerLogicalPixel];
    files = files.map(i => base + act + '/' + i + '.png');
  } else if (dir === 'knight') {
    const m = json(knight + 'source.json').clips[act];
    // Keep the short upswing. The impact crescent needs the full registered
    // canvas in export_battle_137, since the recovery crops cut off its top.
    files = files.map((i) =>
      (act !== 'attack' || i < action.hitFrame) && fs.existsSync(knight + act + '_with_fx/' + i + '.png')
        ? knight + act + '_with_fx/' + i + '.png'
        : knight + act + '/' + i + '.png',
    );
    const k = m.sourcePxPerGamePx,
      s = k / 1.15;
    reg = [m.logicalOriginSourcePx[0] + 38 * (k - s), m.logicalOriginSourcePx[1] + 72 * (k - s), s];
  } else if (dir === 'pikeman_v2') {
    const base = demo + '人族重装枪兵/animation_source/';
    const clip = json(base + 'animation.json').actions[act];
    reg = act === 'attack' ? anchor(529, 695, .112) : anchor(401, 679, .112);
    const layers = (clip.vfxTracks || []).flatMap(track => track.keyframes);
    let t = 0;
    files = [];
    for (const cel of clip.frames) {
      const end = t + cel.durationMs;
      const fx = layers.filter(l => l.startMs <= t && l.endMsExclusive >= end);
      assert(!layers.some(l => l.startMs > t && l.startMs < end || l.endMsExclusive > t && l.endMsExclusive < end));
      files.push(fx.length
        ? await sharp(base + cel.file).composite(fx.map(l => ({input: base+l.file}))).png().toBuffer()
        : base + cel.file);
      t = end;
    }
  } else if (dir === 'pikeman') {
    files = await spearFrames(act);
    reg = anchor(...{ idle: [395, 676, 0.112], run: [414, 674, 0.112], attack: [355, 615, 0.134] }[act]);
  } else if (dir === 'shieldman') {
    const base = shield + 'animation_source_hd/' + act + '/';
    files = files.map((i) =>
      act === 'idle' ? shield + 'idle_' + String(i).padStart(4, '0') + '.png' : base + i + '.png',
    );
    if (act === 'idle') reg = [95, 90, 11.2];
    if (act === 'run') {
      const t = json(base + 'run-design.json').fixedTransform;
      reg = [...t.translation.map((v) => -v / t.scale), 1 / t.scale];
    }
    if (act === 'attack') {
      const t = json(base + 'registration.json');
      reg = [-t.dx / t.scale, -t.dy / t.scale, 1 / t.scale];
    }
  } else if (dir === 'death_knight/registered') {
    files = files.map((i) => char + '死亡骑士/idle_2x/hero_death_knight_' + String(i).padStart(4, '0') + '.png');
    reg = [0, 0, 2];
  } else if (dir === 'archer') {
    const still = 'outputs/弓兵_站立_握弓修正版_预览.png';
    const anim = json(demo + '人族弓兵/approved_frames/source.json')[act];
    if (act === 'idle') files = files.map(() => still);
    else {
      files = take(
        bow +
          (act === 'run'
            ? 'Fixed_camera_full_body_2D_game_2026-12-04T04-14-22.mp4'
            : 'One_uninterrupted__locked_came_2026-12-04T04-22-00.mp4'),
        anim.sourceIndices,
      );
      video = true;
    }
    reg = [75, 63, 646.5 / 76];
    return files.map((file, i) =>
      file && video
        ? { file, reg, video }
        : {
            file: still,
            reg: [100, 84, 862 / 76],
            breath: act === 'idle' ? [0, -0.4, -0.84, -0.4, 0, 0.26][i] : 0,
          },
    );
  } else return [];
  assert.equal(files.length, count, dir + '/' + act);
  return files.map((file) => ({ file, reg, video }));
}

// Source-space chroma removal. The small matte gates extraneous video elements.
// RGB always comes from the original capture, including on thin moving outlines.
function key(src, mask, w, h) {
  const { data } = src,
    [r0, g0, b0] = data;
  const green = g0 > r0 + 40 && g0 > b0 + 30,
    cyan = b0 > r0 + 60 && g0 > r0 + 40,
    white = r0 > 180 && g0 > 180 && b0 > 180;
  const clamp = (n) => Math.max(0, Math.min(1, n));
  for (let j = 0; j < w * h; j++) {
    const m = mask[j * 4 + 3];
    const off = j * 4;
    const rgb = off;
    const r = src.frame[rgb],
      g = src.frame[rgb + 1],
      b = src.frame[rgb + 2];
    let a = 1;
    if (green) {
      a = clamp(1 - (g - Math.max(r, b) - 8) / Math.max(36, g0 - Math.max(r0, b0) - 24));
      if (m < 248) src.frame[off + 1] = Math.min(g, Math.max(r, b) + 7);
    } else if (cyan) {
      a = clamp(1 - (Math.min(b, g) - r - 23) / Math.max(45, Math.min(b0, g0) - r0 - 36));
      if (m < 225) {
        src.frame[off + 1] = Math.min(g, r + 24);
        src.frame[off + 2] = Math.min(b, r + 43);
      }
    } else if (white) {
      a = clamp((Math.max(r0 - r, g0 - g, b0 - b) - 5) / 75);
    }
    // Where original artists removed an object or retained a translucent trail, respect the holdout.
    if ((green || cyan || white) && m > 185) a = Math.max(a, (m - 185) / 70);
    if (!green && !cyan && !white) a = m / 255;
    src.frame[off + 3] = Math.round(255 * Math.min(a, m / 155));
  }
}
// Restore the two composited swooshes that are deliberately absent in the raw videos.
// Follow the project curves in prepare_skeleton_frames and prepare_oni_samurai_video_attack.
async function trail(dir, number, logical, frame, w, h, mask) {
  const skeleton = dir === 'skeleton' || dir === 'skeleton_v2';
  const m = skeleton
    ? json(char + undead[dir] + '/animation_source_registered/source.json').actions.attack.bladeArc
    : json(oni);
  const strength = (skeleton ? m.alphaByFrame : m.attackArcOpacitiesByFrame)[number];
  if (!strength) return;
  let overlay;
  if (!skeleton) {
    // Keep contact fixed while the ice-blue sweep becomes narrower toward its far end.
    const pt = ([x, y], scale) => [77.7 + (x - 77.7) * scale, 68.9 + (y - 68.9) * 1.28];
    const outer = [
      [64.5, 27.5],
      [94, 39],
      [110, 68.1],
      [77.7, 68.9],
    ].map((p) => pt(p, 1.06));
    const inner = [outer[0], pt([84, 44], 0.95), pt([98.5, 63.5], 0.95), outer[3]];
    function band(k, fill, opacity) {
      const b = outer.map((p, j) => p.map((x, c) => x * k + inner[j][c] * (1 - k)));
      return (
        '<path d="M' +
        outer[0] +
        ' C' +
        outer.slice(1).join(' ') +
        ' C' +
        [b[2], b[1], b[0]].join(' ') +
        ' Z" fill="' +
        fill +
        '" opacity="' +
        opacity +
        '"/>'
      );
    }
    const svg =
      '<svg xmlns="http://www.w3.org/2000/svg" width="' +
      w +
      '" height="' +
      h +
      '" viewBox="' +
      logical.join(' ') +
      ' ' +
      w / density +
      ' ' +
      h / density +
      '">' +
      band(0, '#9ebed3', 0.58) +
      band(0.56, '#dbeef7', 0.6) +
      band(0.8, '#fffdf1', 0.91) +
      '</svg>';
    overlay = await sharp(Buffer.from(svg)).ensureAlpha().raw().toBuffer();
  }
  for (let j = 0; j < w * h; j++) {
    const x = logical[0] + ((j % w) + 0.5) / density,
      y = logical[1] + (Math.floor(j / w) + 0.5) / density;
    const i = 4 * j;
    let a = 0;
    if (skeleton) {
      const dx = x - 0.5 - m.center[0],
        dy = y - 0.5 - m.center[1];
      const t = (((Math.atan2(dy, dx) * 180) / Math.PI - m.startDeg + 720) % 360) / (m.endDeg - m.startDeg);
      const d = m.radius - Math.hypot(dx, dy),
        width = m.thickness * Math.pow(t, 0.75);
      if (t > 1 || d < -1 || d > width + 1) continue;
      if (d >= 0 && d < width)
        a =
          strength * Math.pow(1 - d / width, 1.3) * Math.pow(t, 0.9) * Math.pow(Math.min(1, (1 - t) / 0.06), 0.6);
      if (mask[i + 3] > 192 || (mask[i] < 190 && mask[i + 3] > 64)) continue;
    } else {
      if (x < 63 || (y > 61 && (x < 78 || (mask[i] < 128 && mask[i + 3] > 80)))) continue;
      a = (strength * overlay[i + 3]) / 255;
    }
    frame[i] = skeleton ? 255 : overlay[i];
    frame[i + 1] = skeleton ? 255 : overlay[i + 1];
    frame[i + 2] = skeleton ? 255 : overlay[i + 2];
    frame[i + 3] = Math.round(a * 255);
  }
}

async function render(source, logical, old, dir, act, number) {
  const {
    file,
    reg: [x, y, k],
    video,
    breath = 0,
  } = source;
  const original = await pixels(old);
  const [width1x, height1x] = source.canvas || [original.info.width, original.info.height];
  const w = width1x * density, h = height1x * density;
  if (k === density) {
    const t = await sharp(file).metadata();
    assert(t.width === w && t.height === h);
    return fs.readFileSync(file);
  }
  assert(k > density);
  const src = source.canvas
    ? await sharp(file.input, { page: file.page }).ensureAlpha().raw().toBuffer({ resolveWithObject: true })
    : await pixels(file),
    { width, height } = src.info;
  // Sample a single, fixed camera transform for the whole action. Pad overflow transparently.
  const [ox, oy] = source.origin || logical;
  const left = Math.round(x + k * ox),
    top = Math.round(y + k * oy);
  const sw = Math.round((w * k) / density),
    sh = Math.round((h * k) / density);
  const plane = Buffer.alloc(sw * sh * 4);
  const begin = Math.max(0, -left),
    end = Math.min(sw, width - left);
  for (let row = 0; row < sh; row++) {
    const ease = Math.max(0, Math.min(1, (62 - logical[1] - row / k) / 17));
    const sy = top + row - Math.round(breath * k * ease * ease * (3 - 2 * ease));
    if (sy >= 0 && sy < height && end > begin)
      src.data.copy(plane, (row * sw + begin) * 4, (sy * width + left + begin) * 4, (sy * width + left + end) * 4);
  }
  const sampled = png(plane, sw, sh).resize(w, h, { fit: 'fill', kernel: 'lanczos3' });
  if (source.box) {
    const [l, t, r, b] = source.box.map(v => v * density);
    assert.equal(r-l, original.info.width * density);
    assert.equal(b-t, original.info.height * density);
    return sampled.extract({left:l, top:t, width:r-l, height:b-t}).png().toBuffer();
  }
  const frame = await sampled.raw().toBuffer();
  if (video) {
    const mask = await sharp(old).ensureAlpha().resize(w, h).raw().toBuffer();
    key({ ...src, frame }, mask, w, h);
    if (act === 'attack' && (dir === 'skeleton' || dir === 'skeleton_v2' || dir === 'oni_samurai'))
      await trail(dir, number, logical, frame, w, h, mask);
    for (let i = 0; i < frame.length; i += 4) if (!frame[i + 3]) frame[i] = frame[i + 1] = frame[i + 2] = 0;
  }
  return png(frame, w, h).png().toBuffer();
}
function registration(anim, i) {
  const box = anim?.frameCropBoxes?.[i] || anim?.cropBox || [0, 0];
  const [ox, oy] = anim?.canvasOrigin || [0, 0];
  return [box[0] + ox, box[1] + oy];
}
async function exportClip(unit, act, times) {
  const folder = path.join(B, 'battleunits', unit.dir);
  const spec = path.join(folder, 'animation.json');
  const action = act.startsWith('skill/') ? json(path.join(folder,act,'animation.json')).clip
                                          : fs.existsSync(spec) && json(spec).actions[act];
  const src = await sources(unit.dir, act, times.length, action);
  if (!src.length) return;
  const frames = [];
  for (let i = 0; i < times.length; i++) {
    const f = i + 1 + '.png',
      input = path.join(folder, act, f);
    const pos = registration(action, i);
    const bytes = await render(src[i], pos, input, unit.dir, act, i + 1);
    const {
      data,
      info: { width, height },
    } = await pixels(bytes);
    const original = await pixels(input);
    let area = 0,
      match = 0,
      reference = 0,
      mae = 0,
      opaque = 0;
    for (let p = 0; p < width * height; p++) {
      const ref = ((Math.floor(p / width / density) * width) / density + Math.floor((p % width) / density)) * 4;
      const a = data[p * 4 + 3],
        b = original.data[ref + 3];
      if (a >= 96) area++;
      if (b >= 96) reference++;
      if (a >= 96 && b >= 96) match++;
      if (a > 210 && b > 210) {
        for (let c = 0; c < 3; c++) mae += Math.abs(data[4 * p + c] - original.data[ref + c]);
        opaque += 3;
      }
    }
    assert(area && reference && opaque, unit.dir + '/' + act + '/' + f);
    frames.push({ bytes, pos, width, height, overlap: match / (reference + area - match), error: mae / opaque });
  }
  const worst = Math.min(...frames.map((f) => f.overlap)),
    err = Math.max(...frames.map((f) => f.error));
  console.log(unit.dir, act, times.length, 'min IoU', worst.toFixed(3), 'max RGB error', err.toFixed(1));
  assert(worst > 0.79 && err < 30, 'Registration or source changed. Inspect ' + unit.dir + '/' + act);
  for (const [i, f] of frames.entries()) {
    write(path.join(folder, density === 3 ? 'hd3' : 'hd', act, i + 1 + '.png'), f.bytes);
  }
}
(async () => {
  const attackOnly = process.argv.includes('--attack-only');
  const requested = process.argv.slice(2).filter(arg=>arg!=='--skills-only' && arg!=='--attack-only');
  for (const unit of data.units.flatMap(u => [u, u.advPortrait].filter(Boolean))) {
    if (density > 2 && unit.dir === 'death_knight/registered') continue;
    if (requested.length && !requested.includes(unit.dir)) continue;
    if (!process.argv.includes('--skills-only'))
      for (const [act, times] of Object.entries(unit.clips))
        if (times.length && (!attackOnly || act === 'attack')) await exportClip(unit, act, times);
    if (attackOnly) continue;
    for (const clip of unit.skillClips || []) await exportClip(unit, clip.action, clip.durationMs);
  }
})().finally(() => fs.rmSync(temp, { recursive: true, force: true }));
