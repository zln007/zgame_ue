// Offline UE texture export. The renderable frames all come from the full-size masters.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname, 'card_art')]}));
const assert = require('node:assert/strict');
const {smallestBuildingPNG} = require('./building_png.cjs');
const root = path.join(__dirname, '../../..', '..');
const originals = path.join(root, 'SrcTexture/buildings/abbey');
const content = path.join(__dirname, '../Content/B');
const surfaces = {cloister:[2048,682], paving:[1024,1024], ice:[512,512], water:[512,512],
                  lava:[512,512], marsh:[512,512], column:[192,576], rubble:[512,170],
                  marsh_skull:[36,32], marsh_skull_sunk:[36,32]};
const buildings = ['guard_tower','keep','citadel','mine','mine_lv2','barracks','barracks_lv2','crypt','crypt_lv2','watch','spire','spire_lv2','foundry','foundry_lv2','sanctum',
                   'necromancer','necromancer_lv2','grim_reaper','scales_arbiter',
                   'sanctum_lv2','stables','stables_lv2','archery','archery_lv2','belfry','bastion','orb','lantern','lantern_body','lantern_front','ossuary','ossuary_lv2','roost','roost_lv2','blood_manor','blood_manor_lv2',
                   'nighthall','nighthall_lv2','pagoda','pagoda_lv2','ghost_tamer','ghost_tamer_lv2',
                   'ghost_captain','ghost_captain_lv2',
                   'cathedral','cathedral_lv2','belfry_ghost_graveyard','belfry_ghost_graveyard_lv2'];
const masters = {
  keep: 'keep_cartoon_v1/keep_source.png',
  citadel: 'citadel_cartoon_v2/masters/citadel.png',
  guard_tower: 'arms_cartoon_v1/masters/guard_tower.png',
  grim_reaper: 'undead_summons_cartoon_v1/masters/grim_reaper.png',
  scales_arbiter: 'scales_arbiter_cartoon_v1/masters/scales_arbiter.png',
};
// Each pair shares a 248px baseline. The old manual crops would cut the new silhouettes.
const pairs = {
  human_cartoon_v1: ['barracks', 'archery', 'foundry', 'stables', 'spire', 'cathedral'],
  sanctum_cartoon_v2: ['sanctum'],
  undead_graves_cartoon_v1: ['crypt', 'ossuary', 'belfry_ghost_graveyard'],
  undead_keeps_cartoon_v1: ['blood_manor', 'nighthall'],
  undead_spires_cartoon_v1: ['roost', 'necromancer'],
  undead_summons_cartoon_v1: ['pagoda'],
  ghost_tamer_cartoon_v1: ['ghost_tamer'],
  ghost_captain_cartoon_v2: ['ghost_captain'],
  gold_cartoon_v1: ['mine'],
};
for (const [directory, keys] of Object.entries(pairs)) {
  for (const key of keys) for (const level of ['', '_lv2'])
    masters[key + level] = directory + '/masters/' + key + level + '.png';
}
for (const key of ['cloister', 'column', 'rubble', 'paving', 'lantern', 'lantern_body', 'lantern_front', 'ice', 'lava', 'water', 'marsh'])
  masters[key] = 'courtyard_cartoon_v1/masters/' + key + '.png';
const towerSets = {1:'archer_towers_cartoon_v1', 2:'arms_cartoon_v1', 3:'arcane_cartoon_v1',
                   4:'human_cartoon_v1', 5:'arcane_cartoon_v1', 6:'portal_cartoon_v1'};
