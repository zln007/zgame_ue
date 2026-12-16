// Export the approved paint master at native resolution. Side walls are drawn by ZTable.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const sharp = require('sharp');
const project = path.resolve(__dirname, '..');
const art = path.resolve(project, '../../../SrcTexture/demo/battle_terrain_kingdomrush');
const output = path.join(project, 'Content/B/textures/pixel45/tiles');
const sprites = require(path.join(art, 'terrain_manifest.json')).sprites;
const master = path.join(art, 'source/paint_master.png');
const width = 224, height = 184;
const pigments = { blue: [80, 101, 129], red: [108, 38, 61] };
const sources = { d: [2, 3], e: [3, 2], f: [3, 1], h: [3, 3] };
const plain = [0, 3];
const cache = new Map();

async function paint([row, col]) {
  const key = row * 4 + col;
  if (cache.has(key)) return cache.get(key);
  const rgb = await sharp(master).extract({ left: 80 + 384 * col, top: 14 + 200 * row, width, height })
    .removeAlpha().raw().toBuffer();
  const field = new Float32Array(width * height);
  const samples = [];
  for (let p = 0; p < field.length; p++) {
    const luma = .2126 * rgb[3*p] + .7152 * rgb[3*p+1] + .0722 * rgb[3*p+2];
    field[p] = luma;
    const x = p % width, y = Math.floor(p / width);
    if (luma < 185 && x > 16 && x < 208 && y > 29 && y < 145) samples.push(luma);
  }
  samples.sort((a, b) => a - b);
  const mid = samples[Math.floor(samples.length / 2)];
  for (let p = 0; p < field.length; p++)
    field[p] = field[p] > 193 ? 1 : Math.pow(Math.max(.48, Math.min(1.43, field[p] / mid)), .72);
  cache.set(key, field);
  return field;
}

async function emit({variant, side, objects, resource}) {
  const base = await paint(plain), field = await paint(sources[variant] || plain);
  const rgba = Buffer.alloc(width * height * 4);
  const tint = pigments[side];
  for (let p = 0; p < field.length; p++) {
    const x = Math.abs(p % width + .5 - width/2);
    const y = Math.floor(p / width) + .5;
    const border = Math.min(112 - x, y - x * .39, 172 - y - x * .42);
    if (border < 0) continue;
    // The painted lip sits outside the playable face. Fade it into the stone before the mesh bevel.
    const rim = Math.min(1, Math.max(0, (border - 7) / 9));
    const calm = variant === 'f' || variant === 'h';
    const radius = ((y - 85)/52)**2 + (x/74)**2;
    const weight = calm ? Math.min(1, .2 + .5 * radius) : 1;
    const light = 1 + rim * (base[p] * (1 - weight) + field[p] * weight - 1);
    for (let i = 0; i < 3; i++) rgba[p * 4 + i] = Math.round(tint[i] * light);
    rgba[p * 4 + 3] = 255;
  }
  const layers = [];
  for (const prop of objects) {
    const png = path.join(art, 'layers', prop.object + '_' + side + '.png');
    const w = Math.round(prop.size[0] * width / 112), h = Math.round(prop.size[1] * height / 96);
    const info = await sharp(png).metadata();
    assert(w <= info.width && h <= info.height);
    layers.push({input: await sharp(png).resize(w, h, {fit:'fill'}).png().toBuffer(),
      left: Math.round(prop.position[0] * width / 112), top: Math.round(prop.position[1] * height / 96)});
  }
  const file = path.join(output, path.basename(resource, '.png') + '_hd.png');
  await sharp(rgba, { raw: {width, height, channels: 4} }).composite(layers).png().toFile(file);
  console.log(side, variant, width, height, layers.length);
}

(async () => {
  const meta = await sharp(master).metadata();
  assert(meta.width === 1536 && meta.height === 1024);
  const tiles = sprites.filter(s => /^[a-j]$/.test(s.variant));
  assert.equal(tiles.length, 20);
  fs.mkdirSync(output, {recursive:true});
  for (const tile of tiles) await emit(tile);
})();
