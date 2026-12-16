// Check exact frame counts and actual encoded pixels; emit an offline contact sheet and timing review.
const fs = require('node:fs'),
  path = require('node:path'),
  assert = require('node:assert/strict');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname, 'card_art')]}));
const project = path.resolve(__dirname, '..'),
  B = path.join(project, 'Content/B');
const data = require(path.join(B, 'config/Landscape.json'));
const all = process.argv.includes('--all');
const out = path.join(project, 'Saved/Review', all ? 'BattleActions' : 'BattleHD3');
const titles = { idle: '待机', run: '跑动', attack: '普攻', 'skill/skill5_1':'冲锋收尾' };
async function verify(unit, act, times) {
  const root = path.join(B, 'battleunits', unit.dir);
  const spec = path.join(root, 'animation.json');
  const a = act.startsWith('skill/') ? require(path.join(root,act,'animation.json')).clip
                                   : fs.existsSync(spec) && require(spec).actions[act];
  const tier = ['hd3','hd',''].find(d=>times.every((_,i)=>fs.existsSync(path.join(root,d,act,(i+1)+'.png'))));
  assert.notEqual(tier,undefined,unit.dir+'/'+act);
  const density = tier==='hd3'?3:tier==='hd'?2:1;
  const dir = path.join(root, tier, act);
  const name = ((all ? unit.dir : unit.dir.split('/')[0]) + '-' + act).replaceAll('/','-');
  const files = fs.readdirSync(dir).filter((f) => f.endsWith('.png'));
  // The legacy subpackage contains five surplus mounted idle files outside the UE manifest.
  if(!tier && act==='idle' && ['knight','knight_v2'].includes(unit.dir))assert(files.length>=times.length,dir);
  else assert.equal(files.length,times.length,dir);
  if(a)assert.deepEqual(a.durationMs,times,dir);
  const list = [];
  for (let i = 0; i < times.length; i++) {
    const file = path.join(dir, i + 1 + '.png');
    const box = a?.frameCropBoxes?.[i] || a?.cropBox || [0, 0];
    const origin = a?.canvasOrigin || [0, 0];
    const {
      data,
      info: { width, height },
    } = await sharp(file).ensureAlpha().raw().toBuffer({ resolveWithObject: true });
    const base = await sharp(path.join(root, act, i + 1 + '.png')).metadata();
    assert.equal(width, base.width * density, file);
    assert.equal(height, base.height * density, file);
    const alpha = data.filter((v, j) => j % 4 === 3);
    const fade = /^deathsworn(_v2)?$/.test(unit.dir) && act==='attack' && i===times.length-1;
    assert((alpha.some(v=>v>0) || fade) && alpha.some(v=>v===0), file);
    const pivot = a?.frames?.[i]?.pivot;
    const x = pivot ? -pivot[0] : a ? density * (box[0]+origin[0]) : -width/2;
    const y = pivot ? -pivot[1] : a ? density * (box[1]+origin[1]) : -height/2;
    list.push({ file, width, height, data, x:Math.round(x), y:Math.round(y), fade });
  }
  const l = Math.min(...list.map((f) => f.x)) - 6,
    t = Math.min(...list.map((f) => f.y)) - 6;
  const w = Math.max(...list.map((f) => f.x + f.width)) - l + 6,
    h = Math.max(...list.map((f) => f.y + f.height)) - t + 6;
  const film = Buffer.alloc(w * h * 4 * list.length, Buffer.from([55, 65, 87, 255]));
  let html =
    '<section id="'+name+'" data-act="'+act.split('/')[0]+'"><h2>' +
    unit.name +
    ' · ' +
    (titles[act] || '技能 · '+act.split('/')[1]) +
    '　' +
    list.length +
    ' 帧　'+ Math.round(times.reduce((x,y)=>x+y,0)) +' ms</h2><div><figure><img loading="lazy" src="' +
    name +
    '.gif"><figcaption>循环预览</figcaption></figure>';
  for (const [i, f] of list.entries()) {
    for (let y = 0; y < f.height; y++)
      for (let x = 0; x < f.width; x++) {
        const p = (y * f.width + x) * 4,
          q = ((i * h + y + f.y - t) * w + x + f.x - l) * 4;
        const k = f.data[p + 3] / 255;
        for (let j = 0; j < 3; j++) film[q + j] = Math.round(film[q + j] * (1 - k) + f.data[p + j] * k);
      }
    html +=
      '<figure><a href="' +
      path.relative(out, f.file) +
      '"><img loading="lazy" src="' +
      path.relative(out, f.file) +
      '"></a><figcaption>' +
      (i + 1) +
      '　' +
      f.width +
      '×' +
      f.height +
      '　' +
      Math.round(times[i]) +
      'ms'+(f.fade?' · 淡出':'')+'</figcaption></figure>';
  }
  await sharp(film, { raw: { width: w, height: h * times.length, channels: 4, pageHeight: h } })
    .gif({ delay: times.map((v) => Math.max(10,Math.round(v/10)*10)), loop: 0, keepDuplicateFrames: true, effort: 3 })
    .toFile(path.join(out, name + '.gif'));
  const meta = await sharp(path.join(out, name + '.gif'), { animated: true }).metadata();
  assert.equal(meta.pages, list.length, name);
  return html + '</div></section>';
}
(async () => {
  fs.mkdirSync(out, { recursive: true });
  let content = '',
    n = 0,
    clips = 0,
    units = 0;
  const variants = data.units.flatMap(u => u.advPortrait ? [u,{...u.advPortrait, name:u.advName}] : [u]);
  if(all) {
    const dir='zombie_v2/decay';
    const motion = require(path.join(B,'battleunits',dir,'animation.json'));
    variants.push({dir, name:'尸王（腐化外观）',clips:Object.fromEntries(Object.entries(motion.actions).map(([k,v])=>[k,v.durationMs]))});
  }
  for (const unit of variants) {
    const folder = unit.dir === 'death_knight/registered' ? 'hd' : 'hd3';
    const root = path.join(B, 'battleunits', unit.dir, folder);
    if (!all && !Object.keys(unit.clips).some(a=>fs.existsSync(path.join(root,a)))) continue;
    units++;
    const entries = Object.entries(unit.clips);
    if(all)for(const s of unit.skillClips||[])entries.push([s.action,s.durationMs]);
    for (const [act, times] of entries) {
      if (!times.length || (!all && !fs.existsSync(path.join(root, act)))) continue;
      content += await verify(unit, act, times);
      n += times.length;
      clips++;
    }
  }
  const total = units + ' 套外观 · ' + clips + ' 组动作 · ' + n + ' 帧';
  console.log(total);
  fs.writeFileSync(
    path.join(out, 'index.html'),
    '<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>战场动作核对</title><style>body{margin:4vw;background:#141929;color:#ecf2ff;font:16px system-ui}h1,h2{color:#ffcf83}section{margin:36px 0}div{display:flex;gap:10px;flex-wrap:wrap;align-items:stretch}figure{margin:0;padding:10px;background:#374157;display:flex;flex-direction:column;align-items:center;justify-content:end;border-radius:7px}figcaption{font-size:13px;padding-top:6px}img{display:block}</style><h1>战场高清动作核对</h1><p>' +
      total +
      '</p><p>左侧为循环 GIF，时间取整至 10 毫秒。点单帧查看透明 PNG。死亡骑士只有待机原片。' +
      (all ? '尸王的原版与战场使用的腐化外观单列。自爆兵与死士的最后一帧为透明淡出。' : '') + '</p>' +
      (all && fs.existsSync(path.join(out,'UE-BattleMotion.mp4')) ? '<p><a style="color:#ffcf83" href="UE-BattleMotion.mp4">查看 UE 战场联播 · 13 套外观 · 待机、移动、普攻和技能</a></p>' : '') +
      '<style>nav{position:sticky;top:0;background:#141929;padding:1em 0}input,select{padding:9px 12px;margin-right:10px;border-radius:6px;color:inherit;border:1px solid #59647e;background:#293349}section{scroll-margin:6em}</style><nav><input placeholder="输入兵种名" type="search"><select><option value="">全部动作</option><option value="idle">待机</option><option value="run">跑动</option><option value="attack">普攻</option><option value="skill">技能</option></select><span></span></nav>' +
      content +
      '<script>const [q,a]=document.querySelectorAll("input,select");function filter(){let n=0;for(const s of document.querySelectorAll("section")){s.hidden=!(s.querySelector("h2").textContent.includes(q.value.trim())&&(!a.value||s.dataset.act===a.value));if(!s.hidden)n++}document.querySelector("nav span").textContent=n+" 组"}q.oninput=a.onchange=filter;filter()</script>' +
      '</html>',
  );
})();
