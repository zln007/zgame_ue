// Articulated battle rig for the unarmed zombie king. Positions are in the
// 1254px artist canvas. One root at the ground, Y down, facing screen right.
// Original painted regions stay rigid. Hidden anatomy is drawn under the
// joints; the legs use two-bone IK, not a screen-space wobble.
const fs = require('node:fs');
const path = require('node:path');
const art = fs.readFileSync(path.resolve(__dirname,'../../../../../SrcTexture/character2/尸王/card_hd_decay.png'));
const texture = art.toString('base64');
const rad = Math.PI/180;
const add = ([x,y],[a,b]) => [x+a,y+b];
const sub = ([x,y],[a,b]) => [x-a,y-b];
const turn = ([x,y],a) => [x*Math.cos(a*rad)-y*Math.sin(a*rad),x*Math.sin(a*rad)+y*Math.cos(a*rad)];
const angle = ([x,y]) => Math.atan2(y,x)/rad;
const move = ([x,y],deg,[cx,cy],s=1) =>
  'translate('+x+' '+y+') rotate('+deg+') scale('+s+') translate('+(-cx)+' '+(-cy)+')';
const g = (tr,inside) => '<g transform="'+tr+'">'+inside+'</g>';
const ink='#21160f', skin='#bcb780', dark='#72684b', brown='#6c4c39', cloth='#624343';
const shape=(d,fill,stroke=ink,width=12)=>'<path d="'+d+'" fill="'+fill+'" stroke="'+stroke+'" stroke-width="'+width+'"/>';
const flat=(d,c)=>shape(d,c,'none',0);
const spot=(x,y,rx,ry,f,sw=0)=>'<ellipse cx="'+x+'" cy="'+y+'" rx="'+rx+'" ry="'+ry+'" fill="'+f+'" stroke="'+ink+'" stroke-width="'+sw+'"/>';
// The seams follow shirt hems, elbow creases, the rope belt and torn trousers.
const masks={
  trunk:'M117 382L199 286 219 201 332 82 496 1 572 12 632 68 676 161 853 221 960 228 975 397 891 337 842 462 817 537 774 519 828 629 854 706 795 774 705 832 621 846 524 831 449 794 340 704 284 747 287 594 262 498 330 442 353 381 303 407 253 444 233 357 171 396Z',
  face:'M542 218L567 148 602 100 573 0 H927V197L884 247 879 327 836 387 827 465 733 473 720 514 678 506 673 442 625 393 586 350 554 292Z',
  pelvis:'M301 716L473 753 610 801 776 747 802 888 704 965 644 936 567 941 481 969 306 886Z',
  cord:'M452 777L527 812 620 826 722 795 707 856 656 879 674 978 638 978 622 944 606 1028 542 1037 561 901 531 859 482 838Z',
  nearFoot:'M177 1190L214 1100 263 1074 285 1115 353 1042 405 1061 398 1143 520 1174 505 1254 H131Z',
  farFoot:'M606 1227L627 1113 677 1053 711 1065 727 1103 770 1056 823 1048 825 1111 1025 1178 1000 1254 H609Z',
  sleeve:'M125 384L231 201 356 159 409 253 375 473 353 431 298 472 258 456 190 441 154 436Z',
  nearUpper:'M97 469L191 378 286 354 367 347 381 440 307 520 250 589 100 570Z',
  nearFore:'M51 623L95 450 174 421 265 476 310 577 299 662 250 723 187 782 101 777Z',
  nearHand:'M98 708L177 714 218 672 258 724 270 776 383 839 367 945 340 1020 272 990 299 1051 219 1085 199 1112 62 1089 35 925Z',
  farArm:'M830 467L875 362 939 405 1024 484 965 617 845 655 812 606Z',
  farHand:'M882 703L864 667 907 534 942 485 1020 481 1100 576 1254 635 V899 H920 L880 793 919 685Z'
};
// One continuous wrap in forearm space. The wrist pivot is the origin;
// the fingers can turn under the cuff without moving any of its seams.
function wrappedWrist(shoulder,elbow,wrist,pitch) {
  const v=sub(wrist,elbow),axis=angle(v)-90;
  const fore=move(wrist,axis,[0,0]);
  // Outline the union of both lobes before painting their shared flesh. No
  // internal joint outline, and no fragments of the relaxed hand's bandage.
  const flesh='#908658';
  const upper=sub(elbow,shoulder);
  const muscle=move(add(shoulder,upper.map(q=>q*.53)),angle(upper)-90,[0,0]);
  const tendon=g(muscle,flat('M-78 -32Q-35 -81 52 -77L88 -34 38 -42 83 -8 68 58 40 38 35 84 -28 44 -63 57Z',skin)+
    flat('M-75 12L-36 6 -61 -14 -27 -27 -42 -59 -2 -39 27 -57 37 -22 20 7 -11 -3 -14 25 -54 44Z','#6a4240')+
    flat('M-51 24L-17 -21 13 -32 -12 -30 -23 -39 -27 -16 -54 5Z','#8b5b52')+
    flat('M-94 -26L-89 64 -48 88 -68 60 -50 64 -81 25Z M51 -38L87 -16 71 -9Z','#5c5439'));
  const shaft=joint(shoulder,elbow,122,103,flesh)+joint(elbow,wrist,106,93,flesh)+
    joint(shoulder,elbow,120,100,flesh,
      flat('M-111 15Q-74 -72 44 -72Q134 -51 93 88L40 101 37 63 7 95 -51 75 -78 120Z',skin)+
      flat('M-89 45L-27 103 -62 109 -6 152 -57 137 -96 88Z','#635836')+
      flat('M-32 32L-14 1 15 -8 21 19 54 8 22 59 3 39 -27 71Z','#734d45'),0)+
    joint(elbow,wrist,103,90,flesh,'',0)+
    g(move(elbow,axis,[0,0]),
      flat('M-93 4Q-59 -108 31 -82Q89 -67 91 -13L73 88 10 99 -67 71 -61 6 -91 26Z',skin)+
      flat('M-62 -21Q-42 -83 18 -68L62 -51 11 -54 -29 -42Z','#d9d19a')+
      flat('M-85 -7L-76 26 -45 12 -58 47 -18 32 -46 61 -87 48Z','#88794f')+
      flat('M86 -42Q107 -9 73 54L69 7 37 -9 76 -5Z','#74663f')+
      flat('M-48 -17L-11 -43 12 -32 4 -12 -18 -27Z','#a69c6d')+
      flat('M30 23L45 40 10 46 2 36Z','#88784e'));
  const wrap=shape('M-104 -173 C-110 -220 83 -235 113 -176 Q124 -118 111 -28 Q98 -7 74 -15 C29 -27 -68 -32 -94 -5 Q-118 -12 -117 -63 Q-127 -131 -104 -173Z','#d6b690')+
    flat('M-103 -175Q-58 -214 58 -199L89 -181Q-18 -181 -106 -140Z','#f5dbb3')+
    flat('M-105 -108Q-29 -166 101 -159L91 -135Q-72 -128 -105 -85Z','#f5deb6')+
    flat('M-104 -63Q-25 -113 80 -103L76 -84Q-46 -79 -104 -42Z','#f5dfbd')+
    flat('M66 -203Q112 -173 84 -82L64 -25 98 -20Q123 -62 107 -173Z','#a88263')+
    flat('M-110 -116L-97 -139 -94 -79 -101 -37 -96 -18 -108 -25Z','#b18d6b')+
    shape('M-111 -139Q-29 -195 111 -169 M-115 -88Q-36 -142 113 -124 M-110 -36Q-49 -90 112 -75','none','#624734',8)+
    flat('M-79 -122L-30 -141 -67 -119 -73 -111Z M-74 -65L-37 -79 -71 -55Z','#b49975');
  return shaft+tendon+g(move(wrist,pitch,[0,0],1.07),fist())+g(fore,wrap);
}
// Knuckles, thumb and four folded fingers, with no second cuff.
function fist() {
  let a=shape('M-74 -45Q-127 -18 -130 20L-157 65Q-171 105 -119 160L56 185Q132 180 153 112L142 10Q104 -45 74 -46Z',dark);
  a+=shape('M-83 -40Q-144 -7 -166 84Q-149 150 -78 165L49 173Q134 151 149 81L123 -2L69 -41Z',skin);
  a+=flat('M-164 96L-94 124 12 139 115 100 142 65 143 117 96 171 20 190 -91 164Z','#8b8055');
  a+=flat('M-126 14L-76 -26 -24 -14 -78 0 -93 31Z','#e3d699');
  a+=flat('M-109 55L-64 25 -35 38 -33 19 11 33 5 75 -29 64 -72 81 -64 58Z','#775050');
  a+=flat('M-138 47L-124 1 -76 -21 -99 4 -86 23Z','#e3d79c')+
    flat('M-4 118L23 77 12 34 44 13 25 62 41 86Z','#85794f')+
    flat('M-95 -27L-32 -53 94 -46 68 -21 13 -34Z','#84774e')+
    flat('M-60 39L-33 50 -38 75 -71 73Z','#593737');
  for(let i=0;i<4;i++){
    const x=-131+i*68,y=[109,124,119,103][i];
    a+=g('translate('+x+' '+y+')',shape('M-29 -23Q-13 -41 24 -24L35 26Q30 68 0 66Q-32 65 -33 33Z','#90865c',ink,9)+
      flat('M-24 -14Q-2 -34 17 -17L25 20Q-4 9 -26 33Z',skin)+flat('M-21 -9L-3 -20 7 -9 -13 0Z','#e5daa2')+flat('M-19 45Q-2 59 28 28Q12 79 -19 45Z','#655a3c')+shape('M-19 32Q-1 20 19 29','none','#5e5238',6));
  }
  return a+shape('M66 -37Q119 -51 142 -7L161 60Q164 92 128 112L44 92Q12 70 32 37L81 21Z',skin)+
    flat('M144 29Q150 77 112 83L42 70 65 94 137 99 155 63Z',dark)+shape('M46 47Q39 62 53 78L88 76 89 44Z','#ddc08c',ink,7);
}
function solve(hip,ankle,u,v){
  const diff=sub(ankle,hip), d=Math.hypot(...diff), a=angle(diff);
  const phi=Math.acos(Math.max(-1,Math.min(1,(u*u+d*d-v*v)/(2*u*d))))/rad;
  return add(hip,turn([u,0],a-phi));
}
function joint(from,to,r1,r2,palette,detail='',stroke=12) {
  const v=sub(to,from), len=Math.hypot(...v);
  const d='M'+(-r1)+' 0 Q0 '+(-1.95*r1)+' '+r1+' 0 L'+r2+' '+len+
        ' Q0 '+(len+1.9*r2)+' '+(-r2)+' '+len+'Z';
  return g(move(from,angle(v)-90,[0,0]),shape(d,palette,ink,stroke)+detail);
}
// Each step has contact, compression, passing and lift. Stance travels
// backwards against the ground. Swing toes leave last and settle heel first.
const steps=[
  // hip x,y, spine, nod, foot anchors [x,y,pitch], near arm, elbow, reach, hand
  [-16,-11,-3,-4, [710,1270,-11],[422,1235,6], 23, 8,-32,-16],
  [  7, 43, 2, 5, [567,1248,  0],[458,1145,26],  9, 2,-24, -6],
  [ 33,  6, 5, 2, [426,1248,  0],[662,1126, 8],-10,-8, -4,  9],
  [  5,-34, 3,-5, [322,1248,  0],[857,1187,-8],-31,-17,15, 16],
  [-18,  1, 2,-2, [193,1222, 19],[919,1246,-5],-37,-24,23, 18],
  [-39, 56,-1, 6, [215,1166, 27],[803,1235, 0],-24,-10,14, 14],
  [-52, 15,-4, 3, [370,1116, 14],[656,1235, 0], -3, 0, -5, -4],
  [-42,-20,-5,-1, [554,1162,-10],[524,1235, 0], 17, 9,-23,-15]
];
// Wind-up, high fist, fast downstroke, F5 contact, compression, recovery.
// World-space elbow and wrist are keyed to trace the outside of a curved arc.
const slam=[
  // hip x,y, lean, nod, near arm, forearm, elbow X/Y, wrist X/Y, fist pitch
  [-14, 15,-5, -5,   7,  1,  988,458, 1122,473,  0],
  [-69,-14,-12,-9,  15,  3,  964,166, 1099,  6,-144],
  [-90,-25,-14,-5,  21,  4,  811, 17,  822,-222,-182],
  [ 17, 10,  9,  5,  38, 14, 1157,281, 1389,218,-107],
  [130,103, 32,  9,  49,  6, 1413,836, 1530,1030,-22],
  [154,135, 36, 10,  56, -4, 1415,862, 1530,1030,-22],
  [145,114, 32,  8,  50, -8, 1414,847, 1530,1030,-22],
  [122,101, 29,  7,  40, -4, 1406,834, 1530,1030,-22],
  [100, 87, 26,  5,  31, -6, 1366,784, 1505,990, -28],
  [ 75, 61, 20,  0,  18, -8, 1285,710, 1430,879, -37],
  [ 41, 34, 13, -3,   9,  3, 1178,643, 1354,750, -28],
  [ 13, 11,  6, -5,   3,  3, 1034,551, 1162,649, -14],
  [ -8, -8, -2, -3,  -4, -1,  935,520, 1059,588,  -2],
  [  0,  0,  0,  0,   0,  0,  926,528, 1025,608,   0]
];
function draw(action,index,idleCount=6) {
  const idle=action==='idle',hit=action!=='run', key=idle?slam.at(-1).slice():hit?slam[index]:steps[index];
  if(idle){
    const phase=index*2*Math.PI/idleCount;
    key[0]=5*Math.sin(phase);key[1]=12*(Math.cos(phase)-1);key[2]=Math.sin(phase)*.84;
    key[3]=2.4*Math.sin(phase-.32);key[4]=2*Math.sin(phase-.8);
    key[6]+=13*Math.sin(phase);key[7]+=key[1];key[8]+=18*Math.sin(phase-.6);key[9]+=key[1]*1.36;
    key[10]=4*Math.sin(phase-.36);
  }
  const [hx,hy,tilt,nod]=key, hips=[579+hx,820+hy];
  const world=pt=>add(hips,turn(sub(pt,[579,820]),tilt));
  const body=move(hips,tilt,[579,820]);
  const part=name=>'<use xlink:href="#body" clip-path="url(#'+name+')"/>';
  function leg(near,pose){
    const [x,y,pitch]=pose, foot=near?[313,1248]:[786,1235], ankle=near?[312,1115]:[743,1114];
    // Tilt around the toe/heel rather than sliding a tilted sole below the baseline.
    const rise=Math.abs(Math.sin(pitch*rad))*(near?136:158);
    const target=[x,y-rise];
    const a=add(target,turn(sub(ankle,foot),pitch));
    const hip=add(hips,near?[-132,0]:[128,-20]);
    // The bend travels out of the side-view plane when the foot lifts.
    // The thigh foreshortens, the cuff stays on the shin, and the toes stay visible.
    const kneeTarget=solve(hip,a,191,160);
    const knee=[hip[0]*.45+a[0]*.55+(kneeTarget[0]-(hip[0]+a[0])/2)*.54,
      Math.min(a[1]-76,hip[1]*.52+a[1]*.48)];
    const shinAngle=angle(sub(a,knee))-90;
    const legShade=near?'#b8b07a':'#91895c';
    const shin=joint(knee,a,105,88,legShade)+g(move(target,pitch,foot),part(near?'nearFoot':'farFoot'));
    const thigh=joint(hip,knee,132,121,near?'#4b3030':'#392326');
    const cuff=move(knee,shinAngle*.47,[0,0]);
    const fabric=shape('M-123 -92Q-87 -157 -32 -145L90 -115Q125 -86 125 -15L111 1 131 65 100 48 73 114 52 80 37 134 2 96 -52 119 -56 86 -111 134 -105 77 -132 91 -123 19 -147 29Z',near?'#604042':'#513338')+
      flat('M-126 -76L-73 -102 -110 -11 -57 -47 -27 -8 1 -15 -54 22 -80 63 -109 95 -99 67 -125 77 -115 6 -136 13Z','#392326')+
      flat('M-43 -87Q18 -140 90 -100L115 -32 64 -59 32 -41 15 -62Z','#805858')+
      flat('M29 84L68 62 91 13 89 59 73 88 52 67 37 106Z','#402930')+
      shape('M-20 -10L7 4 33 -34 43 -5 72 1 52 49 28 39 4 75 -23 45 -37 55Z',legShade,ink,9)+
      flat('M-16 -4L8 11 30 -22 32 2 19 39 -12 31Z','#83764d');
    return thigh+shin+g(cuff,fabric);
  }
  const nearFoot=hit?[313,1248,0]:key[4], farFoot=hit?[786,1235,0]:key[5];
  const hipPatch=g(move(hips,tilt*.22,[579,820]),
    shape('M263 808Q315 665 456 677L800 699 863 838 770 924 670 968 609 936 575 976 496 930 397 941Z','#432c29')+part('pelvis'));
  const legs=leg(false,farFoot)+hipPatch+leg(true,nearFoot);
  const nearArc=hit?key[4]:key[6], bend=hit?key[5]:key[7];
  const shoulder=world([306,329]);
  const elbow=add(shoulder,turn([-134,199],nearArc));
  const wrist=add(elbow,turn([11,227],nearArc+bend));
  const fore=move(elbow,nearArc+bend,[172,528]);
  const natural=move(shoulder,nearArc,[306,329]);
  const hand=move(wrist,nearArc+.54*bend,[183,755]);
  const arm=joint(shoulder,elbow,118,98,'#827752')+g(natural,part('nearUpper'))+
    g(fore,spot(176,569,93,107,skin,9)+part('nearFore'))+
    g(hand,spot(186,797,82,91,skin)+part('nearHand'))+g(natural,part('sleeve'));
  const farShoulder=world([824,367]);
  const farElbow=hit?[key[6],key[7]]:add(farShoulder,turn([102,161],key[8]));
  const farWrist=hit?[key[8],key[9]]:add(farElbow,turn([99,80],key[8]+key[9]));
  const reach=angle(sub(farElbow,farShoulder))-57.65;
  const curl=action==='attack'&&index>=1&&index<=9;
  const thumb=hit?key[10]:key[8]+key[9];
  const other=curl ? wrappedWrist(farShoulder,farElbow,farWrist,thumb) :
    joint(farShoulder,farElbow,113,101,'#8a8259')+
    g(move(farShoulder,reach,[824,367]),part('farArm'))+
    joint(farElbow,farWrist,99,102,'#a29a6a',flat('M-60 -37Q-8 -84 57 -48L67 102 12 129 -33 80Z',skin))+
    g(move(farWrist,thumb,[1025,608]),part('farHand'));
  const abdomen=g(move(hips,tilt*.56,[579,820]),
    shape('M283 512Q362 323 654 408L752 709 683 841Q578 889 389 770L327 820 332 747 290 774 309 709 254 737Z','#563d2d')+
    flat('M269 709L339 535 380 685 346 709 353 754 312 691Z','#3d2a1d'));
  const core=g(body,
    shape('M312 216Q538 63 766 247L807 519Q833 710 732 767Q622 890 354 711Q222 661 312 216Z',brown)+
    part('trunk')+part('cord')+g('rotate('+(nod*.75)+' 658 356)',part('face')));
  // The far fist stays on the other side of the torso, but the nearer arm passes
  // in front of the abdomen. The neck nod follows the mass of the chest.
  const figure=other+legs+abdomen+core+arm;
  const defs=Object.entries(masks).map(([id,d])=>'<clipPath id="'+id+'"><path d="'+d+'"/></clipPath>').join('');
  const svg='<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="2700" height="2130" viewBox="-650 -610 2700 2130" stroke-linejoin="round" stroke-linecap="round"><defs><image id="body" width="1254" height="1254" xlink:href="data:image/png;base64,'+texture+'"/>'+defs+'</defs>'+figure+'</svg>';
  return {svg:Buffer.from(svg),origin:[-650,-610],root:[558,1250],fist:curl?farWrist:null};
}
module.exports={draw,steps,slam};

