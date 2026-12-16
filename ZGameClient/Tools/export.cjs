// Offline adapter for the original validated binary table readers.
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const {execFileSync} = require('node:child_process');
const project = path.resolve(__dirname, '..'), root = path.resolve(project, '../../..');
const out = fs.mkdtempSync(path.join(os.tmpdir(), 'zgame-'));
const content = path.join(project, 'Content/B');
const bin = n => fs.readFileSync(path.join(content,'config',n+'.bin'));
const load = n => require(path.join(out,n));
try {
  execFileSync('python3',[path.join(__dirname,'sync_content.py')],{stdio:'inherit'});
  execFileSync('tsc',['--target','ES2020','--module','commonjs','--strict','--skipLibCheck',
    '--outDir',out,'--rootDir','assets/scripts',...['battle/BattleManager','battle/FireballVisual','meta/CareerInfo','meta/SkillInfo','meta/BondInfo','meta/CollectionModel']
    .map(n=>'assets/scripts/'+n+'.ts')],{cwd:root,stdio:'inherit'});
  const b = load('battle/BuildingInfo').decodeBuildingTable(bin('Building'));
  const careers = load('meta/CareerInfo').decodeCareerPack(bin('Career'));
  const rows = careers.rows.filter(r=>!r.disabled);
  const skills = load('meta/SkillInfo');
  const book = {...skills.makeSkillBook(skills.decodeSkillPack(bin('Skill')),careers.enums),trackValues:true};
  function playRule(key) {
    const detail = book.notes.get(key);
    if (!detail) throw Error('请先按 playrule.xlsx 重新导出 Skill.bin，缺少 '+key);
    return detail;
  }
  const flightKey = '移动类型:飞行';
  const flight = {name:flightKey, detail:playRule(flightKey)};
  const battleDeckHint = playRule('战场卡组说明');
  const roster = load('battle/Lineup').buildGmRoster(rows,book.skills);
  const {BOMBER_IMPACT_TICKS}=load('battle/Config');
  // Both forms use the same skill compiler, including priority 1053 over 1015 and form-specific knowledge.
  const bomberRules = ({bomber,blastDamage,blastDamage4}) => bomber && {
    blastDamage,blastDamage4,bomber:{...bomber,impactTicks:BOMBER_IMPACT_TICKS}
  };
  const {CONFIG, MONK_RELEASE_TICKS, MONK_CAST_TICKS, MONK_CAREER}=load('battle/Config');
  const monkRules = unit => unit.monk && {...unit.monk, releaseTicks:MONK_RELEASE_TICKS, castTicks:MONK_CAST_TICKS};
  function chargeRules(row, unit, advanced=false) {
    if (!unit.charge) return;
    const ref=advanced?row.advTrait:row.trait;
    return {...unit.charge,slot:advanced?6:5,active:book.skills.get(ref.id).active};
  }
  const {ANGEL_CAST_TICKS, ANGEL_RELEASE_TICKS}=load('battle/Config');
  const {unitConfigOf,statMulOf}=load('battle/sandbox/SandboxScenario');
  // The GM roster only carries max-star multipliers. Compile each unlock level for saved cards
  // and previews, including the additive advanced trait in the same pass as the star skills.
  function starStats(row,advanced=false) {
    if(row.id!==2001 && row.id!==2002 && row.id!==2003 && row.id!==2004 && row.id!==2005)return;
    return [1,2,3,4].map(stars=>{
      const {hp=1,atk=1,def=1,speed=1}=statMulOf(row,book.skills,advanced,stars)??{};
      return {hp,atk,def,speed};
    });
  }
  function gargoyleRules(row,unit,art,advanced=false) {
    if(row.id!==2004)return;
    const stone=unit.skills?.find(s=>s.id===1023);
    const releaseMs=advanced ? art.impactMs : art.skillClips.find(c=>c.slots.includes(4)).releaseMs;
    if(!stone?.active || stone.slot!==5 || !stone.stoneForm || !releaseMs ||
       unit.attackDamageType!==102 || !unit.rangeBonus || (advanced && !unit.takenMul?.magic))
      throw Error('Incomplete gargoyle skill configuration');
    return {...stone.stoneForm,duration:stone.duration,cooldown:stone.cooldown,
      magic:unit.takenMul?.magic??1,rangeBonus:unit.rangeBonus,releaseMs};
  }
  function vampireRules(row, unit, advanced=false) {
    if(row.id!==2005)return;
    const swarm=unit.skills?.find(s=>s.id===1068);
    const auraSlot=row.skills.findIndex(ref=>ref?.id===1067)+1;
    const v=unit.vampire;
    if(!v?.lifesteal || !v.lifestealAura || !auraSlot || !!v.immortal!==advanced ||
       !swarm?.batSwarm || swarm.active || !swarm.range || !book.buffs.get(119))
      throw Error('Incomplete vampire skill configuration '+JSON.stringify({v,swarm}));
    return {...v,auraSlot,slot:swarm.slot,range:swarm.range,duration:swarm.duration,
      cooldown:swarm.cooldown,...swarm.batSwarm,castTenths:load('battle/Config').VAMPIRE_BAT_SWARM_CAST_TICKS};
  }
  function ghostRules(row, unit) {
    if(row.id!==2003)return;
    const seal=unit.skills?.find(s=>s.seal);
    const drainSlot=row.skills.findIndex(ref=>ref?.id===1064)+1;
    if(!seal?.active || seal.slot!==unit.soulDrain?.sealSlot || !drainSlot ||
        !unit.immune?.includes(101) || !unit.takenMul?.nonPhysical)
      throw Error('Incomplete ghost skill configuration');
    return {immunePhysical:true,nonPhysical:unit.takenMul.nonPhysical,sealSlot:seal.slot,
      duration:seal.seal.seconds,cooldown:seal.cooldown,drainSlot,drain:unit.soulDrain.seconds,
      possessRank:unit.possess?.maxRank??0};
  }
  function zombieRules(row, unit) {
    if(!unit.zombie)return;
    const [infectFlat,infectMaxHpPercent]=book.buffs.get(105).params;
    const [attackDownPercent]=book.buffs.get(107).params;
    const slot=id=>row.skills.findIndex(ref=>ref?.id===id)+1;
    return {...unit.zombie,diseaseSlot:slot(1061),regenSlot:slot(1062),
      infectFlat,infectMaxHpPercent,attackDownPercent};
  }
  function angelRules(row, unit, advanced=false) {
    if(!unit.angel)return;
    // The four-star roster replaces 1018 with 1036. Retain the lower-star version for saved decks.
    const stats=advanced?{...row,...row.adv}:row;
    const basic=unitConfigOf(stats,book.skills,advanced,1).angel.slots.find(s=>s.slot===5);
    if(!basic || basic.angel.effect!=='resurrect')throw Error('Missing angel resurrection');
    return {...unit.angel,slots:[...unit.angel.slots,basic].sort((a,b)=>a.slot-b.slot),
      releaseTicks:ANGEL_RELEASE_TICKS,castTicks:ANGEL_CAST_TICKS};
  }
  const {MAGE_CAREER, MAGE_RELEASE_TICKS, MAGE_CAST_TICKS, MAGE_FIREBALL_TRAVEL_TICKS,
    MAGE_FALL_TICKS, MAGE_METEOR_STEP_TICKS}=load('battle/Config');
  const {fireballReleaseIndex}=load('battle/FireballVisual');
  function mageRules(row, unit) {
    if (!unit.mage) return;
    // The compiled spell list omits passives. Keep their actual unlock levels after slot swaps.
    const passiveSlot = (...ids) => row.skills.findIndex(ref =>
      ref && ids.includes(ref.id) && !book.skills.get(ref.id).active) + 1;
    return {...unit.mage, auraSlot:passiveSlot(1055,3036), markSlot:passiveSlot(1035),
      releaseTicks:MAGE_RELEASE_TICKS, castTicks:MAGE_CAST_TICKS, fireballTravelTicks:MAGE_FIREBALL_TRAVEL_TICKS,
      meteorFallTicks:MAGE_FALL_TICKS, meteorStepTicks:MAGE_METEOR_STEP_TICKS};
  }
  const dirs = {1001:'infantry_training',1002:'infantry_training',1003:'archer_training',
    1004:'priest_chapel',1005:'deathsworn_fire',1006:'cavalry_training',1007:'archmage_idle/idle',
    1008:'angel_cloud/idle',2001:'skeleton_barracks',2002:'zombie_idle/idle',2003:'ghost_crypt',
    2004:'gargoyle_idle/idle',2005:'abbey/blood_manor',2006:'necromancer_idle/body',
    2007:'death_knight_idle/base',2010:'oni_barracks/body'};
  const meta=load('meta/CollectionModel'), info=load('meta/CareerInfo');
  const owned=structuredClone(meta.DEMO_OWNED);
  meta.seedDemoCardMaterials(rows,owned);
  function readClips(dir, row, config) {
    const folder=path.join(content,'battleunits',dir);
    const anim=fs.existsSync(folder+'/animation.json')?require(folder+'/animation.json').actions:{};
    const clips={}, offsets=[];
    for(const action of ['idle','run','attack']){
      const p=folder+'/'+action;
      const count=fs.existsSync(p)?fs.readdirSync(p).filter(f=>/^\d+\.png$/.test(f)).length:0;
      clips[action]=anim[action]?.durationMs??Array(count).fill(120);
      if((!clips[action].length && (action==='idle'||row.id!==2007)) ||
         clips[action].some(ms=>!Number.isFinite(ms)||ms<1))
        throw Error('Missing or invalid battle clip '+p);
      for(let i=1;i<=clips[action].length;i++)fs.accessSync(p+'/'+i+'.png');
      offsets.push(anim[action]?.spriteOffset??[0,0]);
    }
    // One physical track may serve several spell slots. Trait slots 5 and 6 share art.
    const skillClips=[];
    function addSkill(action, slots, finish=false) {
      const p=path.join(folder,action);
      const {clip,staffSocket}=require(path.join(p,'animation.json'));
      const {durationMs,frameCount,loop,spriteOffset}=clip;
      if(!frameCount || durationMs.length!==frameCount || durationMs.some(ms=>!Number.isFinite(ms)||ms<1) ||
         (clip.frameCropBoxes && clip.frameCropBoxes.length!==frameCount) ||
         fs.readdirSync(p).filter(f=>/^\d+\.png$/.test(f)).length!==frameCount)
        throw Error('Invalid skill motion '+p);
      for(let i=1;i<=frameCount;i++)fs.accessSync(path.join(p,i+'.png'));
      if(finish && (!Number.isInteger(clip.hitTimeMs) || clip.hitTimeMs<0 ||
         clip.hitTimeMs>=durationMs.reduce((a,b)=>a+b,0)))throw Error('Invalid charge impact '+p);
      const track={action,slots,finish,durationMs,loop,spriteOffset,hitTimeMs:finish?clip.hitTimeMs:undefined};
      if(row.id===2004 && slots.includes(4))track.releaseMs=clip.releaseTimeMs;
      if(row.id===MAGE_CAREER && slots.includes(5)){
        track.fireballRelease=fireballReleaseIndex(dir);
        if(staffSocket?.points?.length!==frameCount || !staffSocket.points[track.fireballRelease])
          throw Error('Missing fireball casting socket '+p);
        // Staff points are local to the uncropped clip. Rebase them at the common foot pivot.
        track.staff=staffSocket.points.map(([x,y])=>[x-38,76-y]);
      }
      skillClips.push(track);
    }
    for(const action of new Set(row.skillActions.filter(Boolean))){
      // Obsidian gargoyle has one shared melee / sonic attack.
      if(dir==='gargoyle_v2' && action==='skill/skill1')continue;
      const slots=row.skillActions.flatMap((p,i)=>p===action?[i+1]:[]);
      // Both traits share the staff gesture. Use the same fallback for the active spells.
      if(row.id===MAGE_CAREER && slots.includes(1)){
        for(const {slot} of config.mage.slots)
          if(slot<=5 && !row.skillActions[slot-1])slots.push(slot);
      }
      if(slots.includes(5))slots.push(6);
      // Ward uses the same staff gesture unless the artist supplies a fourth-slot clip.
      if(row.id===MONK_CAREER && slots.includes(5) && !row.skillActions[3])slots.push(4);
      addSkill(action,slots);
      if(config.charge && slots.includes(5))addSkill(action+'_1',slots,true);
    }
    const impactMs=anim.attack?.hitTimeMs??anim.attack?.releaseTimeMs;
    let ghostSockets;
    if(row.id===2003){
      const {sockets}=require(path.join(folder,'effect/charge/manifest.json'));
      if(clips.attack.slice(0,sockets.length-1).reduce((x,y)=>x+y,0)!==impactMs)
        throw Error('Ghost hand sockets do not match release pose '+dir);
      ghostSockets=sockets.map(([x,y])=>[+(x-38).toFixed(2),+(38-y).toFixed(2)]);
    }
    return {dir,clips,offsets,impactMs,ghostSockets,skillClips:skillClips.length?skillClips:undefined};
  }
  const units=rows.map(r=>{
    const u=roster['G'+r.id], base=b.rows.find(x=>x.career===r.id);
    const dir=r.id===2007?'death_knight/registered':r.battleUnit;
    const {clips,offsets,impactMs,ghostSockets,skillClips}=readClips(dir,r,u);
    const adv=roster['A'+r.id];
    const advDir=info.battleUnitDir(r,true);
    const advPortrait=advDir && fs.existsSync(path.join(content,'battleunits',advDir,'idle/1.png'))
      ? readClips(advDir,r,adv) : undefined;
    const art=dirs[r.id];
    const body='buildings/'+(art.includes('/')?art:art+'/body_lv1');
    const upgrades={1007:'archmage_observatory_lv2/body',2002:'skeleton_barracks/body_lv2',2004:'gargoyle_lv2/body',
      2005:'abbey/blood_manor_lv2'};
    const upgrade=upgrades[r.id]?'buildings/'+upgrades[r.id]:body.replace(/_lv1$/, '_lv2');
    const advBody=fs.existsSync(path.join(content,upgrade+'.png'))?upgrade:body;
    // Full canvases use footY, cropped bodies use footY minus the crop origin.
    function anchor(sprite,level) {
      fs.accessSync(path.join(content,sprite+'.png'));
      // export_abbey.cjs registers all courtyard buildings on the same 256px canvas.
      if(sprite.startsWith('buildings/abbey/'))return 248/256;
      const manifest=require(path.join(content,path.dirname(sprite),'manifest.json'));
      const form=manifest.forms?.[level-1]??manifest;
      const crop=form.bodyCrop??manifest.bodyCrops?.['lv'+level]??manifest.bodyBox;
      const foot=form.footY??manifest.footY??manifest.foot;
      const ratio=crop?(foot-crop[1])/crop[3]:r.id===1005?1:foot/manifest.canvas;
      if(!Number.isFinite(ratio)||ratio<=0||ratio>1)throw Error('Invalid foot '+sprite);
      return ratio;
    }
    const footRatio=anchor(body,1),advFootRatio=advBody===body?footRatio:anchor(advBody,2);
    const bg=meta.cardScenery(r)??{backdrop:'card-window-bg-ghost-crypt',shadow:'card-unit-shadow'};
    // Some traits have a declared cooldown but no compiled Cocos combat slot yet.
    // A cooldown reduction ("冷却时间减少...") is not a cooldown of its own.
    const slots=u.monk?.slots??u.mage?.slots??u.angel?.slots??u.skills??[];
    const describe=ref=>{
      const {id,name,detail,links,valueRanges}=skills.skillView(ref,book);
      const declared=/冷却(?:时间)?\s*(\d+(?:\.\d+)?)\s*秒/.exec(detail);
      const baseCooldown=slots.find(s=>s.id===id)?.cooldown??(declared?Number(declared[1]):0);
      return {name,detail,links,valueRanges,baseCooldown:baseCooldown||undefined};
    };
    const traits=[r.trait,r.advTrait].map(describe);
    // Existing editor sessions still read the combined lines until the native module reloads.
    const [traitText,advText]=traits.map(t=>t.name+(t.detail?'  '+t.detail:''));
    return {...u,...bomberRules(u),charge:chargeRules(r,u),angel:angelRules(r,u),monk:monkRules(u),mage:mageRules(r,u),id:r.id,art:bg,offsets,stars:owned[r.name].star,shards:owned[r.name].shards,
      advCost:meta.ADV_COST[r.rank],advMats:owned[r.name].advMats,advanced:!!owned[r.name].advanced,
      starStats:starStats(r),gargoyle:gargoyleRules(r,u,{skillClips}),zombie:zombieRules(r,u),vampire:vampireRules(r,u),ghost:ghostRules(r,u),ghostSockets,
      advStats:{...r.adv,starStats:starStats(r,true),gargoyle:gargoyleRules(r,adv,advPortrait,true),...bomberRules(adv),angel:angelRules(r,adv,true),
        pierceChance:adv.archer && !book.skills.get(r.advTrait.id).active ? adv.archer.pierceChance : undefined,
        monk:monkRules(adv),mage:mageRules(r,adv),zombie:zombieRules(r,adv),vampire:vampireRules(r,adv,true),ghost:ghostRules(r,adv),
        ...(adv.charge && {charge:chargeRules(r,adv,true),statMul:adv.statMul,infantryStrikeMul:adv.infantryStrikeMul}),
        fortified:adv.pike?.fortified},advPortrait,
      costs:meta.SHARD_NEED[r.rank],raceName:info.RACE_NAMES[r.race],jobName:info.JOB_NAMES[r.job],
      bio:r.bio,traitText,advText,traits,starSkills:r.skills.map(describe),
      advName:r.advName,scale:r.scale,advScale:r.advScale,dir,body,footRatio,advBody,advFootRatio,clips,impactMs,skillClips,
      buildingHp:base.hp,campUpgradePrice:base.upgradePrice??0,defense:u.defense??0,
      critChance:u.critChance??0,flying:!!r.flying};
  });
  const portraits=units.flatMap(u=>u.advPortrait?[u,u.advPortrait]:[u]);
  const idleLayouts=JSON.parse(execFileSync('python3',[path.join(__dirname,'idle_layout.py')],{
    input:JSON.stringify(portraits.map(u=>[u.dir,u.clips.idle.length])),encoding:'utf8'
  }));
  portraits.forEach((u,i)=>u.idleLayout=idleLayouts[i]);
  const terrain=require(content+'/config/TerrainLayout.json');
  const {entries}=require(content+'/textures/terrain_neutral/manifest.json');
  for(const rule of terrain.rules){
    const variants=['a','b'].map(v=>entries.find(e=>e.type===rule.kind && e.variant===v));
    const {frameCount,fps}=variants[0];
    if(!Number.isInteger(frameCount) || frameCount<=0 || !(fps>0))throw Error('Invalid terrain loop '+rule.kind);
    for(const e of variants){
      if(e.fps!==fps || e.frames.length!==frameCount)throw Error('Mismatched terrain variants '+rule.kind);
      e.frames.forEach((file,i)=>{
        if(file!==rule.kind+'_'+e.variant+'_anim_'+i+'.png')throw Error('Unexpected terrain frame '+file);
        fs.accessSync(path.join(content,'textures/terrain_neutral',file));
      });
    }
    Object.assign(rule,{frameCount,fps});
  }
  const buffs=Array.from(book.buffs.values(),({id,name,sprite})=>({id,name,sprite}));
  const maps=load('battle/MapInfo').decodeMapInfo(bin('MapInfo')).map(m=>({...m,
    horizontal:false,cap:0,cells:terrain.maps.find(t=>t.mapId===m.id)?.cells??[]}));
  maps.push(...require('./landscape_maps.cjs'));
  const data={maps,wallet:meta.DEMO_WALLET,properties:careers.properties,flight,battleDeckHint,units,terrain:terrain.rules,castle:{...CONFIG.buildings.castle,...b.rows.find(x=>x.kind==='castle')},
    mines:[b.rows.find(x=>x.kind==='mine'),b.levels.find(x=>x.kind==='mine')],
    towers:load('battle/TowerInfo').decodeTower(bin('Tower')),
    bonds:load('meta/BondInfo').decodeBond(bin('Bond')),buffs,
    skills:load('battle/ActiveSkillTable').ACTIVE_SKILLS.map(s=>({name:s.name,icon:s.icon,...s.levels[0]})),
    ...load('battle/BuildDrawTable')};
  execFileSync('python3',[path.join(__dirname,'lobby_font.py')],{input:JSON.stringify(data),stdio:['pipe','inherit','inherit']});
  fs.writeFileSync(content+'/config/Landscape.json',JSON.stringify(data,null,2)+'\n');
  console.log(maps.length,'maps',units.length,'units',data.towers.length,'tower levels');
} finally {fs.rmSync(out,{recursive:true,force:true});}
