'use strict';
/**
 * Register knight (1006 / 人族重装骑兵) single-slash attack from transparent attack.gif.
 * Keeps only the first slash (#5-#14) plus clean windup/recovery (#0,#4,#22-#24),
 * dropping the second backhand slash (#15-#21).
 *
 * Outputs:
 *   - SrcTexture/character2/人族重装骑兵/animation_source_registered/hd/attack/1..14.png (343x343)
 *   - SrcTexture/character2/人族重装骑兵/animation_source_registered/attack/1..14.png    (137x137)
 *   - SrcTexture/character2/人族重装骑兵/animation_source_registered/source.json
 *   - ArtSource/battleunits/knight/attack/1..14.png (trimmed fallback; removes stale 15/16)
 *   - ArtSource/battleunits/knight/animation.json   (updates actions.attack only)
 *
 * Usage:
 *   node Tools/prepare_knight_attack.cjs
 *   node Tools/prepare_knight_attack.cjs --check
 */

const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { createHash } = require('node:crypto');
const sharp = require(require.resolve('sharp', { paths: [__dirname, path.join(__dirname, 'card_art')] }));
const { cleanMatte } = require('./battle_sprite.cjs');

const PROJECT = path.resolve(__dirname, '..');
const INPUT_DIR = path.resolve(PROJECT, '../../../SrcTexture/character2/人族重装骑兵');
const DEST_DIR = path.join(INPUT_DIR, 'animation_source_registered');
const GAME_DIR = path.join(PROJECT, 'ArtSource/battleunits/knight');

const CHECK = process.argv.includes('--check');
const SOURCE_ONLY = process.argv.includes('--source-only');

const SIDE = 137;
const HD_SIDE = Math.round(SIDE * 2.5); // 343
const PIVOT = [68.5, 90];

const TAKE = {
  source: 'attack.gif',
  size: [646, 412],
  pages: 25,
  delayMs: 40,
  anchor: [348.6, 408.1],
  ppu: 8.117,
  loop: false,
  ids: [0, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 22, 23, 24],
  times: [50, 50, 55, 45, 45, 45, 45, 45, 45, 45, 50, 40, 40, 40],
  hitFrame: 5, // corresponds to source frame #7
};

const sha = (buf) => createHash('sha256').update(buf).digest('hex');
const jsonBytes = (obj) => Buffer.from(JSON.stringify(obj, null, 2) + '\n');
const sum = (xs) => xs.reduce((a, b) => a + b, 0);

const pending = new Map();
function put(file, bytes) {
  if (fs.existsSync(file) && fs.readFileSync(file).equals(bytes)) return;
  assert(!CHECK, 'Out of sync: ' + file);
  pending.set(file, bytes);
}

function removeStaleFrames(dir, count) {
  if (!fs.existsSync(dir)) return;
  for (const name of fs.readdirSync(dir)) {
    const m = /^(\d+)\.png$/.exec(name);
    if (!m) continue;
    if (Number(m[1]) > count) {
      const full = path.join(dir, name);
      assert(!CHECK, 'Stale frame present: ' + full);
      fs.unlinkSync(full);
    }
  }
}

async function sample(frameBuf, raster, applyMatteCleanup) {
  const [w, h] = TAKE.size;
  const width = Math.round(SIDE * TAKE.ppu);
  const x = Math.round((PIVOT[0] * width) / SIDE - TAKE.anchor[0]);
  const y = Math.round((PIVOT[1] * width) / SIDE - TAKE.anchor[1]);
  assert(x >= 0 && y > 15 && x + w <= width, `Placement out of bounds: x=${x} y=${y} width=${width}`);
  const plate = Buffer.alloc(width * width * 4);
  if (y + h > width) {
    assert(!frameBuf.subarray((width - y) * w * 4).some((v, i) => i % 4 === 3 && v), 'Frame overflows bottom');
  }
  const rows = Math.min(h, width - y);
  for (let j = 0; j < rows; j++) {
    frameBuf.copy(plate, 4 * ((y + j) * width + x), 4 * j * w, 4 * (j + 1) * w);
  }
  const rgba = await sharp(plate, { raw: { width, height: width, channels: 4 } })
    .resize(raster, raster, { kernel: 'lanczos3' })
    .raw()
    .toBuffer();
  if (applyMatteCleanup) cleanMatte(rgba, raster);
  let l = raster, t = raster, r = 0, b = 0, soft = 0;
  for (let i = 0; i < raster * raster; i++) {
    const a = rgba[4 * i + 3];
    if (!a) {
      rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = 0;
      continue;
    }
    const u = i % raster;
    const v = Math.floor(i / raster);
    if (u < l) l = u;
    if (v < t) t = v;
    if (u + 1 > r) r = u + 1;
    if (v + 1 > b) b = v + 1;
    if (a < 255) soft++;
  }
  assert(soft > 100 && Math.min(l, t, raster - r, raster - b) > 1, `Clipped pose: [${l},${t},${r},${b}]`);
  const png = sharp(rgba, { raw: { width: raster, height: raster, channels: 4 } }).png({ compressionLevel: 9 });
  return {
    full: await png.toBuffer(),
    box: [l, t, r, b],
    crop: applyMatteCleanup ? await png.extract({ left: l, top: t, width: r - l, height: b - t }).toBuffer() : undefined,
  };
}

