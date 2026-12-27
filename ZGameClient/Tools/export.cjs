// Offline adapter for the original validated binary table readers.
const fs = require('node:fs'), path = require('node:path'), os = require('node:os');
const {execFileSync} = require('node:child_process');
const project = path.resolve(__dirname, '..'), root = path.resolve(project, '../../..');
const out = fs.mkdtempSync(path.join(os.tmpdir(), 'zgame-'));
const content = path.join(project, 'Content/B');
const battleSource = path.join(project, 'ArtSource/battleunits');
const python = process.env.ZGAME_PYTHON || (process.platform === 'win32' ? 'python' : 'python3');
const tsc = process.env.ZGAME_TSC_JS;
const bin = n => fs.readFileSync(path.join(content,'config',n+'.bin'));
const load = n => require(path.join(out,n));
try {
  execFileSync(python,[path.join(__dirname,'sync_content.py')],{stdio:'inherit'});
  execFileSync(tsc ? process.execPath : 'tsc',[...(tsc ? [tsc] : []),'--target','ES2020','--module','commonjs','--strict','--skipLibCheck',
    '--outDir',out,'--rootDir','assets/scripts',...['battle/BattleManager','battle/FireballVisual','meta/CareerInfo','meta/SkillInfo','meta/CollectionModel']
    .map(n=>'assets/scripts/'+n+'.ts')],{cwd:root,stdio:'inherit'});
  const {BuildingTable,decodeBuildingTable} = load('battle/BuildingInfo');
  const b = decodeBuildingTable(bin('Building'));
  BuildingTable.set(b.rows,'Building.bin',b.levels);
  const careers = load('meta/CareerInfo').decodeCareerPack(bin('Career'));
  const rows = careers.rows.filter(r=>!r.disabled && !r.neutral);
  const neutrals = careers.rows.filter(r=>!r.disabled && r.neutral);
  const skills = load('meta/SkillInfo');
  const book = {...skills.makeSkillBook(skills.decodeSkillPack(bin('Skill')),careers.enums),trackValues:true};
  const rts = JSON.parse(execFileSync(python,[path.join(__dirname,'rts_config.py')],{encoding:'utf8'}));
  const ranges = require('./skill_ranges.cjs')(rts,book);
  // These two tooltip templates still refer to 1026 by its previous name.
  // Resolve it before tokenization so value and link offsets stay valid.
  for (const id of [1044,3054]) {
    const skill=book.skills.get(id);
    if (skill?.desc.includes('亡灵降临'))
      book.skills.set(id,{...skill,desc:skill.desc.replaceAll('亡灵降临',book.skills.get(1026).name)});
  }
  // Older rows spell out the percentage. Keep their text and combat values in sync
  // if the designer has filled in parameter 1 without changing the template yet.
  for (const id of [1013,1030,1031]) {
    const skill=book.skills.get(id);
    if (skill?.params[0]!=null && !skill.desc.includes('{1}'))
      book.skills.set(id,{...skill,desc:skill.desc.replace(/\d+(?:\.\d+)?\s*%/,'{1}%')});
  }
  function playRule(key) {
    const detail = book.notes.get(key);
    if (!detail) throw Error('请先按 playrule.xlsx 重新导出 Skill.bin，缺少 '+key);
    return detail;
  }
  const ruleTip = name => ({name, detail:playRule(name)});
  const flight = ruleTip('移动类型:飞行');
  // The damage rule includes the building modifier. Use it for both the stat and inline links.
  book.notes.set('魔法攻击', playRule('魔法伤害'));
  const magicAttackTip = ruleTip('魔法攻击');
  const siegeAttackTip = ruleTip('攻城攻击');
  const battleDeckHint = playRule('战场卡组说明');
  const roster = load('battle/Lineup').buildGmRoster(rows,book.skills);
  const {BOMBER_IMPACT_TICKS,BOMBER_TRAIT}=load('battle/Config');
  const blastTypes=skills.scanTemplate(book.skills.get(BOMBER_TRAIT).desc)
    .filter(t=>t.k==='dmg').flatMap(t=>t.ids).filter(id=>id!==103 && id!==104);
  if (blastTypes.length!==1 || ![101,102,111].includes(blastTypes[0]))
    throw Error('技能 1015 自爆需要一个伤害类型 [101]、[102] 或 [111]');
  // Keep both forms' base values for previews. Combat applies the formula to attack at detonation.
  const bomberRules = ({bomber,blastDamage,blastDamage4}) => bomber && {
    blastDamage,blastDamage4,bomber:{...bomber,damageType:blastTypes[0],impactTicks:BOMBER_IMPACT_TICKS}
  };
  const {CONFIG, MONK_RELEASE_TICKS, MONK_CAST_TICKS, MONK_CAREER}=load('battle/Config');
  const monkRules = unit => unit.monk && {...unit.monk, slots:ranges.slots(unit.monk.slots,unit.range-1),
    releaseTicks:MONK_RELEASE_TICKS, castTicks:MONK_CAST_TICKS};
  function chargeRules(row, unit, advanced=false) {
    if (!unit.charge) return;
    const ref=advanced?row.advTrait:row.trait;
    return {...unit.charge,slot:advanced?6:5,active:book.skills.get(ref.id).active};
  }
  const {ANGEL_CAST_TICKS, ANGEL_RELEASE_TICKS}=load('battle/Config');
  const {unitConfigOf,statMulOf}=load('battle/sandbox/SandboxScenario');
  function targetJob(skill) {
    const code=/\$(\d+)\$/.exec(skill.desc)?.[1];
    const job=code??Object.keys(info.JOB_NAMES).find(id=>skill.desc.includes(info.JOB_NAMES[id]+'职业'));
    if (!job || !info.JOB_NAMES[job]) throw Error('请检查技能 '+skill.id+' 的克制职业');
    return Number(job);
  }
  // The GM roster only carries max-star multipliers. Compile each unlock level for saved cards
  // and previews, including the additive advanced trait in the same pass as the star skills.
  function starStats(row,advanced=false) {
    if ([1001,1002,1003].includes(row.id)) {
      const stats=advanced?{...row,...row.adv}:row;
      const counter=book.skills.get(row.id===1001?3039:row.trait.id);
      // Zero stars still has hunting or the lower-priority cavalry counter.
      return [0,1,2,3,4].map(stars=>{
        const {infantry,pike,archer}=unitConfigOf(stats,book.skills,advanced,stars);
        const passive=infantry??pike??archer;
        const selected=row.skills.slice(0,stars).reduce((best,ref)=>{
          const skill=book.skills.get(ref?.id);
          return skill?.type===best.type && skill.priority>best.priority ? skill : best;
        },counter);
        let physicalTaken=infantry?.physicalTakenMul??1;
        if (pike?.fortified) {
          const skill=book.skills.get(row.advTrait.id);
          const percent=skill.params[0]??Number(/物理伤害减少\s*(\d+(?:\.\d+)?)\s*%/.exec(skill.desc)?.[1]);
          if (!Number.isFinite(percent) || percent<0 || percent>100)
            throw Error('重装强化-枪 1030 需要参数 1 或说明中的物理减伤百分比');
          physicalTaken=1-percent/100;
        }
        return {hp:passive.hpMul??1,atk:passive.attackMul*(infantry?.damageMul??1),
          def:passive.defenseMul??1,speed:archer?.moveMul??1,physicalTaken,
          cavalryTaken:pike?.cavalryTakenMul??1,
          targetJob:targetJob(selected),jobMul:infantry?.vsAssassinMul??pike?.cavalryDamageMul??archer.huntMul,
          critBonus:archer?archer.critChance-stats.crit/100:0,rangeBonus:archer?.rangeBonus??0};
      });
    }
    if(![2001,2002,2003,2004,2005,2006].includes(row.id))return;
    return [1,2,3,4].map(stars=>{
      const {hp=1,atk=1,def=1,speed=1,knowledge=1}=statMulOf(row,book.skills,advanced,stars)??{};
      return {hp,atk,def,speed,knowledge:row.id===2006?knowledge:undefined};
    });
  }
  function deathKnightRules(row) {
    if (row.id!==2007) return;
    if (row.trait?.id!==1026 || row.advTrait?.id!==1044)
      throw Error('死亡骑士 2007 需要特性 1026 和进阶特性 1044');
    const army=book.skills.get(row.trait.id), commander=book.skills.get(row.advTrait.id);
    const starSkill=id=>{
      const index=row.skills.findIndex(ref=>ref?.id===id);
      if (index<0) throw Error('死亡骑士 2007 的技能1～4 缺少技能 '+id+'，请检查 faction.xlsx 是否漏填或重复');
      return [index+1,book.skills.get(id)];
    };
    const [soulSlot,soul]=starSkill(3054), [fearSlot,fear]=starSkill(3056);
    const [auraSlot,dark]=starSkill(1071), [pactSlot,pact]=starSkill(1072);
    if (!army?.active || !fear?.active || ![commander,soul,dark,pact].every(s=>s && !s.active) ||
        !fear.desc.includes('{buff_id:120}')) throw Error('死亡骑士 2007 主动释放标记或恐惧 Buff 不匹配');
    // skill.xlsx permits an empty target when the description specifies it.
    const allyOnly=pact.target.length ? pact.target.length===1 && pact.target[0]===2 :
      /吞噬[^，。]*友军/.test(pact.desc) && !/敌军|敌人|敌方/.test(pact.desc);
    if (!allyOnly || pact.canDamageBuildings)
      throw Error('死亡契约 1072 的作用对象应填 2 或在说明中明确吞噬友军，不能对建筑造成伤害');
    const [lifetime,armyCooldown]=army.params, [invulnerable]=commander.params, [refund]=soul.params;
    const [fearDuration,fearCooldown]=fear.params, [aura]=dark.params;
    const [heal,attack,pactDuration,pactCooldown]=pact.params;
    const fearChance=book.buffs.get(120)?.params[0];
    const rules={soulSlot,fearSlot,auraSlot,pactSlot,lifetime,armyCooldown,invulnerable,refund,
      fearDuration,fearCooldown,fearChance,aura,heal,attack,pactDuration,pactCooldown,pactRange:ranges.get(1072).cast};
    if(!Object.values(rules).every(v=>Number.isFinite(v) && v>0) || fearChance>100)
      throw Error('死亡骑士技能参数或恐惧概率无效');
    return rules;
  }
  function ghostTamerRules(row, advanced=false) {
    if (row.id!==2013) return;
    if (row.trait?.id!==3074 || row.advTrait?.id!==3079)
      throw Error('御鬼者 2013 需要特性 3074 和进阶特性 3079');
    const trait=book.skills.get(row.trait.id), domain=book.skills.get(row.advTrait.id);
    const starSkill=id=>{
      const index=row.skills.findIndex(ref=>ref?.id===id);
      if (index<0) throw Error('御鬼者 2013 的技能1～4 缺少技能 '+id+'，请检查 faction.xlsx 是否漏填或重复');
      return [index+1,book.skills.get(id)];
    };
    const [blinkSlot,blink]=starSkill(3075), [lifeSlot,life]=starSkill(3076);
    const [killSlot,kill]=starSkill(3077), [enhanceSlot,enhance]=starSkill(3078);
    if (new Set([blinkSlot,lifeSlot,killSlot,enhanceSlot]).size!==4)
      throw Error('御鬼者 2013 的技能1～4 槽位不能重复');
    if (!blink?.active || !domain?.active || ![trait,life,kill,enhance].every(s=>s && !s.active))
      throw Error('御鬼者 2013 主动释放标记不匹配：瞬杀 3075 与多重鬼域 3079 须为 1，其余留空');
    const [hpPercent,drainPercent,executePercent]=trait.params;
    if (!Number.isFinite(executePercent) || executePercent<=0 || executePercent>100)
      throw Error('御鬼之力 3074 参数3（亡灵即死生命百分比）必须大于 0 且不超过 100');
    const [blinkAttackMul,blinkCooldown]=blink.params;
    const [regenPercent,cdReducePercent]=life.params;
    const [attackPercent,critPercent,attackSpeedPercent]=kill.params;
    const [starEnhance,common,rare,epic,legend]=enhance.params;
    const pos=v=>Number.isFinite(v) && v>0;
    if (![hpPercent,drainPercent,blinkAttackMul,blinkCooldown,regenPercent,cdReducePercent,
          attackPercent,critPercent,attackSpeedPercent,starEnhance,common,rare,epic,legend].every(pos) ||
        drainPercent>100 || regenPercent>100 || cdReducePercent>100)
      throw Error('御鬼者 2013 基础或星级技能参数无效');
    const rules={
      absorbRadius:ranges.get(3074).radius, hpPercent, drainPercent, executePercent,
      blinkSlot, blinkActive:true, blinkRange:ranges.get(3075).cast, blinkAttackMul, blinkCooldown,
      lifeSlot, regenPercent, cdReducePercent,
      killSlot, attackPercent, critPercent, attackSpeedPercent,
      enhanceSlot, starEnhance, rankEnhance:[common,rare,epic,legend]
    };
    if (advanced) {
      const [domainRangePerSoul,domainSlowPercent,domainHealReducePercent,domainCooldown,domainDuration]=domain.params;
      if (![domainRangePerSoul,domainSlowPercent,domainHealReducePercent,domainCooldown,domainDuration].every(pos) ||
          !Number.isInteger(domainRangePerSoul) || domainSlowPercent>100 || domainHealReducePercent>100)
        throw Error('半神御鬼者 3079 多重鬼域参数无效');
      Object.assign(rules,{
        domainActive:true, domainBaseRadius:ranges.get(3079).radius,
        domainRangePerSoul, domainSlowPercent, domainHealReducePercent,
        domainCooldown, domainDuration
      });
    }
    return rules;
  }
  function knightTiming(rules, clips) {
    if (!rules) return;
    const gesture=clips?.find(c=>c.slots.includes(5));
    const releaseMs=gesture?.releaseMs, castMs=gesture?.durationMs.reduce((sum,ms)=>sum+ms,0);
    if(!Number.isFinite(releaseMs) || releaseMs<=0 || releaseMs>=castMs)
      throw Error('死亡骑士技能动作释放帧无效');
    return {...rules,releaseMs,castMs};
  }
  function necromancerRules(row) {
    if(row.id!==2006)return;
    const [raise,curse,blast,king]=[row.trait,row.skills[2],row.skills[3],row.advTrait].map(ref=>book.skills.get(ref?.id));
    if(raise?.id!==1025 || curse?.id!==1069 || blast?.id!==1043 || king?.id!==1070 ||
       !raise.active || curse.active || blast.active || king.active || !blast.desc.includes('{buff_id:104}'))
      throw Error('死灵法师 2006 技能配置不匹配，请检查特性 1025、三星 1069、四星 1043 (Buff 104)、进阶特性 1070 和主动释放标记');
    if(![2001,2002].every(id=>rows.some(r=>r.id===id)))
      throw Error('死灵法师召唤需要骷髅 2001 和丧尸 2002');
    const [raiseCooldown]=raise.params, range=ranges.get(1025).cast;
    const [defenseDown,curseCooldown,duration]=curse.params;
    const [blastMultiplier,poisonSeconds,blastCooldown]=blast.params;
    const poisonMaxHpPercent=book.buffs.get(104)?.params[0];
    const [kingCooldown]=king.params;
    if(![blastMultiplier,poisonSeconds,blastCooldown,poisonMaxHpPercent].every(v=>v>0) || poisonMaxHpPercent>100)
      throw Error('Invalid poison blast 1043 or buff 104 parameters');
    if(![raiseCooldown,range,defenseDown,curseCooldown,duration,kingCooldown].every(v=>v>0) || defenseDown>100)
      throw Error('Invalid necromancer skill parameters');
    return {raiseCooldown,range,defenseDown,curseCooldown,duration,kingCooldown,
      blastMultiplier,poisonSeconds,blastCooldown,poisonMaxHpPercent};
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
    return {...v,auraSlot,slot:swarm.slot,range:ranges.get(1068).cast,duration:swarm.duration,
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
      sealRange:ranges.get(1063).cast,possessRange:unit.possess?ranges.get(1040).cast:0,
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
    return {...unit.angel,slots:ranges.slots([...unit.angel.slots,basic].sort((a,b)=>a.slot-b.slot),unit.range-1),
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
    return {...unit.mage, slots:ranges.slots(unit.mage.slots,unit.range-1),
      auraSlot:passiveSlot(1055,3036), markSlot:passiveSlot(1035),
      releaseTicks:MAGE_RELEASE_TICKS, castTicks:MAGE_CAST_TICKS, fireballTravelTicks:MAGE_FIREBALL_TRAVEL_TICKS,
      meteorFallTicks:MAGE_FALL_TICKS, meteorStepTicks:MAGE_METEOR_STEP_TICKS};
  }
  const dirs = {1001:'infantry_training',1002:'infantry_training',1003:'archer_training',
    1004:'priest_chapel',1005:'deathsworn_fire',1006:'cavalry_training',1007:'archmage_idle/idle',
    1008:'angel_cloud/idle',2001:'skeleton_barracks',2002:'zombie_idle/idle',2003:'ghost_crypt',
    2004:'gargoyle_idle/idle',2005:'abbey/blood_manor',2006:'necromancer_idle/body',
    2007:'death_knight_idle/base',2010:'oni_barracks/body',2013:'oni_barracks/body',2014:'abbey/ghost_captain'};
  const meta=load('meta/CollectionModel'), info=load('meta/CareerInfo');
  const owned=structuredClone(meta.DEMO_OWNED);
  meta.seedDemoCardMaterials(rows,owned);
  function readClips(dir, row, config, knight) {
    const folder=path.join(battleSource,dir);
    const anim=fs.existsSync(folder+'/animation.json')?require(folder+'/animation.json').actions:{};
    const clips={}, offsets=[];
    const actions=['idle','run','attack'];
    if(dir==='oni_samurai_v2'){
      // Both swings use the same hit stop and recovery clock, with independent artwork and audio.
      const {attack,attack2}=anim;
      if(!attack2 || attack2.loop || attack.hitTimeMs!==attack2.hitTimeMs ||
         JSON.stringify(attack.durationMs)!==JSON.stringify(attack2.durationMs))
        throw Error('Mismatched Yomi General attack tracks');
      actions.push('attack2');
    }
    for(const action of actions){
      if (row.trait?.id===3072 && action!=='idle') {
        clips[action]=[];
        offsets.push([0,0]);
        continue;
      }
      const p=folder+'/'+action;
      const count=fs.existsSync(p)?fs.readdirSync(p).filter(f=>/^\d+\.png$/.test(f)).length:0;
      clips[action]=anim[action]?.durationMs??Array(count).fill(120);
      if(!clips[action].length ||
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
      if((row.id===2004 && slots.includes(4)) || ([2007,2010,2012].includes(row.id) && slots.includes(5)))
        track.releaseMs=clip.releaseTimeMs;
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
      if(knight && slots.includes(5))
        for(const slot of [knight.fearSlot,knight.pactSlot])if(!row.skillActions[slot-1])slots.push(slot);
      // Ward uses the same staff gesture unless the artist supplies a fourth-slot clip.
      if(row.id===MONK_CAREER && slots.includes(5) && !row.skillActions[3])slots.push(4);
      addSkill(action,slots);
      if(config.charge && slots.includes(5))addSkill(action+'_1',slots,true);
    }
    const impactMs=anim.attack?.hitTimeMs??anim.attack?.releaseTimeMs;
    let ghostSockets;
    if(row.id===2003){
      const {sockets}=require(path.join(content,'battleunits',dir,'effect/charge/manifest.json'));
      if(clips.attack.slice(0,sockets.length-1).reduce((x,y)=>x+y,0)!==impactMs)
        throw Error('Ghost hand sockets do not match release pose '+dir);
      ghostSockets=sockets.map(([x,y])=>[+(x-38).toFixed(2),+(38-y).toFixed(2)]);
    }
    return {dir,clips,offsets,impactMs,ghostSockets,skillClips:skillClips.length?skillClips:undefined};
  }
  const units=rows.map(r=>{
    if (r.attackType === undefined) throw Error('请按 faction.xlsx 重新导出 Career.bin，缺少攻击类型');
    if (!(r.campDuration > 0 && r.adv.campDuration > 0))
      throw Error(r.name + ' 缺少建筑持续时间或进阶建筑持续时间，请重新导出 Career.bin');
    // 3048 now applies its own timed debuff, independently of the blade and its stacks.
    const {yomiNoHeal, ...u}=roster['G'+r.id], base=b.rows.find(x=>x.career===r.id);
    const curse=r.id===2010 ? book.skills.get(r.skills[2]?.id) : undefined;
    const curseSeconds=curse?.params[0];
    if (r.id===2010 && (!u.skills?.some(s=>s.id===3045 && s.slot===5 && s.yomiBlade) ||
        !u.skills.some(s=>s.id===3047 && s.slot===2 && s.attackMul) ||
        !u.skills.some(s=>s.id===3049 && s.slot===4 && s.oniClone)))
      throw Error('鬼武者需要冥炎刀 3045、瞬斩 3047 和鬼分身 3049');
    const dir=r.battleUnit;
    const knight=deathKnightRules(r);
    const {clips,offsets,impactMs,ghostSockets,skillClips}=readClips(dir,r,u,knight);
    const adv=roster['A'+r.id];
    let awakening = adv.skills?.find(s=>s.id===3050);
    if(r.id===2010 && (!awakening?.awaken || !awakening.active || awakening.slot!==6 ||
        !u.ghostCleave || r.skills[0]?.id!==3046 || curse?.id!==3048 || curse.active ||
        !curse.desc.includes('{buff_id:110}') || !(curseSeconds>0) || !book.buffs.get(110)?.sprite))
      throw Error('Invalid Oni Samurai skills or advanced trait');
    if (r.id===2010) {
      // Buff 111 owns the lifetime. Buff 114 still repeats it in its tooltip.
      const blade=book.buffs.get(114);
      const [attackPerStack,yomiSeconds]=book.buffs.get(111)?.params??[];
      const [,maxStacks,blastAttackMul]=blade?.params??[];
      if(!(attackPerStack>0 && yomiSeconds>0 && Number.isInteger(maxStacks) && maxStacks>0 && blastAttackMul>0) ||
          !blade.desc.includes('{buff_id:111}'))
        throw Error('请检查冥炎 111 的攻击力倍率和持续秒数、冥炎刀 114 的层数和爆炸攻击力倍率');
      book.buffs.set(114,{...blade,params:[yomiSeconds,...blade.params.slice(1)]});
      u.skills=u.skills.map(s=>s.id!==3045?s:{...s,yomiBlade:{
        yomiSeconds,maxStacks,blastAttackMul,attackPerStack,damageType:s.yomiBlade.damageType
      }});
      // The mask supports the origin alone or the first ring.
      const mask=book.skills.get(3050);
      const radius=ranges.get(3050).radius;
      if (radius!==0 && radius!==1) throw Error('鬼面觉醒 3050 的作用半径只能为 0 或 1');
      u.skills=u.skills.map(s=>s.id===3047?{...s,range:ranges.get(3047).cast}:s);
      // Buff 112 parameter 2 now increases attack power. Drop the old speed key.
      const {attackSpeedPerTarget:attackPerTarget,...buff}=awakening.awaken;
      if(!Number.isFinite(attackPerTarget) || attackPerTarget<0 || !mask.desc.includes('{buff_id:112}'))
        throw Error('请检查鬼面觉醒 3050 的 Buff 112 引用和鬼面攻击力加成');
      awakening={...awakening,awaken:{...buff,attackPerTarget,radius}};
    }
    const advDir=info.battleUnitDir(r,true);
    const advPortrait=advDir && fs.existsSync(path.join(battleSource,advDir,'idle/1.png'))
      ? readClips(advDir,r,adv,knight) : undefined;
    const art=dirs[r.id];
    const body='buildings/'+(art.includes('/')?art:art+'/body_lv1');
    const upgrades={1007:'archmage_observatory_lv2/body',2002:'skeleton_barracks/body_lv2',2004:'gargoyle_lv2/body',
      2005:'abbey/blood_manor_lv2',2014:'abbey/ghost_captain_lv2'};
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
    const slots=[u,adv].flatMap(form=>form.monk?.slots??form.mage?.slots??form.angel?.slots??form.skills??[]);
    const describe=ref=>{
      const reach = (ref===r.advTrait ? adv.range : u.range)-1;
      const {id,name,detail,links,valueRanges}=ranges.describe(skills.skillView(ref,book),reach);
      const declared=id!==3054 && /冷却(?:时间)?\s*(\d+(?:\.\d+)?)\s*秒/.exec(detail);
      const baseCooldown=slots.find(s=>s.id===id)?.cooldown??(declared?Number(declared[1]):0);
      return {name,detail,links,valueRanges,baseCooldown:baseCooldown||undefined};
    };
    const traits=[r.trait,r.advTrait].map(describe);
    // Bits 0..5 correspond to star skills 1..4, the trait and the advanced trait.
    const buildingDamageMask=[...r.skills,r.trait,r.advTrait].reduce((mask,ref,i)=>
      ref && book.skills.get(ref.id).canDamageBuildings ? mask | (1<<i) : mask,0);
    // Existing editor sessions still read the combined lines until the native module reloads.
    const [traitText,advText]=traits.map(t=>t.name+(t.detail?'  '+t.detail:''));
    return {...u,curseSeconds,...bomberRules(u),charge:chargeRules(r,u),angel:angelRules(r,u),monk:monkRules(u),mage:mageRules(r,u),id:r.id,art:bg,offsets,stars:owned[r.name].star,shards:owned[r.name].shards,
      advCost:meta.ADV_COST[r.rank],advMats:owned[r.name].advMats,advanced:!!owned[r.name].advanced,
      deathKnight:knightTiming(knight,skillClips),ghostTamer:ghostTamerRules(r,false),starStats:starStats(r),necromancer:necromancerRules(r),gargoyle:gargoyleRules(r,u,{skillClips}),zombie:zombieRules(r,u),vampire:vampireRules(r,u),ghost:ghostRules(r,u),ghostSockets,
      advStats:{...r.adv,deathKnight:knightTiming(knight,advPortrait?.skillClips??skillClips),ghostTamer:ghostTamerRules(r,true),awakening,starStats:starStats(r,true),gargoyle:gargoyleRules(r,adv,advPortrait,true),...bomberRules(adv),angel:angelRules(r,adv,true),
        pierceChance:adv.archer && !book.skills.get(r.advTrait.id).active ? adv.archer.pierceChance : undefined,
        monk:monkRules(adv),mage:mageRules(r,adv),zombie:zombieRules(r,adv),vampire:vampireRules(r,adv,true),ghost:ghostRules(r,adv),
        ...(adv.charge && {charge:chargeRules(r,adv,true),statMul:adv.statMul,infantryStrikeMul:adv.infantryStrikeMul}),
        fortified:adv.pike?.fortified},advPortrait,
      costs:meta.SHARD_NEED[r.rank],raceName:info.RACE_NAMES[r.race],jobName:info.JOB_NAMES[r.job],
      bio:r.bio,traitText,advText,traits,starSkills:r.skills.map(describe),buildingDamageMask,
      advName:r.advName,scale:r.scale,advScale:r.advScale,dir,body,footRatio,advBody,advFootRatio,clips,impactMs,skillClips,
      buildingHp:base.hp,campDuration:r.campDuration,campUpgradePrice:base.upgradePrice??0,defense:u.defense??0,
      critChance:u.critChance??r.crit/100,flying:!!r.flying,attackType:r.attackType};
  });
  // Neutrals have no player card. A temporary camp uses the normal building HP fallback.
  const neutralUnits = neutrals.map(r=>{
    if(!r.battleUnit)throw Error(r.name+' 缺少战斗单位目录');
    const u=unitConfigOf(r,book.skills);
    const describe=ref=>ranges.describe(skills.skillView(ref,book),r.range-1);
    let reapChance,reapRadius,judgment;
    if(r.trait?.id===3072){
      const trait=book.skills.get(r.trait.id);
      const [radius,first,interval,windup]=trait?.params??[];
      if(![radius,first,interval,windup].every(v=>Number.isInteger(v)&&v>0&&v<=180) ||
         trait.scope!==radius+1 || !trait.target.includes(6) || windup>=interval || r.moveSpeed!==0 || r.adv.moveSpeed!==0 || r.job!==10)
        throw Error('生命审判 3072 需要有效半径、首轮延时、间隔、预警和静止的规则系单位');
      judgment={radius,first,interval,windup};
    }
    if(r.trait?.id===3057){
      const [percent,radius]=book.skills.get(r.trait.id)?.params??[];
      if(!Number.isFinite(percent) || percent<0 || percent>100)
        throw Error('收割 3057 的参数 1 必须是 0 到 100 的即死概率');
      if(!Number.isInteger(radius) || radius<0)
        throw Error('收割 3057 的参数 2 必须是非负整数格距');
      reapChance=percent/100;
      reapRadius=radius;
    }
    return {...u,id:r.id,neutral:true,advName:r.advName,advStats:{...r.adv},scale:r.scale,advScale:r.advScale,
      raceName:info.RACE_NAMES[r.race],jobName:info.JOB_NAMES[r.job],bio:r.bio,reapChance,reapRadius,judgment,
      traits:[r.trait,r.advTrait].map(describe),starSkills:r.skills.map(describe),
      attackType:r.attackType,critChance:r.crit/100,defense:r.def,flying:r.flying,corpse:r.corpse,
      buildingHp:BuildingTable.hp('barracks',r.id,u.rarity),campDuration:r.campDuration,...readClips(r.battleUnit,r,u)};
  });
  const portraits=[...units,...neutralUnits].flatMap(u=>u.advPortrait?[u,u.advPortrait]:[u]);
  const idleLayouts=JSON.parse(execFileSync(python,[path.join(__dirname,'idle_layout.py')],{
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
  // Equipment tooltips resolve the buff's own parameters without a troop skill.
  const buffs=Array.from(book.buffs.values(),buff=>({
    id:buff.id,name:buff.name,sprite:buff.sprite,
    detail:[105,122].includes(buff.id) ? skills.buffDescription(buff,book) : undefined
  }));
  const maps=load('battle/MapInfo').decodeMapInfo(bin('MapInfo')).map(m=>({...m,
    horizontal:false,cap:0,cells:terrain.maps.find(t=>t.mapId===m.id)?.cells??[]}));
  maps.push(...require('./landscape_maps.cjs'));
  // Race is catalogue metadata. Keep the shared Tower.bin combat record unchanged.
  const towerExtra=JSON.parse(execFileSync(python,['tools/export_tower.py','--ue-extra'],{cwd:root,encoding:'utf8'}));
  const towerTraitCounts=new Map([[3001,1],[3002,0],[3003,2],[3060,2],[3065,1],[3080,1]]);
  const towerSkillCounts=new Map([
    [3011,2],[3012,2],[3013,4],[3014,1],[3021,2],[3022,3],[3023,1],[3024,3],
    [3031,2],[3032,2],[3033,2],[3034,3],[3061,3],[3062,2],[3063,2],[3064,3],
    [3066,2],[3067,2],[3068,3],[3069,1],[3070,2],[3071,1],[3081,0],[3082,1]
  ]);
  const towerCooldownIndex=new Map([
    [3012,1],[3013,2],[3022,2],[3024,2],[3031,1],[3032,1],[3034,1],
    [3061,2],[3062,1],[3064,2],[3068,2],[3071,0]
  ]);
  function towerAbility(id,slot) {
    const rule=book.skills.get(id);
    const count=(slot===0?towerTraitCounts:towerSkillCounts).get(id);
    if (!rule || count===undefined) throw Error('防御塔特性或技能无效 '+id);
    const params=rule.params.slice(0,count);
    if (params.some(p=>!Number.isFinite(p)||p<0) || rule.params.slice(count).some(p=>p!=null))
      throw Error('防御塔技能 '+id+' 应有 '+count+' 个非负参数');
    if ((towerCooldownIndex.has(id) && params[towerCooldownIndex.get(id)]<=0) ||
        ((id===3023 || id===3024) && params[0]<=0))
      throw Error('防御塔技能 '+id+' 的蓄力、发射时长及冷却须大于零');
    if (((id===3003 || id===3060 || id===3069 || id===3070) && !Number.isInteger(params[0])) ||
        (id===3066 && (!Number.isInteger(params[0]) || !params[0] || !params[1] || rule.canDamageBuildings || !rule.target.includes(3))) ||
        (id===3069 && (rule.active || rule.scope || !rule.target.includes(3))) ||
        (id===3070 && params[1]>100) || (id===3071 && rule.scope!==1) ||
        (id===3011 && (params[0]>100 || params[1]<=0)) ||
        (id===3013 && (params[0]<=0 || params[1]>100 || !Number.isInteger(params[3]) || params[3]>255 ||
                       rule.canDamageBuildings || !rule.target.includes(3))) ||
        (id===3014 && (params[0]>100 || rule.active || rule.scope || !rule.target.includes(1))))
      throw Error('请检查防御塔技能 '+id+' 的作用范围、百分比与持续时间');
    const view=skills.skillView({id},book);
    let detail=view.detail.replace(/普通攻击施加debuff[：:]\s*/i,'普攻使')
      .replace(/^施加debuff[：:]\s*/i,'').replace(/防御-(?=\d)/,'防御降低 ')
      .replace(/攻击x(?=\d)/g,'攻击×');
    // Keep the burn tick in the main description too.
    if (id===3021) detail+='，每秒造成 '+skills.fmtNum(params[0])+' 点火焰伤害。';
    const buffId=skills.scanTemplate(rule.desc).find(token=>token.k==='buff')?.id;
    const buffParams=buffId?book.buffs.get(buffId).params.filter(p=>p!=null):[];
    if (detail==='技能说明待配置' || (id===3068 && (buffId!==106 || buffParams.length!==2)) ||
        (id===3069 && (buffId!==120 || buffParams.length!==1)) ||
        ((id===3068 || id===3069) && buffParams.some(p=>p<0 || p>100)))
      throw Error('防御塔技能或状态参数不完整 '+id);
    if (view.links?.some(link=>detail.slice(link.start,link.end)!==link.title))
      throw Error('防御塔技能链接位置与正文不符 '+id);
    return {id,name:view.name,detail,links:view.links,params,buffParams,scope:rule.scope,targetJob:id===3063?targetJob(rule):undefined};
  }
  const towers=load('battle/TowerInfo').decodeTower(bin('Tower'),true).map(tower=>{
    const {race,capacity,cooldown}=towerExtra[tower.id] || {};
    const portal=tower.trait===3080;
    if ((tower.id===343 || tower.skills.includes(3070) || tower.skills.includes(3071)) &&
        (tower.trait!==3003 || tower.skills[0]!==3070 || tower.skills[1]!==3071 ||
         tower.target!==2 || tower.splash!==1 || tower.crit!==0))
      throw Error('黑洞塔须继承秘法光环，技能依次为重力光环和黑洞，整格对地对空 '+tower.id);
    if (race===undefined || tower.skills.some((id,i)=>Boolean(id)!==(tower.level===4 && (!portal || !i))))
      throw Error('防御塔种族或四级技能缺失 '+tower.id);
    if (tower.skills.includes(3023)!==tower.skills.includes(3024))
      throw Error('激光加农炮须同时配置蓄力与激光炮 '+tower.id);
    const abilities=[tower.trait,...tower.skills.filter(Boolean)].map(towerAbility).map(a=>{
      if(a.id===3068) a.scope=ranges.get(a.id).radius+1;
      return ranges.describe(a,tower.range,true);
    });
    if (portal) {
      const build=abilities[0].params[0], cost=abilities[1]?.params[0];
      if (!Number.isInteger(build*20) || build<=0 || build>180 || !capacity || !cooldown ||
          (tower.id===642 && (!Number.isInteger(cost) || cost<1 || cost>capacity)))
        throw Error('请检查传送门工期、名额、冷却及传送塔消耗 '+tower.id);
      abilities[0].params.push(capacity,cooldown,tower.range);
    }
    // The old 16-bit ZTWR field is reserved. Only soldiers use knowledge.
    const {knowledge:reserved,...stats}=tower;
    if (reserved!==0) throw Error('旧版防御塔配置，请重新导出 tower 和 skill');
    const result={...stats,race,abilities};
    // Combat and both tower panels read this effective percentage. Tower.bin holds the base value.
    const headshot=abilities.find(a=>a.id===3014);
    if (headshot) result.crit=Math.min(100,tower.crit+headshot.params[0]);
    if (tower.trait===3001) {
      result.bonusMul=1+abilities[0].params[0]/100;
      result.bonusJob=targetJob(book.skills.get(tower.trait));
    }
    return result;
  });
  const data={maps,wallet:meta.DEMO_WALLET,properties:careers.properties,flight,magicAttackTip,siegeAttackTip,battleDeckHint,units,neutralUnits,terrain:terrain.rules,castle:{...CONFIG.buildings.castle,...b.rows.find(x=>x.kind==='castle')},
    mines:[b.rows.find(x=>x.kind==='mine'),b.levels.find(x=>x.kind==='mine')],
    towers,
    buffs,
    skills:load('battle/ActiveSkillTable').ACTIVE_SKILLS.map(s=>({name:s.name,icon:s.icon,tagline:s.tagline,...s.levels[0]})),
    ...load('battle/BuildDrawTable')};
  data.targetRadius = rts.targetRadius;
  data.skillRadii = ranges.radii;
  const captain=units.find(u=>u.id===2014);
  if(captain){
    const row=rows.find(r=>r.id===2014);
    const refs=[row.trait,...row.skills,row.advTrait];
    const stats=refs.map((ref,index)=>{
      const id=3083+index, skill=book.skills.get(id), n=[6,6,4,4,3,6][index];
      if(ref?.id!==id || !skill || skill.active || skill.params.slice(0,n).some(v=>!Number.isFinite(v)||v<0))
        throw Error('检查幽灵船长的技能顺序、自动施放和参数 '+id);
      return skill.params.slice(0,n);
    });
    const [[ram,ramCD,ramRange,ramRadius,ramStun,sailTime],[cap1,xp,perStar,perRank,range,shellRadius],
      [tideRange,tideRadius,tide,tideCD],[cap3,auraLevel,starBonus,rankBonus],
      [cap4,reviveLevel,reviveCD],[cap5,rays,laser,duration,charge,cooldown]]=stats;
    const caps=[cap1,cap3,cap4,cap5];
    if(rts.shipLevels.length!==5 || !caps.every((x,i)=>Number.isInteger(x)&&x>=1&&x<=5&&(!i||x>=caps[i-1])) ||
       ![auraLevel,reviveLevel,rays,range,xp,perStar,perRank,ramRadius,shellRadius,tideRadius,ramRange,tideRange].every(Number.isInteger) ||
       sailTime<=0 || sailTime>10 || ramStun>180 || shellRadius>64 ||
       auraLevel<1 || auraLevel>cap3 || reviveLevel<1 || reviveLevel>cap4 || rays<1 || rays>6 ||
       Math.min(ramCD,tideCD,reviveCD,charge,cooldown,duration,range,ram,tide,laser,xp)<=0 ||
       Math.max(ramRange,tideRange,ramRadius,tideRadius,range)>64 || !book.skills.get(3088).canDamageBuildings)
      throw Error('幽灵船技能等级、经验、范围、激光方向或计时参数无效');
    captain.ghostFleet={ram,ramCD,ramRange,ramRadius,ramStun,sailTime,cap1,xp,perStar,perRank,range,shellRadius,tideRange,tideRadius,tide,tideCD,
      cap3,auraLevel,starBonus,rankBonus,cap4,reviveLevel,reviveCD,cap5,rays,laser,duration,charge,cooldown,levels:rts.shipLevels};
  }
  for (const u of [...units, ...neutralUnits]) {
    if (!rts.radii[u.id]) throw Error('faction.xlsx 缺少兵种体积 '+u.id);
    [u.collisionRadius,u.advStats.collisionRadius] = rts.radii[u.id];
  }
  execFileSync(python,[path.join(__dirname,'lobby_font.py')],{input:JSON.stringify(data),stdio:['pipe','inherit','inherit']});
  fs.writeFileSync(content+'/config/Landscape.json',JSON.stringify(data,null,2)+'\n');
  console.log(maps.length,'maps',units.length,'units',data.towers.length,'tower levels');
} finally {fs.rmSync(out,{recursive:true,force:true});}
