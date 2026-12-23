// Map 103. Preserve the existing panorama UVs and the packed rectangles in ZSunkenPass.cpp.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const sharp = require(require.resolve('sharp', {paths: [__dirname, path.join(__dirname, 'card_art')]}));
const project = path.resolve(__dirname, '..');
const art = path.resolve(project, '../../../SrcTexture/demo/沉沙古关/cartoon_v1/masters');
const destination = path.join(project, 'Content/B/textures/sunken_pass');
const check = process.argv.includes('--check');
const png = {compressionLevel: 9, adaptiveFiltering: true};
const master = name => sharp(path.join(art, name + '.png'), {failOn: 'warning'});

async function panorama() {
  // The shader reads three cloud bands in the top 163 texels. Extend the
  // clamped right edge by one texel without resampling the painted skyline.
  const image = master('desert');
  const {width, height} = await image.metadata();
  assert((width === 1671 || width === 1672) && height === 941, 'Check the desert sky UVs');
  // A changed panorama needs new bands in sunken_pass_sky.hlsl if any
  // sample includes rock, or the clear column contains part of a cloud.
  const sky = await image.clone().extract({left: 0, top: 0, width, height: 163}).removeAlpha().raw().toBuffer();
  for (const [top, bottom, clear, left, right] of [
    [1, 81, 870, 961, 1350], [81, 121, 1017, 726, 956], [121, 163, 1090, 855, 1020]
  ]) {
    let cloud = false;
    for (let y = top; y < bottom; ++y) {
      const row = y * width * 3;
      assert(sky[row + 3 * clear] < 128 && sky[row + 3 * clear + 2] > 225, 'Blocked clear sky column');
      for (let x = left; x < right; ++x) {
        assert(sky[row + 3 * x + 2] > 225, 'Non-sky pixel in cloud strip');
        if (sky[row + 3 * x] > 200) cloud = true;
      }
    }
    assert(cloud, 'Missing cloud in strip starting at ' + top);
  }
  if (width < 1672) image.extend({right: 1, extendWith: 'copy'});
  return image.png(png).toBuffer();
}

async function pack(rects) {
  const layers = [];
  for (const [name, x, y, width, height] of rects) {
    const image = master(name);
    assert((await image.metadata()).hasAlpha, name + ' needs transparency');
    const {data, info} = await image.trim({threshold: 12, background: '#00000000'})
      .resize(width - 16, height - 16, {fit: 'inside', withoutEnlargement: true})
      .png().toBuffer({resolveWithObject: true});
    // Align on the sand, keeping an 8px transparent gutter for oblique mips.
    assert(info.width >= width * .8 && info.height >= height * .7, name + ' does not fit its slot');
    layers.push({input: data, left: x + Math.floor((width - info.width) / 2), top: y + height - 8 - info.height});
  }
  return sharp({create: {width: 2172, height: 724, channels: 4, background: '#00000000'}})
    .composite(layers).png(png).toBuffer();
}

async function main() {
  assert(process.argv.slice(2).every(arg => arg === '--check'), 'Usage: node Tools/export_sunken_pass.cjs [--check]');
  const sand = master('sand');
  const {width, height} = await sand.metadata();
  assert(width === 1254 && height === 1254, 'Unexpected sand tile dimensions');
  const textures = {
    vista: await panorama(),
    sand: await sand.png(png).toBuffer(),
    ruins: await pack([['wall', 6, 202, 1038, 460], ['crag', 1110, 68, 1034, 598]]),
    relics: await pack([['shield', 10, 114, 918, 532], ['spear', 1184, 150, 983, 516]])
  };
  if (!check) fs.mkdirSync(destination, {recursive: true});
  for (const [name, bytes] of Object.entries(textures)) {
    const file = path.join(destination, name + '.png');
    if (!fs.existsSync(file) || !fs.readFileSync(file).equals(bytes)) {
      assert(!check, name + ' is missing or stale');
      fs.writeFileSync(file, bytes);
    }
    console.log(name, bytes.readUInt32BE(16), bytes.readUInt32BE(20), bytes.length);
  }
}
main().catch(error => { console.error(error); process.exitCode = 1; });