async function main() {
  const gifPath = path.join(INPUT_DIR, TAKE.source);
  const bytes = fs.readFileSync(gifPath);
  const gif = sharp(bytes, { animated: true });
  const { width: w, pageHeight: h, pages, delay, hasAlpha } = await gif.metadata();
  assert.deepEqual([w, h, pages, hasAlpha], [...TAKE.size, TAKE.pages, true], TAKE.source);
  assert(delay.every((ms) => ms === TAKE.delayMs), `Unexpected GIF delays: ${delay}`);

  const pixels = await gif.ensureAlpha().raw().toBuffer();
  const stride = w * h * 4;
  const frameAt = (n) => pixels.subarray(n * stride, (n + 1) * stride);

  assert.equal(TAKE.ids.length, TAKE.times.length);
  const totalMs = sum(TAKE.times);
  const hitTimeMs = sum(TAKE.times.slice(0, TAKE.hitFrame - 1));

  const track = {
    source: TAKE.source,
    sha256: sha(bytes),
    sourceSize: TAKE.size,
    sourceFrameCount: pages,
    loop: TAKE.loop,
    flipped: false,
    pivot: TAKE.anchor,
    pixelsPerUnit: TAKE.ppu,
    hdSide: HD_SIDE,
    hitFrame: TAKE.hitFrame,
    hitTimeMs,
    frames: [],
  };

  const clip = {
    durationMs: TAKE.times,
    loop: TAKE.loop,
    frameCount: TAKE.ids.length,
    frames: TAKE.ids.map((_, i) => `${i + 1}.png`),
    sourceCanvas: [SIDE, SIDE],
    canvasOrigin: [38 - PIVOT[0], 76 - PIVOT[1]],
    frameCropBoxes: [],
    hitFrame: TAKE.hitFrame,
    hitTimeMs,
  };

  for (let i = 0; i < TAKE.ids.length; i++) {
    const srcIdx = TAKE.ids[i];
    const name = `${i + 1}.png`;
    const regular = await sample(frameAt(srcIdx), SIDE, true);
    const hd = await sample(frameAt(srcIdx), HD_SIDE, false);
    put(path.join(DEST_DIR, 'attack', name), regular.full);
    put(path.join(DEST_DIR, 'hd', 'attack', name), hd.full);
    if (!SOURCE_ONLY) put(path.join(GAME_DIR, 'attack', name), regular.crop);
    clip.frameCropBoxes.push(regular.box);
    track.frames.push({
      sourceFrame0: srcIdx,
      sourceTimeMs: sum(delay.slice(0, srcIdx)),
      durationMs: TAKE.times[i],
      sha256: sha(regular.full),
      hdSha256: sha(hd.full),
    });
  }

  const [l, t, r, b] = [0, 1, 2, 3].map((k) =>
    (k < 2 ? Math.min : Math.max)(...clip.frameCropBoxes.map((box) => box[k]))
  );
  clip.cropBox = [l, t, r, b];
  clip.textureSize = [r - l, b - t];
  clip.spriteOffset = [(l + r) / 2 - PIVOT[0], PIVOT[1] - 38 - (t + b) / 2];

  const sourceManifest = {
    unit: 'knight',
    pivot: PIVOT,
    actions: { attack: track },
    skillActions: {},
  };
  put(path.join(DEST_DIR, 'source.json'), jsonBytes(sourceManifest));

  if (!SOURCE_ONLY) {
    const animPath = path.join(GAME_DIR, 'animation.json');
    const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
    anim.actions.attack = clip;
    put(animPath, jsonBytes(anim));
    removeStaleFrames(path.join(GAME_DIR, 'attack'), TAKE.ids.length);
  }
  removeStaleFrames(path.join(DEST_DIR, 'attack'), TAKE.ids.length);
  removeStaleFrames(path.join(DEST_DIR, 'hd', 'attack'), TAKE.ids.length);

  for (const [file, data] of pending) {
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, data);
  }

  console.log(
    `${CHECK ? 'CHECK OK ' : ''}knight attack: ${TAKE.ids.length} frames, ${totalMs} ms, ` +
    `hitFrame=${TAKE.hitFrame} (src #${TAKE.ids[TAKE.hitFrame - 1]}), hitTimeMs=${hitTimeMs} ms, ` +
    `spriteOffset=[${clip.spriteOffset.join(', ')}], pending=${pending.size}`
  );
}

main().catch((err) => {
  console.error(err);
  process.exitCode = 1;
});
