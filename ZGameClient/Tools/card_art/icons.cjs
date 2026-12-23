// Vector masters in a 64-unit grid. Broad facets and counters are sized for the
// smallest card sockets. Rasterise each canvas directly from the vector paths.
const fs=require('node:fs'),path=require('node:path'),sharp=require('sharp');
const root=path.resolve(__dirname,'../../Content/B/card_hd/icons');
const ink='#160f22', gold='#ffb333', white='#fff8d4', steel='#a9d8ec', purple='#b980ff';
const p=(d,fill,sw=3.5,line=ink)=>'<path d="'+d+'" fill="'+fill+'" stroke-width="'+sw+'" stroke="'+line+'"/>';
const dot=(x,y,r,fill,sw=0,line=ink)=>'<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+fill+'" stroke="'+line+'" stroke-width="'+sw+'"/>';
const mirror=s=>'<g transform="translate(64 0) scale(-1 1)">'+s+'</g>';
const shine=(x,y,r,c=white)=>p('M'+x+' '+(y-r)+'l'+[r*.28,r*.72,r*.72,r*.28,-r*.72,r*.28,-r*.28,r*.72,-r*.28,-r*.72,-r*.72,-r*.28,r*.72,-r*.28].join(' ')+'Z',c,0);
const shield=p('M32 4Q20 11 6 12L8 34Q10 49 32 61Q54 49 56 34L58 12Q44 11 32 4Z',steel,4)
 +p('M32 8V57Q52 46 54 32L55 14Z','#6085a1',0);
const face='M32 13L14 19L16 34Q18 43 32 52Q46 43 48 34L50 19Z';
const sword=(c,s)=>p('M7 58L22 39', 'none',10)+p('M7 58L22 39','none',5,'#a4673c')+
 p('M16 37L47 6L59 4L57 18L27 47Z',c,4)+p('M22 42L56 8L54 17L26 45Z',s,0)+
 p('M10 30L15 31L34 50L34 55L25 53L11 39Z',gold,3)+dot(8,56,4,gold,2);
const wing=p('M31 51Q29 32 20 27L5 9Q0 23 9 31L6 32Q8 42 18 44L15 48Q23 55 31 51Z','#f5f3d7',3.4)
 +p('M7 21L26 38L12 33L27 44L16 43L28 50L29 39Z','#76accf',0);
// The eye's eyelids mask the iris. Keep the pupil and catchlight clear at 24 px.
const eye='M7 32C15 31 19 21 32 21S49 31 57 32C48 34 44 44 32 44S16 34 7 32Z';
const ray=p('M15 26L6 8L24 18Z','#ca732d',3)+p('M9 11L22 18L17 20Z','#ffe897',0)
 +p('M11 37L10 52L24 43Z','#d48834',3)+p('M12 48L13 40L16 43Z','#ffda75',0);
const iris=dot(32,30,11.8,'#532384',2.4)
 +p('M21.5 29Q32 37 42.5 29A10.5 10.5 0 0 1 21.5 29Z','#a24fee',0)
 +Array.from({length:12},(_,i)=>'<g transform="rotate('+i*30+' 32 30)">'+p('M32 35L33 37L32 40L31 37Z','#eabaff',0)+'</g>').join('')
 +dot(32,30,5.8,ink)+dot(32,26,3.4,'#c579ff')+dot(32,25.5,2.4,'#fffaff');
const star='M32 3L41 22L62 25L46 40L50 61L32 51L14 61L18 40L2 25L23 22Z';
// A single wide insignia for the troop bar. Keep the two chevrons distinct at 16 px tall.
const chevron=p('M20 7L32 1.5L44 7V11L32 5.5L20 11Z','#ffbe2c',1.5,'#79330f')
 +p('M20 7L32 1.5V5.5L20 11Z','#ffe477',0)+p('M20 7L32 1.5L44 7L32 3.5Z',white,0)
 +p('M32 5.5V3.5L44 9V11Z','#f08019',0);
const bars=p('M1.5 4L17 6V10L5 8ZM7 11L17 12V16L11 15Z',gold,1.5,'#79330f')
 +p('M1.5 4L17 6V8ZM7 11L17 12V14Z','#ffed99',0);