for (const kind of [1, 2, 3, 4, 5, 6]) {
  const forms = kind === 3 ? [10, 20, 30, 41, 42, 43] : [10, 20, 30, 41, 42];
  for (const suffix of forms) {
    const key = 'tower_' + (kind * 100 + suffix);
    buildings.push(key);
    masters[key] = towerSets[kind] + '/masters/' + key + '.png';
  }
}
async function exportTexture(name, check) {
  const source = path.join(originals, masters[name] || name + '.png');
  const spec = surfaces[name];
  const dir = path.join(content, spec ? 'textures/abbey' : 'buildings/abbey');
  if (!check) fs.mkdirSync(dir, {recursive:true});
  const dst = path.join(dir, name + '.png');
  const meta = await sharp(source).metadata();
  const [width,height] = spec || [256,256];
  assert(meta.width >= width && meta.height >= height, name + ' master too small');
  if (name === 'marsh_skull' || name === 'marsh_skull_sunk' || name === 'grim_reaper') {
    // These sprites are already registered at native size, including their waterline or foundation.
    assert(meta.hasAlpha && meta.width === width && meta.height === height, name);
    if (check) assert(fs.readFileSync(source).equals(fs.readFileSync(dst)), name + ' does not match its master');
    else fs.copyFileSync(source, dst);
  } else if (spec) {
    const surface = await sharp(source).resize(width, height, {fit:'fill'}).png().toBuffer();
    if (check) {
      const live = await sharp(dst).raw().toBuffer({resolveWithObject:true});
      assert(live.info.width === width && live.info.height === height &&
        live.data.equals(await sharp(surface).raw().toBuffer()), name + ' stale terrain');
    } else if (!fs.existsSync(dst) || !surface.equals(fs.readFileSync(dst))) {
      fs.writeFileSync(dst, surface);
    }
  } else if (name === 'lantern_body' || name === 'lantern_front') {
    // Share the exact trim rectangle, scale and 248px baseline placement of masters/lantern.png
    // so body, animated flame and front cage align to 0.0 texel with the original brazier.
    assert(meta.hasAlpha, name + ' needs transparency');
    const refPath = path.join(originals, masters.lantern);
    const refTrim = await sharp(refPath).trim({threshold:12,background:'#00000000'}).toBuffer({resolveWithObject:true});
    const refMeta = await sharp(refPath).metadata();
    assert(meta.width === refMeta.width && meta.height === refMeta.height, name + ' master size mismatch');
    const leftTrim = -refTrim.info.trimOffsetLeft, topTrim = -refTrim.info.trimOffsetTop;
    const cropW = refTrim.info.width, cropH = refTrim.info.height;
    const {data,info} = await sharp(source)
      .extract({left:leftTrim, top:topTrim, width:cropW, height:cropH})
      .resize(244,244,{fit:'inside',withoutEnlargement:true}).png().toBuffer({resolveWithObject:true});
    const left = Math.floor((width-info.width)/2), top = 248-info.height;
    const registered = await sharp({create:{width,height,channels:4,background:'#00000000'}})
      .composite([{input:data, left, top}]).png().toBuffer();
    if (name === 'lantern_body') {
      const refReg = await sharp(path.join(dir, 'lantern.png')).raw().toBuffer();
      const bodyReg = await sharp(registered).raw().toBuffer();
      let maxLowerDiff = 0;
      for (let i = 115 * width * 4; i < refReg.length; ++i)
        maxLowerDiff = Math.max(maxLowerDiff, Math.abs(bodyReg[i] - refReg[i]));
      assert(maxLowerDiff === 0, name + ' drifted from lantern.png lower body: ' + maxLowerDiff);
    }
    const current = fs.existsSync(dst) ? fs.readFileSync(dst) : null;
    const best = await smallestBuildingPNG(registered, current);
    if (check) {
      assert(current && current.equals(best), name + ' missing, stale or not optimised');
    } else if (!current || !current.equals(best)) {
      const staging = dst + '.' + process.pid + '.tmp';
      try {
        fs.writeFileSync(staging, best);
        fs.renameSync(staging, dst);
      } finally {
        fs.rmSync(staging, {force:true});
      }
    }
    console.log(name, info.width, info.height, 'PNG bytes', registered.length, '->', best.length);
  } else {
    // Register every foundation on the same 248px baseline. The aspect ratio is preserved.
    assert(meta.hasAlpha, name + ' needs transparency');
    const sprite = sharp(source).trim({threshold:12,background:'#00000000'});
    // Leave room for the sentry roof and six pixels of growth per bone tower upgrade.
    const maxHeight = {tower_410: 220, tower_510: 232, tower_520: 238}[name] ?? 244;
    const {data,info} = await sprite
      .resize(244,maxHeight,{fit:'inside',withoutEnlargement:true}).png().toBuffer({resolveWithObject:true});
    const left = Math.floor((width-info.width)/2), top = 248-info.height;
    const layers = [{input:data, left, top}];
    const registered = await sharp({create:{width,height,channels:4,background:'#00000000'}})
      .composite(layers).png().toBuffer();
    const alpha = await sharp(registered).extractChannel('alpha').raw().toBuffer();
    assert(alpha.some(v=>v>248) && alpha.slice(248*256).every(v=>v===0), name);
    assert(info.width >= 115, name + ' footprint too narrow');
    const current = fs.existsSync(dst) ? fs.readFileSync(dst) : null;
    const best = await smallestBuildingPNG(registered, current);
    if (check) {
      assert(current && current.equals(best), name + ' missing, stale or not optimised');
    } else if (!current || !current.equals(best)) {
      const staging = dst + '.' + process.pid + '.tmp';
      try {
        fs.writeFileSync(staging, best);
        fs.renameSync(staging, dst);
      } finally {
        fs.rmSync(staging, {force:true});
      }
    }
    console.log(name, info.width, info.height, 'PNG bytes', registered.length, '->', best.length);
  }
}
(async()=>{
  const check = process.argv.includes('--check');
  const input = process.argv.slice(2).filter(name => name !== '--check');
  const names = input.length ? input : check ? buildings : [...Object.keys(surfaces), ...buildings];
  assert(names.every(name => buildings.includes(name) || Object.hasOwn(surfaces, name)), 'unknown Abbey sprite');
  for (const name of names) await exportTexture(name, check);
})();
