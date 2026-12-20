// Offline UE texture export. The renderable frames all come from the full-size masters.
const sharp = require('sharp');
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {smallestBuildingPNG} = require('./building_png.cjs');
const root = path.join(__dirname, '../../..', '..');
const originals = path.join(root, 'SrcTexture/buildings/abbey');
const content = path.join(__dirname, '../Content/B');
const surfaces = {cloister:[2048,682], paving:[1024,1024], ice:[512,512], water:[512,512],
                  lava:[512,512], marsh:[512,512], column:[192,576], rubble:[512,170],
                  marsh_skull:[36,32], marsh_skull_sunk:[36,32]};
const buildings = ['guard_tower','keep','citadel','mine','mine_lv2','barracks','barracks_lv2','crypt','crypt_lv2','watch','spire','spire_lv2','foundry','foundry_lv2','sanctum',
                   'necromancer','necromancer_lv2','grim_reaper',
                   'sanctum_lv2','stables','stables_lv2','archery','archery_lv2','belfry','bastion','orb','lantern','ossuary','ossuary_lv2','roost','roost_lv2','blood_manor','blood_manor_lv2',
                   'nighthall','nighthall_lv2','pagoda','pagoda_lv2','cathedral','cathedral_lv2','belfry_ghost_graveyard','belfry_ghost_graveyard_lv2'];
const masters = {
  tower_120: 'archer_towers_v6/masters/tower_120.png',
  tower_130: 'archer_towers_v6/masters/tower_130.png',
  tower_141: 'thorn_vine_141_v1/masters/tower_141.png',
  tower_142: 'sniper_tower_142_v2/masters/tower_142.png',
  tower_410: 'sentry_towers_v2/masters/tower_410.png',
  tower_430: 'sentry_towers_v2/masters/tower_430.png',
  guard_tower: 'guard_tower_v1/guard_tower.png',
  grim_reaper: 'grim_reaper_lv1_v3/grim_reaper.png',
  pagoda: 'pagoda_lv1_v4/pagoda_source.png',
  pagoda_lv2: 'pagoda_lv2_v2/pagoda_lv2_source.png',
  necromancer: 'necromancer_lv1_v1/necromancer_source.png',
  necromancer_lv2: 'necromancer_lv2_v1/necromancer_lv2_source.png',
  blood_manor: '../vampire_manor_v1/master.png',
  blood_manor_lv2: '../vampire_manor_v1/advanced/master_lv2.png',
  nighthall: 'nighthall_lv1_v2/nighthall_source.png',
  nighthall_lv2: 'nighthall_lv2_v1/nighthall_lv2_source.png',
};
for (const kind of [1, 2, 3, 4, 5]) {
  const forms = kind === 3 ? [10, 20, 30, 41, 42, 43] : [10, 20, 30, 41, 42];
  for (const suffix of forms) {
    const directory = kind === 1 ? 'archer_towers_v5/masters'
      : kind === 2 && suffix !== 10 ? 'cannon_towers_v2/masters'
      : kind === 3 ? 'magic_towers_v2/masters'
      : kind === 5 ? 'bone_towers_v2/masters' : 'towers_p0';
    const key = 'tower_' + (kind * 100 + suffix);
    buildings.push(key);
    masters[key] ??= directory + '/' + key + '.png';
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
    await sharp(source).resize(width, height, {fit:'fill'}).png().toFile(dst);
  } else {
    // Register every foundation on the same 248px baseline. The aspect ratio is preserved.
    assert(meta.hasAlpha, name + ' needs transparency');
    // Keep both levels on the same sampling grid so the lamps and threshold stay pixel-locked.
    const registrations = {
      barracks: {crop:{left:56, top:160, width:1141, height:909}, extra:112, rows:24},
      foundry:  {crop:{left:16, top:230, width:1221, height:863}, extra:160, rows:32},
      // Keep both edges of the plinth and register the astrolabe with ZObservatoryLight.
      spire_lv2: {crop:{left:169, top:4, width:917, height:1210}},
    };
    const registration = meta.width === 1254 && meta.height === 1254 &&
      (registrations[name] || registrations[name.replace(/_lv2$/, '')]);
    const sprite = registration
      ? sharp(source).extract(registration.crop)
      : sharp(source).trim({threshold:12,background:'#00000000'});
    // Leave room for the sentry roof and six pixels of growth per bone tower upgrade.
    const maxHeight = {tower_410: 220, tower_510: 232, tower_520: 238}[name] ?? 244;
    const {data,info} = await sprite
      .resize(244,maxHeight,{fit:'inside',withoutEnlargement:true}).png().toBuffer({resolveWithObject:true});
    const left = Math.floor((width-info.width)/2), top = 248-info.height;
    const layers = [{input:data, left, top}];
    if (registration?.extra && name.endsWith('_lv2')) {
      // Extend the tower above the shared crop without moving the door or lamps.
      const {crop, extra, rows} = registration;
      const tip = await sharp(source).extract({...crop, top:crop.top-extra, height:extra})
        .resize(244,rows,{fit:'inside',withoutEnlargement:true}).png().toBuffer();
      layers.push({input:tip, left, top:top-rows});
    }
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
    console.log(name, info.width, 248 - layers.at(-1).top, 'PNG bytes', registered.length, '->', best.length);
  }
}
(async()=>{
  const check = process.argv.includes('--check');
  const input = process.argv.slice(2).filter(name => name !== '--check');
  const names = input.length ? input : check ? buildings : [...Object.keys(surfaces), ...buildings];
  if (check) assert(names.every(name => buildings.includes(name) || name === 'marsh_skull' || name === 'marsh_skull_sunk'),
    '--check accepts buildings and the two native marsh skull sprites');
  for (const name of names) await exportTexture(name, check);
})();