const boulder='M12 24L19 11L35 4L51 8L60 21L58 35L47 47L31 50L16 42L12 33Z';
const icons={
 troop_advanced:bars+mirror(bars)+chevron+'<g transform="translate(0 7.5)">'+chevron+'</g>',
 cards:p('M4 17L31 7L47 47L19 57Z','#775da7',4)+p('M28 8L59 15L50 58L19 51Z','#ffcf64',4)
    +p('M32 15L52 20L45 51L26 46Z','#793a34',2)+shine(39,33,11,'#fff2a2'),
 battle:mirror(sword('#f1f5ff','#9774b3'))+sword('#f7faff','#69a4c4'),
 faction_1:shield+p(face,'#ff9425',2.5)+p('M32 15L48 20L46 32H32ZM32 32V50Q20 42 18 32Z','#a6471d',0)
   +p('M32 32H46Q45 41 32 50Z','#fff0ab',0)+p('M17 31L16 20L31 15L21 23Z',white,0),
 faction_2:p('M17 54Q-3 47 7 24L12 31Q8 16 22 5L24 16H40L42 5Q56 16 52 31L57 24Q67 47 47 54Z','#a53df1',3)
   +p('M20 45L14 41L15 34Q4 11 32 8Q60 11 49 34L50 41L44 45L42 55H22Z','#ffedbc',4)
   +p('M16 23Q30 4 45 19L35 16Z',white,0)+p('M32 35L28 42H36ZM28 55V49M36 55V49',ink,2.5)
   +[23,41].map(x=>dot(x,31,7,ink)+dot(x,31,3.7,'#aafa28')).join(''),
 career_1:shield+p(face,'#567eb1',2)+sword('#effbff','#5992bb'),
 career_2:mirror(sword('#bb81f7','#8246ae'))+sword('#f6dcff','#ad74e9'),
 career_3:p('M8 42L20 26L17 21L27 17L26 5L38 11Q51 11 60 34L54 32L57 52L36 59L32 41L19 52L10 51Z','#965024',4)
   +p('M33 17L23 29L32 33L38 27L43 36L50 32L41 17Z',steel,3)+p('M19 28L29 37L15 47L9 42Z','#e6a551',2)
   +p('M40 14Q55 18 56 41L48 35Z','#384165',2)+dot(29,27,3,ink)+dot(14,42,2,ink),
 career_4:p('M7 56L42 23','none',12)+p('M7 56L42 23','none',5,gold)+dot(40,21,16,purple,4)
   +dot(40,21,10,'#7926db')+dot(36,17,5,'#fff4fa')+shine(13,14,8,'#ffbbf6')+shine(52,46,9,'#f1acff'),
 career_5:p('M21 5H39V20H55V38H39V56H21V38H5V20H21Z','#5fda43',4)
   +p('M12 24H25V10H31V29H12Z','#b5fb59',0)
   +p('M43 58L30 44Q25 30 36 31L43 35Q57 24 60 39Q54 50 43 58Z','#aeff53',3),
 career_6:p('M23 59L19 45L9 31Q11 22 20 31V18Q25 12 29 20V14Q35 9 38 19Q41 12 45 18L46 25Q52 19 54 27L49 45L42 59Z','#ffb85d',4)
   +p('M29 21V33M38 20V33M46 24V34','none',2,ink)+p('M8 13Q32 -3 56 13Q32 25 8 13Z','none',5,'#ffdf59'),
 career_7:wing+mirror(wing),
 career_8:p('M4 17L20 30L32 8L44 30L60 17L53 52Q32 60 11 52Z',gold,4)+p('M14 47H50','none',4,'#bb5e16')
    +p('M32 26L39 36L32 45L25 36Z','#ef3351',2)+[4,32,60].map(x=>dot(x,x===32?8:17,3,white,2)).join(''),
 career_9:dot(32,32,28,'#642098',3)+dot(32,32,23,'#321355',3,'#ebacff')
    +p('M32 10L45 52L11 25H53L19 52Z','none',3.3,'#e9b5ff')+dot(32,32,5,white),
 career_10:ray+mirror(ray)+p('M26 16L32 3L38 16Z',gold,3)
    +p('M32 6V14H29Z','#fff1aa',0)
    +p('M3 32C14 31 15 13 32 13S50 31 61 32C51 34 47 51 32 51S13 34 3 32Z','#da8336',3.5)
    +p('M10 30C19 24 18 15 32 15S45 24 54 30Q32 14 10 30Z',gold,0)
    +p('M16 25Q29 7 45 22Q32 14 16 25Z','#fff2b0',0)
    +p('M12 35Q32 54 52 35Q32 60 12 35Z','#ffcd61',0)
    +'<clipPath id="lid">'+p(eye,white,0)+'</clipPath><g clip-path="url(#lid)">'+p(eye,'#fff8ef',0)
    +p('M6 37Q32 14 58 37V17H6Z','#cbb8e1',0)+iris+'</g>'+p(eye,'none',2.7)
    +p('M26 51L32 46L38 51L32 61Z','#cc7029',2.8)+p('M28 51L32 48L36 51L32 57Z','#ffcf5c',0)
    +p('M28 51L32 48V52Z',white,0),
 property_1:p('M32 57L10 36C-6 16 15 -2 32 15C49 -2 70 16 54 36Z','#ff384f',4)
    +p('M15 34Q47 49 55 20Q61 30 32 54Z','#b70033',0)+dot(19,20,5,'#ffe0ce'),
 property_2:sword('#fffef2','#7eb9e6'),
 // A chipped stone in flight. Keep the silhouette and warm trails distinct at 16px.
 attack_siege:p('M3.5 36L19 13L48 45L23 60L26 49L4 59L13 33Z',gold,3.5)
    +p('M9 55L22 30L33 40Z',white,0)
    +p(boulder,'#9eabbb',0)
    +p('M12 24L19 11L35 4L51 8L35 18L23 18Z','#f5f0dc',0)
    +p('M12 24L23 18L20 32L27 46L16 42L12 33Z','#cddae0',0)
    +p('M51 8L60 21L58 35L47 47L42 35L48 24Z','#718199',0)
    +p('M20 32L33 38L42 35L59 29L58 35L47 47L31 50L25 46Z','#48526b',0)
    +p('M33 49L42 35L47 47Z','#343750',0)
    +p('M51 8L45 19L39 20L35 29L36 17L42 15L45 7Z',ink,0)
    +p('M16 40L22 37L27 28L26 39L21 44Z',ink,0)+p(boulder,'none',4),
 property_3:p('M32 17Q18 8 4 13V50Q18 46 32 56Q46 46 60 50V13Q46 8 32 17Z','#af6640',3)
    +p('M32 17Q21 7 10 8V42Q22 41 32 49Q42 41 54 42V8Q43 7 32 17Z',white,3)
    +p('M32 18V47M16 21L25 24M16 30L25 33M39 24L48 21M39 33L48 30','none',3,'#a75a25'),
 property_4:shield+p(face,'#5785a3',2)+p('M32 15V49Q17 39 17 21Z','#9dd7f5',0),
 property_5:p('M25 3H52L37 24H56L15 61L24 37H8Z','#ffce18',4)+p('M26 7H41L17 31Z',white,0),
 property_6:p('M4 35L16 25L12 5L31 18L49 4L46 24L61 34L45 41L46 58L30 48L13 58L17 41Z','#ff3d31',3)+shine(31,32,16,'#ffe045'),
 property_7:dot(32,32,22,'none',6,'#56e5ec')+dot(32,32,5,gold)
    +p('M32 4V19M32 45V60M4 32H19M45 32H60','none',6,'#b3fdff'),
 property_8:p('M10 7H38L31 31L53 42Q64 53 52 56L12 51L13 40L18 27Z','#aa5731',4)
    +p('M9 8H39V18H10ZM14 34L34 31L30 39L13 41Z',gold,2)+mirror(p('M29 35L7 10L8 22L16 29L10 30L22 36Z',white,2)),
 property_9:p('M16 9H48Q47 24 37 32Q47 40 48 55H16Q17 41 27 32Q17 24 16 9Z','#b7eeff',4)
    +p('M18 18H46L32 32L45 51H19L32 32Z','#fa922a',0)+p('M10 5H54V12H10ZM10 52H54V59H10Z',gold,3),
 star:p(star,'#ffc02a',3,'#823511')+p('M32 10V35L10 27L25 25Z',white,0)+p('M32 35L46 55L32 47L18 55Z','#ff7e12',0),
 empty:p(star,'#46364a',3,'#8c7554'),
 coin:dot(32,32,28,'#c3721d',3)+dot(32,30,23,'#ffdc48')+dot(32,30,17,'#df8a17')+p('M40 23Q26 14 24 30Q24 45 40 38','none',7,'#ffec89'),
 gem:p('M4 25L17 10H47L60 25L32 57Z','#9d3dd6',4)+p('M5 25L19 12H45L57 25Z','#f8b5fc',0)
    +p('M19 25L32 13L45 25L32 53Z','#d567fc',0)+shine(20,20,10)
};
for(const [i,[base,shade,light]] of [
  ['#69dc40','#248135','#caff86'],['#31c4ff','#1666bb','#a2f6ff'],
  ['#bc67ff','#8731bc','#fabfff'],['#ffbf2d','#dd6511','#fff394']
].entries()) icons['rank_'+(i+1)]=p('M32 3L61 32L32 61L3 32Z',base,4)+
  p('M32 7V32H7Z',light,0)+p('M7 32H57L32 57Z',shade,0)+
  p('M32 18L46 32L32 46L18 32Z',base,0)+shine(24,22,7);
