// UE range data comes from the workbook, never from a localized sentence.
// A ranged spell has two distances: selection from the caster and effect from the centre.
module.exports = function skillRanges({skillRanges: rows, targetRadius}, book) {
  const get = id => {
    if (!rows[id]) throw Error('skill.xlsx 缺少范围配置 '+id);
    return rows[id];
  };
  function expect(id,center,shape,radius,cast) {
    const r=get(id);
    if(r.center!==center || r.shape!==shape || radius!=null && r.radius!==radius ||
       cast!=null && r.cast!==cast)
      throw Error('skill.xlsx '+id+' 与战斗规则不符，应为 '+[cast,center,shape,radius].filter(v=>v!=null).join(' / '));
  }
  // These skills have a dedicated solver. Reject an incompatible diagram instead of silently mislabelling hits.
  const radii={};
  const circles=[1056,1017,1048,1053,1036,3043,1039,1068,1043,1069,3056];
  for(const id of [...circles,3035,1055,1067,1071,3053,3054,1026,3086]) {
    const self=[1055,1067,1071,1039,3053,3054,1053,3086].includes(id);
    const circle=circles.includes(id);
    expect(id,self?'自身':'目标',circle?'圆形':'方形');
    const radius=get(id).radius;
    if(!Number.isFinite(radius) || radius>8 || circle && radius<0.01)
      throw Error('skill.xlsx '+id+' 作用半径超过 8 格或无效');
    radii[id]=radius;
  }
  expect(1044,'目标','方形',radii[1026],'普攻');
  expect(1014,'自身','脚点圆',get(1014).cast);
  expect(3050,'自身','方形');
  for(const id of [3074,3079]) expect(id,'自身','方形',null,'自身');
  const impact=book.skills.get(1056).params[5];
  if(!Number.isFinite(impact) || impact<.01 || impact>8) throw Error('陨石参数6须填单颗作用半径（0.01～8 格）');
  radii['1056_hit']=impact;
  if(!book.skills.get(1040).active) throw Error('附身须开启主动释放，由死亡触发选取目标');
  for(const id of [3002,3012,3021,3032,3041,3046,3057,3062,3071]) expect(id,'目标','圆形',targetRadius);
  for(const id of [3003,3060,3069,3070]) expect(id,'自身','圆形',book.skills.get(id).params[0]);
  expect(3022,'目标','方形',1);
  expect(3068,'目标','圆形');
  if(!Number.isInteger(get(3068).radius)) throw Error('衰亡钟声半径应为整数格');
  for(const id of [3080,3081,3082,3065]) expect(id,'自身','方形','塔射程');
  // Dedicated skills still read these parameters at runtime and/or print them in their descriptions.
  for(const [id,cast,size] of [[3083,2,3],[3084,4,5],[3085,0,1]]) {
    const params=book.skills.get(id).params;
    expect(id,'目标',id===3085?'方形':'脚点圆',params[size],params[cast]);
  }
  for(const [id,i] of [[1018,1],[1025,1],[1036,1],[1056,4],[1068,3],[3013,3],[3040,2],[3043,4],[3057,1]]) {
    if(get(id).cast!==book.skills.get(id).params[i])
      throw Error('skill.xlsx '+id+' 施法距离须与参数'+(i+1)+'一致');
  }
  for(const id of [1018,1025,3013,3040,3047]) expect(id,'目标','单体');
  for(const id of [1074,1075]) expect(id,'目标','单体',null,'普攻');
  for(const id of [1026,1043,1045,1069,1073,3041,3046,3056])
    if(get(id).cast!=='普攻') throw Error('skill.xlsx '+id+' 施法距离沿用普攻');
  for(const id of [1045,1073]) expect(id,'目标','方形',0);
  for(const id of [1019,1076,1077,1079]) expect(id,'自身','方形',1);
  for(const id of [1028,1046]) expect(id,'自身','全场',null,'全场');
  for(const id of [3031,3034,3061,3066]) expect(id,'目标','单体',null,'塔射程');
  expect(3024,'自身','直线',null,'整排');
  expect(3064,'自身','直线',null,'塔射程');
  expect(3088,'自身','射线',null,'自身');
  for(const id of [3047,3075,1040,3044,1063,1072]) {
    expect(id,'目标','单体');
    if(!Number.isInteger(get(id).cast) || get(id).cast<=0) throw Error('skill.xlsx '+id+' 的施法距离必须是正整数格');
  }
  for(const id of [1014,1017,1048,3035]) {
    const cast=get(id).cast;
    if(!Number.isFinite(cast) && cast!=='普攻') throw Error('skill.xlsx '+id+' 施法距离须填格数或普攻');
  }
  for(const id of [1023,1042,1066,1070,3037,3045]) expect(id,'自身','自身',null,'自身');
  expect(3072,'自身','方形',book.skills.get(3072).params[0]);
  expect(3053,'自身','方形',null,'全场');
  expect(3049,'自身','方形',1);
  for(const id of [1015,3052]) expect(id,'自身','方形',0);
  for (const key of book.skills.keys()) {
    if(!(key in rows)) throw Error('请先同步 skill.xlsx 和 Skill.bin，缺少 '+key);
    const info=rows[key];
    if(!info) continue;
    if(info.shape==='自身' && (info.cast!=='自身' || info.center!=='自身') ||
       info.shape==='单体' && info.center!=='目标' ||
       info.center==='自身' && ![1014,3024,3053,3064].includes(key) &&
          info.cast!==(info.shape==='全场'?'全场':'自身'))
      throw Error('skill.xlsx 范围与施法方式冲突 '+key);
  }
  // The combat adapter consumes slots for both forms, including older decks with fewer stars.
  const slots=(list,reach)=>list.map(slot=>{
    const r=get(slot.id);
    if(r.cast==='自身') return slot;
    const range=r.cast==='全场'?255:r.cast==='普攻'?reach:r.cast;
    if(!Number.isFinite(range)) throw Error('兵种技能施法距离无效 '+slot.id);
    return {...slot,range};
  });
  // Text-only clients (including an already running editor) render the same cell centres.
  // Keep the graphic client free of these rows, including when reading earlier exports.
  function gridText(shape, center, radius, info, note) {
    const circle=shape==='圆形'||shape==='脚点圆';
    if(!circle && shape!=='方形' && shape!=='邻格') return;
    const half=Math.min(8, Math.max(1,Math.ceil(radius)));
    const rows=[];
    for(let y=-half;y<=half;y++){
      const marks=[];
      for(let x=-half;x<=half;x++){
        const middle=x===0&&y===0;
        const inside=circle ? x*x+y*y<=radius*radius :
          (!middle||shape!=='邻格') && Math.max(Math.abs(x),Math.abs(y))<=radius;
        marks.push(!inside?'×':middle?'★':'√');
      }
      rows.push(marks.join(half<=2?'  ':half===3?' ':''));
    }
    const label=(center==='自身'?'自身':'目标格')+'为中心';
    const captions=[label,...info];
    if(half>4) rows.unshift(label,info.join('    '));
    else {
      const start=half-1;
      captions.forEach((line,i)=>{rows[start+i]+='      '+line;});
    }
    if(note) rows.push(note);
    return rows.join('\n');
  }
  function describe(view, reach, tower=false) {
    const {id,name}=view, r=rows[id];
    if (!r || r.shape==='自身') return view;
    const {center,shape}=r;
    const cast=r.cast==='普攻' || r.cast==='塔射程'?reach:r.cast;
    const radius=r.radius==='塔射程'?reach:r.radius;
    if(tower && center==='目标' && id!==3013 && r.cast!=='塔射程')
      throw Error('防御塔技能须使用塔射程 '+id);
    if(!tower && (r.cast==='塔射程' || r.radius==='塔射程')) throw Error('兵种不能引用塔射程 '+id);
    const info=[];
    if([3041,3046].includes(id)) info.push('普攻附带');
    else if(id===3057) info.push('追踪距离 '+cast+' 格');
    else if(cast==='全场') info.push('全场选取');
    else if(typeof cast==='number' && id!==1014) info.push(cast===0?'同格选取':'施法距离 '+cast+' 格');
    if(shape==='方形') info.push(radius===0?'仅限中心格':'向四周延伸 '+radius+' 格');
    else if(shape==='圆形' || shape==='脚点圆') info.push((id===1056?'选点':'作用')+'半径 '+radius+' 格');
    else if(shape==='邻格') info.push('仅限相邻八格');
    else if(shape==='单体') info.push('仅选一个目标');
    else if(shape==='直线') info.push(cast==='整排'?'前方整排':'沿目标方向贯穿');
    else if(shape==='射线') info.push('向多个方向贯穿');
    if(id===1056) info.push('单颗作用半径 '+impact+' 格');
    const special={
      1014:'按脚点距离选取友军。',1015:'同格敌兵和相邻敌方建筑分别结算。',
      3022:'每枚子炮随机选一格，可重复。',3041:'图示为附魔后的普攻范围。',
      3049:'在可用位置生成分身。',3050:'不影响施法者本人。',3052:'沿用自爆的伤害范围。',
      3053:'优先落在自身格，其次选择可用位置。',3057:'近战出手，图示为命中范围。',
      3075:'鬼域内可无视距离。',3079:'图示为基础范围，吸收灵魂后可扩大。'
    };
    const note=special[id] || (shape==='脚点圆'?'按脚点距离判定，包含边界。':
      shape==='方形' && radius>0?'包含斜角格，地图外的格子不计入。':'');
    // Keep buff/note indices stable. The native loader orders the spans by position.
    let detail=view.detail;
    const anchor=/(?:自身|目标|施法|周围)?范围|施法距离|释放距离|射程|沿直线|前方整排|贯穿激光/.exec(detail);
    const title=anchor?.[0]??(shape==='单体'?'施法范围':'范围');
    if(!anchor) detail+='  '+title;
    const start=anchor?.index??detail.length-title.length;
    const diagramBody=info.join('    ')+(note?'\n'+note:'');
    const grid=gridText(shape,center,radius,info,note);
    const link={kind:'range',title,start,end:start+title.length,body:grid??diagramBody,
      ...(grid && {diagramBody}),
      ...(id===1056 && {impactRadius:impact}),
      center,shape,radius:radius??0};
    const links=[...(view.links??[]),link];
    let end=0;
    for(const span of [...links,...(view.valueRanges??[])].sort((a,b)=>a.start-b.start)) {
      if(span.start<end || span.end>detail.length || span.title && detail.slice(span.start,span.end)!==span.title)
        throw Error('技能范围、数值或词条位置冲突 '+id+' '+name);
      end=span.end;
    }
    return {...view,detail,links};
  }
  return {get,radii,slots,describe};
};
