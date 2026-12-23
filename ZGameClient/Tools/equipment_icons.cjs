// Render the editable equipment and special-card SVGs directly on each target canvas.
const fs = require('node:fs/promises');
const path = require('node:path');
const sharp = require(require.resolve('sharp', { paths: [__dirname, path.join(__dirname, 'card_art')] }));
const project = path.resolve(__dirname, '..');
const source = path.resolve(project, '../../../SrcTexture/ui/hand_skills');
const icons = path.resolve(project, 'Content/B/card_hd/icons');

async function main() {
  const names = ["death_book","death_crown","death_cloak","death_ring","war_purse","mine_hammer","frost_plate","ice_crest","dawn_blade","march_boot","chest",
    "freeze","camp","swap","alchemy","pawn","allin","learn","movesite","market","emptyhand","dice","shuffle","sacrifice","wild",
    "loan","goldrush","freeplay","recall","gust","decoy","laststand","wheel","return","double","mobilize","totem",
    "blackhole","whitehole","summonneutral","refreshbuildings","fortune",
    "deathnote","underdog","bountyflag","invertstars","formationswap","lifelink","lockdown","spellpact",
    "terrain104","terrain103","terrain101","heavyarmor",
    "soul_flute","feather_robe","hollow_shield","dry_fuse","wax_seal","spell_drop",
    "courage_sword","courage_bow","courage_spear","prayer_cup","revival_crown",
    "muramasa","yomi_mask","yomi_armor","yomi_bracers"];
  const entries = names.map(name => [source, icons, 'skill_' + name]);
  for (const name of ['soul_helm', 'blood_blade', 'night_banner', 'star_compass', 'frost_moon',
    'star_sand', 'dawn_bell', 'wing_aegis', 'grace_harp'])
    entries.push([path.join(source, 'hero_sets'), icons, 'skill_' + name]);
  for (const name of ['buff_106', 'buff_121'])
    entries.push([path.resolve(source, '../buffs'), path.resolve(project, 'Content/B/badges/common'), name]);
  for (const [src, dst, base] of entries) {
    let svg = await fs.readFile(path.join(src, base + '.svg'), 'utf8');
    // Buffer-backed SVG renders have no base directory for resolving local image links.
    if (base === 'skill_muramasa') {
      const imageName = 'skill_muramasa_cartoon.png';
      const master = await fs.readFile(path.join(src, imageName));
      svg = svg.replace('xlink:href="' + imageName + '"', 'xlink:href="data:image/png;base64,' + master.toString('base64') + '"');
    }
    for (const [folder, size] of [[src, 256], [dst, 137]]) {
      const canvas = svg.replace('width="256" height="256"', `width="${size}" height="${size}"`);
      const image = sharp(Buffer.from(canvas));
      const { width, height, hasAlpha } = await image.metadata();
      if (width !== size || height !== size || !hasAlpha) throw new Error(base + ': invalid canvas');
      const data = await image.png({ compressionLevel: 9 }).toBuffer();
      const file = path.join(folder, base + '.png');
      if (data.equals(await fs.readFile(file).catch(e => {
        if (e.code !== 'ENOENT') throw e;
        return Buffer.alloc(0);
      }))) continue;
      if (process.argv.includes('--check')) throw new Error('Out of date: ' + file);
      await fs.writeFile(file, data);
    }
  }
  console.log(`Hand icons: ${entries.length} × 2 canvases`);
}
main().catch(error => { console.error(error); process.exitCode = 1; });