(async()=>{
  const names=process.argv.slice(2).filter(n=>n!=='--check');
  const keys=names.length?names:Object.keys(icons);
  for(const key of keys){
    if(!Object.hasOwn(icons,key))throw Error('Unknown icon: '+key);
    const height=key==='troop_advanced'?20:64;
    const targets=key==='attack_siege'||key==='career_10'
      ? [[path.resolve(__dirname,'../../../../../SrcTexture/ui'),256],[root,137]]
      : [[root,256]];
    // The lobby and card badges share this vector master.
    if(key==='career_10')targets.push([path.resolve(root,'../../common/lobby'),137,'job10']);
    for(const [folder,size,name=key] of targets){
      const svg='<svg xmlns="http://www.w3.org/2000/svg" width="'+size+'" height="'+(height*size/64)+'" viewBox="0 0 64 '+height+'" stroke-linejoin="round" stroke-linecap="round">'+icons[key]+'</svg>';
      const file=path.join(folder,name+'.png');
      const png=await sharp(Buffer.from(svg)).png().toBuffer();
      if(!process.argv.includes('--check')){
        fs.mkdirSync(folder,{recursive:true});
        fs.writeFileSync(file,png);
      }
      else if(!png.equals(fs.readFileSync(file)))throw Error('Out of date: '+file);
    }
  }
  console.log('Compiled',keys.length,'card icons');
})();
