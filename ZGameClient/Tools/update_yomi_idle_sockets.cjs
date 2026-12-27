// Update idle blade sockets in effect/yomi.json for oni_samurai (6->15) and
// oni_samurai_v2 (6->18) by lifting the 6 validated anchors from cropped PNG
// coords to full 343x343 canvas coords, cyclically interpolating across source
// frame indices, projecting into each new cropped frame, and nudging onto the
// nearest opaque steel pixel if needed (strictly checked by prepare_oni_frames).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname, 'card_art')]}));

const project = path.resolve(__dirname, '..');
const repoRoot = path.resolve(project, '../../..');
const scratch = 'C:/Users/admin/.gemini/antigravity/brain/0e41f70e-6eb6-4836-976e-ea19cfb7aba5/scratch';

const CONFIGS = [
  {dir: 'oni_samurai',    name: '鬼武者'},
  {dir: 'oni_samurai_v2', name: '黄泉将军'},
];

function lerp(a, b, t) { return a + (b - a) * t; }

async function updateUnit({dir, name}) {
  const oldYomi = JSON.parse(fs.readFileSync(path.join(scratch, `${dir}.yomi.6.json`), 'utf8'));
  const oldF137 = JSON.parse(fs.readFileSync(path.join(scratch, `${dir}.f137.6.json`), 'utf8'));
  const curYomiPath = path.join(project, 'Content/B/battleunits', dir, 'effect/yomi.json');
  const curYomi = JSON.parse(fs.readFileSync(curYomiPath, 'utf8'));
  const curF137 = JSON.parse(fs.readFileSync(path.join(project, 'Content/B/battleunits', dir, 'frames137/animation.json'), 'utf8'));
  const srcSpec = JSON.parse(fs.readFileSync(path.join(repoRoot, 'SrcTexture/character2', name, 'animation_source_registered/source.json'), 'utf8')).actions.idle;

  const oldN = oldYomi.idle.length;
  const oldPeriod = srcSpec.sourceFrameCount; // 30 or 36
  const oldBoxes = oldF137.actions.idle.frameCropBoxes;
  const curBoxes = curF137.actions.idle.frameCropBoxes;
  assert.equal(oldN, 6);
  assert.equal(curBoxes.length, srcSpec.frames.length);

  // Lift old 6-frame sockets into full 343x343 canvas coordinates
  const oldFull = oldYomi.idle.map((pts, i) => {
    const [bx, by] = oldBoxes[i];
    return [pts[0]+bx, pts[1]+by, pts[2]+bx, pts[3]+by, pts[4]+bx, pts[5]+by];
  });
  // Old frames were evenly spaced [0, step, 2*step, ...]
  const oldSrcIds = Array.from({length: oldN}, (_, i) => i * (oldPeriod / oldN));

  const newIdle = [];
  for (let i = 0; i < curBoxes.length; i++) {
    const sf = srcSpec.frames[i].sourceFrame0;
    // Find bracketing old keyframes cyclically
    let k0 = 0;
    for (let k = 0; k < oldN; k++) {
      if (oldSrcIds[k] <= sf) k0 = k;
    }
    const k1 = (k0 + 1) % oldN;
    const s0 = oldSrcIds[k0];
    const s1 = k1 === 0 ? oldPeriod : oldSrcIds[k1];
    const t = Math.max(0, Math.min(1, (sf - s0) / Math.max(1e-6, s1 - s0)));

    const [bx, by] = curBoxes[i];
    const pts = [];
    for (let c = 0; c < 6; c++) {
      const val = lerp(oldFull[k0][c], oldFull[k1][c], t);
      pts.push(Math.round(val - (c % 2 === 0 ? bx : by)));
    }

    // Verify all 101 parabola samples hit alpha >= 64 in the final cropped PNG
    const file = path.join(project, 'Content/B/battleunits', dir, 'frames137/idle', `${i + 1}.png`);
    const {data, info: {width, height}} = await sharp(file).ensureAlpha().raw().toBuffer({resolveWithObject: true});
    const check = p => {
      for (let j = 0; j <= 100; j++) {
        const u = j / 100;
        const sx = Math.floor(p[0]*(1-u) + p[4]*u + (p[2]-(p[0]+p[4])/2)*4*u*(1-u));
        const sy = Math.floor(p[1]*(1-u) + p[5]*u + (p[3]-(p[1]+p[5])/2)*4*u*(1-u));
        if (sx < 0 || sy < 0 || sx >= width || sy >= height || data[(sy*width+sx)*4+3] < 64) return false;
      }
      return true;
    };
    if (!check(pts)) {
      // Nudge each socket slightly onto nearest opaque pixel (within 4px)
      for (const pair of [0, 2, 4]) {
        const ox = pts[pair], oy = pts[pair+1];
        if (ox>=0 && oy>=0 && ox<width && oy<height && data[(oy*width+ox)*4+3]>=64) continue;
        let best = null, bd = 1e9;
        for (let dy=-5; dy<=5; dy++) for (let dx=-5; dx<=5; dx++) {
          const nx=ox+dx, ny=oy+dy;
          if (nx<0||ny<0||nx>=width||ny>=height) continue;
          if (data[(ny*width+nx)*4+3]>=96 && dx*dx+dy*dy<bd) { bd=dx*dx+dy*dy; best=[nx,ny]; }
        }
        if (best) { pts[pair]=best[0]; pts[pair+1]=best[1]; }
      }
      if (!check(pts)) {
        // Slightly nudge middle/tip inward up to 3px vertically to stay on blade
        let fixed = false;
        for (let dy = -3; dy <= 3 && !fixed; dy++) for (let dx = -3; dx <= 3 && !fixed; dx++) {
          const cand = [pts[0], pts[1], pts[2]+dx, pts[3]+dy, pts[4]+dx, pts[5]+dy];
          if (check(cand)) { cand.forEach((v, idx) => pts[idx] = v); fixed = true; }
        }
        assert(fixed, `Blade socket check failed for ${dir} idle/${i+1}.png: ${JSON.stringify(pts)}`);
      }
    }
    newIdle.push(pts);
  }
  curYomi.idle = newIdle;
  fs.writeFileSync(curYomiPath, JSON.stringify(curYomi, null, 2) + '\n');
  console.log(`${dir}: updated effect/yomi.json idle sockets (${oldN} -> ${newIdle.length} frames)`);
}

(async () => {
  for (const cfg of CONFIGS) await updateUnit(cfg);
})().catch(e => { console.error(e); process.exitCode = 1; });
