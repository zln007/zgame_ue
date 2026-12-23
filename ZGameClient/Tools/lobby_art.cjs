// Export the accepted artwork only. No HTML, browser, demo stats or player data at runtime.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require(require.resolve('sharp', {paths:[path.join(__dirname, 'card_art')]}));
const icons = require('./lobby_icons.cjs');
const source = path.resolve(__dirname, '../../../../SrcTexture/ui/lobby_cards_cartoon_v1');
const dest = path.resolve(__dirname, '../Content/B/common/lobby');
const check = process.argv.includes('--check');
const html = fs.readFileSync(path.join(source, 'index.html'), 'utf8');
const start = html.indexOf(',A={');
const atlas = JSON.parse(html.slice(start+3, html.indexOf(';\n', start)));
const grain = html.match(/--grain:url\("data:image\/svg\+xml;base64,([^"]+)"/)[1];
const cards = JSON.parse(fs.readFileSync(path.join(source, 'briefs.json'))).cards;
const png = key => sharp(Buffer.from(atlas[key].split(',')[1], 'base64'));
let count = 0;
async function write(name, artwork) {
  const file = path.join(dest, name+'.png');
  const bytes = await artwork.png().toBuffer();
  if (check) {
    if (!fs.readFileSync(file).equals(bytes)) throw new Error('Stale texture: '+name);
  } else fs.writeFileSync(file, bytes);
  count++;
}
async function build() {
  if (!check) fs.mkdirSync(dest,{recursive:true});
  for (const card of cards) {
    const key = path.basename(card.file,'.png');
    await write('card_'+card.id, png(key));
  }
  for (const name of ['dunes','strait','vista','island','logo']) await write(name,png(name));
  await write('wood',sharp(Buffer.from(grain,'base64'),{density:144}));
  for (const name of ('coin gem star empty check shield stack book meteor swords crown arrow skull human plus '+
       'gem1 gem2 gem3 gem4 close lock advance hp atk def know rate crit reach speed clock job1 job2 job3 job4 job5 job7 job9 trigger modifier condition target action').split(' ')) {
    const svg = '<svg width="256" height="256" viewBox="0 0 100 100" xmlns="http://www.w3.org/2000/svg">'+
      '<g stroke="#29182a" stroke-linejoin="round" stroke-linecap="round" stroke-width="4">'+icons[name]+'</g></svg>';
    await write(name,sharp(Buffer.from(svg)));
  }
  console.log(check?'Verified':'Exported', count, 'lobby assets');
}
build().catch(err=>{console.error(err);process.exitCode=1});
