// Export only base infantry from the approved transparent masters.
const fs = require('node:fs');
const {runDensity,clarifyRun} = require('./run_sampling.cjs');
const {battleRatio,cleanMatte,sameExport} = require('./battle_sprite.cjs');
const path = require('node:path');
const assert = require('node:assert/strict');
const sharp = require(require.resolve('sharp', {paths: [__dirname, path.join(__dirname, 'card_art')]}));
const project = path.resolve(__dirname, '..');
const read = file => JSON.parse(fs.readFileSync(file, 'utf8'));
const master = path.resolve(project, '../../../SrcTexture/character2/人族盾兵');
const hd = path.join(master, 'animation_source_hd');
const skill = path.resolve(project, '../../../SrcTexture/demo/人族盾兵/approved_skill_advance');
const game = path.join(project, 'Content/B');
const root = path.join(project, 'ArtSource/battleunits/shieldman');
const stage = process.argv.includes('--stage');
const target = stage ? path.join(project,'Saved/Review/Battle137/staging/shieldman/frames137') : path.join(game,'battleunits/shieldman/frames137');
const review = path.join(project, stage ? 'Saved/Review/Battle137/proof-infantry' : 'Saved/Review/Infantry137');
const check = process.argv.includes('--check');
// 137 is the registration canvas, not the texture dimensions or the body height.
const logicalSize = 137, pivot = [68.5, 90], referenceScale = battleRatio;
const size = Math.round(logicalSize * 2.5), density = size / logicalSize;
const run = read(path.join(hd, 'run/run-design.json')).fixedTransform;
const attack = read(path.join(hd, 'attack/registration.json'));
const clips = read(path.join(root, 'animation.json')).actions;
clips['skill/skill1'] = read(path.join(root, 'skill/skill1/animation.json')).clip;
const unit = read(path.join(game, 'config/Landscape.json')).units.find(u => u.dir === 'shieldman');
const timing = {...unit.clips, ...Object.fromEntries(unit.skillClips.map(s => [s.action, s.durationMs]))};
const configs = {
  idle: ['待机', 12, 95, 90, 11.2],
  run: ['跑步', 6, ...run.translation.map(v => -v / run.scale), 1 / run.scale],
  attack: ['普攻', 18, -attack.dx / attack.scale, -attack.dy / attack.scale, 1 / attack.scale],
  'skill/skill1': ['行进举盾', 7, 401 - 38 / .118, 680 - 74 / .118, 1 / .118]
};
const rasterFor = action => action==='run' ? logicalSize*runDensity : size;
function bounds(data, w, h, threshold = 1) {
  let x0 = w, y0 = h, x1 = 0, y1 = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    if (data[4 * (y * w + x) + 3] < threshold) continue;
    x0 = Math.min(x0, x); y0 = Math.min(y0, y);
    x1 = Math.max(x1, x + 1); y1 = Math.max(y1, y + 1);
  }
  assert(x1 > x0 && y1 > y0, 'Empty frame');
  return [x0, y0, x1, y1];
}
// Derive the sampling window independently of the output density from the
// approved pikeman height and the original full-resolution idle cels.
const mean = values => values.reduce((a,b)=>a+b,0) / values.length;
const idleFile = n => path.join(master, 'idle_' + String(n).padStart(4, '0') + '.png');
async function visibleHeight(file) {
  const {data,info} = await sharp(file).ensureAlpha().raw().toBuffer({resolveWithObject:true});
  const [,top,,bottom] = bounds(data,info.width,info.height,96);
  return bottom-top;
}
async function sampling() {
  const spear = path.join(project,'ArtSource/battleunits/pikeman');
  const clip = read(path.join(spear, 'animation.json')).actions.idle;
  const reference = await Promise.all(clip.frames.map(f => visibleHeight(path.join(spear,'hd3/idle',f))));
  const source = await Promise.all(clips.idle.frames.map((_,i) => visibleHeight(idleFile(i+1))));
  const height = mean(reference) / 3 * referenceScale;
  return {height, pitch: height / (mean(source) / configs.idle[4])};
}
async function render(action, i, pitch) {
  const size = rasterFor(action);
  const [, , ox, oy, k] = configs[action];
  const file = action === 'idle' ? idleFile(i)
    : path.join(action === 'skill/skill1' ? skill : path.join(hd, action), i + '.png');
  const {data, info: {width, height, channels}} = await sharp(file).raw().toBuffer({resolveWithObject:true});
  assert(channels === 4 && width >= 768 && height >= 768, file);
  const side = Math.round(logicalSize * k / pitch);
  const left = Math.round(ox + 38 * k - pivot[0] * side / logicalSize);
  const top = Math.round(oy + 76 * k - pivot[1] * side / logicalSize);
  const [l,t,r,b] = bounds(data, width, height);
  assert(l >= left && t >= top && r <= left + side && b <= top + side, 'Clipped source ' + file);
  const plate = Buffer.alloc(side * side * 4);
  for (let y = t; y < b; y++)
    data.copy(plate, 4 * ((y - top) * side + l - left), 4 * (y * width + l), 4 * (y * width + r));
  // Resolve the full-resolution registered plate once, with alpha-aware filtering.
  const {data: rgba, info} = await sharp(plate, {raw:{width:side,height:side,channels:4}})
    .resize(size, size, {kernel:'lanczos3'}).raw().toBuffer({resolveWithObject:true});
  assert.deepEqual([info.width,info.height,info.channels],[size,size,4]);
  if(action==='run')clarifyRun(rgba,size);
  cleanMatte(rgba,size);
  const png=await sharp(rgba,{raw:{width:size,height:size,channels:4}}).png({compressionLevel:9}).toBuffer();
  const box = bounds(rgba, size, size);
  assert(Math.min(box[0],box[1],size-box[2],size-box[3]) >= 2, file + ' edge ' + box);
  assert(rgba.some((a,j) => j%4===3 && a>0 && a<255), 'Missing edge alpha ' + file);
  const [x,y,right,bottom] = box, w = right-x, h = bottom-y;
  const cropped = await sharp(png).extract({left:x,top:y,width:w,height:h}).png({compressionLevel:9}).toBuffer();
  const pixels = await sharp(cropped).raw().toBuffer();
  assert.deepEqual(bounds(pixels,w,h),[0,0,w,h]);
  for (let row=0; row<h; row++)
    assert(pixels.subarray(4*w*row,4*w*(row+1)).equals(rgba.subarray(4*((row+y)*size+x),4*((row+y)*size+right))),file);
  return {png,rgba,box,cropped};
}
function publish(file, bytes) {
  // Leave the editor's asset watcher alone when the export is unchanged.
  if (sameExport(file,bytes)) return;
  // Proofs are local Saved/ artifacts and need not exist in a fresh checkout.
  assert(!check || !file.startsWith(target + path.sep), 'Out of date ' + file);
  fs.mkdirSync(path.dirname(file), {recursive:true});
  fs.writeFileSync(file, bytes);
}
async function proof(action, frames, times) {
  const size = rasterFor(action), raw = {width:size,height:size,channels:4};
  const name = action.split('/').pop();
  const bg = '#475667';
  let elapsed = 0, prior = 0;
  const delay = times.map(ms => {
    elapsed += ms;
    const next = Math.round(elapsed/10)*10, delta = next - prior;
    prior = next;
    return delta;
  });
  const film = Buffer.concat(frames.map(f => f.rgba));
  const gif = await sharp(film, {raw:{...raw, height:size*frames.length, pageHeight:size}})
    .flatten({background:bg}).gif({loop:0, delay, effort:5, keepDuplicateFrames:true}).toBuffer();
  const meta = await sharp(gif, {animated:true}).metadata();
  assert.equal(meta.pages,frames.length);
  assert.deepEqual(meta.delay, delay);
  publish(path.join(review,name+'.gif'), gif);
  const columns = Math.min(6,frames.length), step = size+4;
  const sheet = await sharp({create:{width:columns*step, height:Math.ceil(frames.length/columns)*step,
    channels:4,background:bg}}).composite(frames.map(({png},i)=>({input:png,
    left:(i%columns)*step+2, top:Math.floor(i/columns)*step+2}))).png().toBuffer();
  publish(path.join(review,name+'-sheet.png'),sheet);
  let section = '<section><h2>'+configs[action][0]+'　'+frames.length+' 帧 · '+Math.round(elapsed)+' ms</h2><div>';
  section += '<figure><img src="'+name+'.gif"><figcaption>循环预览</figcaption></figure>';
  for (const [i] of frames.entries()) {
    const src = path.relative(review,path.join(target,action,(i+1)+'.png'));
    const hit = clips[action].hitFrame === i+1 ? ' · 命中' : '';
    const [x,y,right,bottom] = frames[i].box;
    section += '<figure><a style="display:block;width:'+size+'px;height:'+size+'px" href="'+src+'"><img style="position:relative;left:'+x+'px;top:'+y+'px" src="'+src+'"></a><figcaption>'+ (i+1)+' · '+(right-x)+'×'+(bottom-y)+' · '+Math.round(times[i])+' ms'+hit+'</figcaption></figure>';
  }
  return section+'</div></section>';
}
async function main() {
  assert.deepEqual(Object.keys(timing).sort(), Object.keys(configs).sort());
  assert.equal(clips.attack.hitTimeMs,unit.impactMs);
  assert.equal(clips.attack.durationMs.slice(0,clips.attack.hitFrame-1).reduce((a,b)=>a+b),unit.impactMs);
  const {height,pitch} = await sampling();
  const manifest = {unit:unit.dir, size:logicalSize, pivot, density, effectScale:referenceScale, actions:{}};
  const pending = new Map();
  let html = '<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>步兵动作核对</title><style>body{max-width:1210px;margin:36px auto;padding:0 20px;background:#18212d;color:#edf1f6;font:16px system-ui}h2{color:#ffd691;font-size:20px}section{margin-top:38px}div{display:flex;flex-wrap:wrap;gap:10px}figure{margin:0;background:#475667;border-radius:6px;overflow:hidden;text-align:center}figure:first-child{outline:2px solid #ffd691}img{display:block}figcaption{padding:7px;font-size:13px;background:#303e51}</style><h1>基础步兵 · 战场高清帧</h1><p>四组动作共 35 帧。每组首格为循环预览，按 137 × 137 逻辑画布还原脚点，预览使用高清原始像素，点击单帧查看已裁边的透明贴图。普攻第 5 帧在 80 ms 命中。</p>';
  for (const [action, [,count]] of Object.entries(configs)) {
    const clip = clips[action];
    assert.deepEqual(clip.durationMs,timing[action]);
    assert.equal(clip.frameCount,count);
    const frames = [];
    for (let n=1; n<=count; n++) {
      const frame = await render(action,n,pitch);
      frames.push(frame);
      pending.set(path.join(target, action, n+'.png'),frame.cropped);
    }
    if (action === 'idle') {
      const actual = mean(await Promise.all(frames.map(f=>visibleHeight(f.cropped)))) / density;
      console.log('Idle body',actual,'px, target',height.toFixed(2));
      assert(Math.abs(actual-height)<0.75);
    }
    const frameCropBoxes = frames.map(f=>f.box);
    manifest.actions[action] = {frameCropBoxes, durationMs:clip.durationMs, loop:clip.loop,
      hitFrame:clip.hitFrame, hitTimeMs:clip.hitTimeMs};
    if(action==='run')manifest.actions[action].density=runDensity;
    console.log(action, frames.length, frameCropBoxes.map(([x,y,r,b])=>(r-x)+'x'+(b-y)).join(' '));
    html += await proof(action,frames,clip.durationMs);
  }
  for (const [file,bytes] of pending) publish(file,bytes);
  for (const [action, [,count]] of Object.entries(configs))
    assert.equal(fs.readdirSync(path.join(target,action)).filter(f=>f.endsWith('.png')).length,count);
  publish(path.join(target,'animation.json'),Buffer.from(JSON.stringify(manifest,null,2)+'\n'));
  publish(path.join(review,'index.html'),Buffer.from(html+'</html>'));
  console.log(check?'Verified':'Exported',pending.size,'frames, impact',unit.impactMs,'ms');
}
main().catch(error => { console.error(error); process.exitCode=1; });
