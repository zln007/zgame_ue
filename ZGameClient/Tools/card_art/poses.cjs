// Joint poses for characters whose master artwork is still available but whose
// original idle takes are not. Pieces are rigid, with overlap inside the costume.
// Angles are degrees in the artist's original canvas. No 76px image is sampled.
const fs = require('node:fs');
const sharp = require('sharp');

const rigs = {
  '1001_v2':{file:'demo/人族重装步兵/人族重装步兵_重砍刀版.png',hips:[502,763],lift:10,roll:.55,
    stance:'M380 756 H684 V930 H380Z',torso:'M0 0 H1024 V935 H694 L627 796 515 817 411 794 387 841 H0Z'},
  '1004_v2':{file:'demo/人族祭司_设计稿_v1.png',hips:[429,807],lift:11,roll:-.6,
    stance:'M297 804 H569 V933 H297Z',torso:'M0 0 H604 L623 686 608 793 556 850 478 877 262 863 H0Z',
    prop:'M604 0 H899 V951 H603 L641 725 583 697 603 633Z',pivot:[630,900],arc:.72},
  '1005_v2':{file:'character2/死士/card_hd.png',hips:[643,935],lift:16,roll:.6,
    stance:'M437 922 H895 V1254 H437Z',torso:'M0 0 H1254 V1010 H842 L788 916 664 969 528 945 466 1019 H0Z',
    emitter:[391,180,'#ffb123']},
  '2002_v2':{file:'character2/尸王/card_hd_decay.png',hips:[577,810],lift:24,roll:.85,pad:56,
    // Weight stays on both feet. The shoulders heave; the jaw and two empty hands lag behind.
    stance:'M142 1107 L207 1074 277 961 257 799 213 712 279 608 413 618 522 774 691 782 781 687 858 763 907 887 940 1053 1055 1190 1055 1254 H142Z',
    torso:'M0 0 H593 L616 79 656 192 766 344 851 268 892 198 997 233 1000 432 990 482 895 510 872 618 809 583 849 675 789 755 725 821 661 839 548 835 470 808 392 748 305 696 252 710 239 533 276 460 293 398 220 370 127 397 0 437Z',
    head:'M568 0 H948 V213 L869 244 827 393 816 476 736 472 716 505 685 501 676 448 595 401 563 320 569 184 615 94Z',
    neck:[676,411],nod:2.15,
    arms:[['M0 395 L139 372 205 366 245 342 335 311 380 361 367 456 285 531 311 627 259 697 279 782 373 841 386 957 357 1059 259 1076 180 1116 73 1101 0 991Z',241,396,1.65,-.9],
          ['M852 394 L884 348 955 398 1028 461 1254 585 V900 H931 L914 757 845 740 797 575 824 503Z',896,404,-3.1,-.37]]},
  1003: {file:'demo/人族弓兵/弓兵_站立_握弓定稿.png', hips:[506,758], lift:9, roll:.42,
    stance:'M350 741 L660 741 660 940 350 940Z', torso:'M0 0 H1024 V710 L625 728 619 764 592 781 511 788 435 783 372 764 310 773 H0Z',
    prop:'M696 244 L850 248 849 942 665 942 622 850 654 738 649 639 696 594Z', pivot:[694,650], arc:1.25},
  1004: {file:'demo/人族僧侣_设计稿_v1.png',hips:[533,783],lift:10,roll:.53,
    stance:'M391 789 H719 V934 H391Z',torso:'M300 0 H1024 V810 L720 815 643 823 567 857 480 839 390 843 337 830 298 636Z',
    prop:'M0 0 H306 L322 561 345 646 355 721 390 938 H0Z',pivot:[354,891],arc:-.74},
  1005: {file:'character2/自爆兵/card_hd.png',hips:[661,1020],lift:16,roll:-.65,
    stance:'M318 1005 H886 V1254 H318Z',torso:'M0 0 H1254 V1066 L835 1055 618 1090 482 1102 316 1044 H0Z',
    emitter:[857,622,'#ffb433']},
  1007: {file:'demo/人族大法师/人族大法师_帽檐遮眼_原画.png',hips:[545,814],lift:9,roll:.55,
    stance:'M396 820 H739 V994 H396Z',torso:'M300 0 H1024 V810 L710 863 572 885 396 871 330 806 297 681Z',
    prop:'M0 0 H373 V415 L303 464 314 569 349 680 371 963 H0Z',pivot:[343,918],arc:-.65,emitter:[249,314,'#f6e5ff']},
};

rigs['1003_v2']={...rigs[1003],file:'demo/人族狙击手/狙击手_握弓定稿.png',
  torso:'M0 0 H1024 V706 L665 685 645 797 529 818 386 800 312 858 H0Z',
  prop:'M709 137 H888 V949 H662 L623 832 691 680 664 597Z',pivot:[726,635]};
rigs['1007_v2']={...rigs[1007],file:'demo/人族占星师/人族占星师_V5_原画.png',
  torso:'M300 0 H1024 V944 H756 L715 864 578 892 394 880 376 955 H190 V698 L297 674Z',
  prop:'M0 0 H312 L322 244 411 289 382 395 292 464 313 580 348 686 371 961 H0Z',
  emitter:[249,325,'#d4f9ff']};

async function poses(id,count) {
  const rig=rigs[id], file='SrcTexture/'+rig.file;
  const {width:w,height:h}=await sharp(file).metadata();
  const texture='data:image/png;base64,'+fs.readFileSync(file).toString('base64');
  const frames=[];
  for(let i=0;i<count;i++) {
    const angle=2*Math.PI*i/count, breath=(1-Math.cos(angle))*.5, delay=Math.sin(angle-.38);
    const body='translate(0 '+(-rig.lift*breath)+') rotate('+rig.roll*delay+' '+rig.hips.join(' ')+')';
    const pieces=[];
    function part(d,motion='') {
      const key='piece'+pieces.length;
      pieces.push('<clipPath id="'+key+'"><path d="'+d+'"/></clipPath><g transform="'+motion+'"><use clip-path="url(#'+key+')" xlink:href="#sprite"/></g>');
    }
    part(rig.stance);
    for(const [d,x,y,arc,lag] of rig.arms||[])
      part(d,body+' rotate('+(arc*Math.sin(angle+lag))+' '+x+' '+y+')');
    part(rig.torso,body);
    if (rig.head) part(rig.head,body+' rotate('+(rig.nod*delay)+' '+rig.neck.join(' ')+')');
    if (rig.prop) part(rig.prop,(rig.head?body+' ':'')+'rotate('+(rig.arc*delay)+' '+rig.pivot.join(' ')+')');
    if (rig.emitter) {
      const [x,y,fill]=rig.emitter;
      for(let j=0;j<3;j++){
        const p=((i/count)+j/3)%1,r=(1-p)*10+2;
        pieces.push('<circle fill="'+fill+'" opacity="'+Math.sin(p*Math.PI)+'" cx="'+(x+Math.sin(angle+j*4)*27)+'" cy="'+(y-p*88)+'" r="'+r+'"/>');
      }
    }
    const pad=rig.pad||0;
    const viewport=pad?' viewBox="'+[-pad,-pad,w+2*pad,h+2*pad].join(' ')+'"':'';
    const svg='<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="'+(w+2*pad)+'" height="'+(h+2*pad)+'"'+viewport+'><defs><image id="sprite" width="'+w+'" height="'+h+'" xlink:href="'+texture+'"/></defs>'+pieces.join('')+'</svg>';
    frames.push(Buffer.from(svg));
  }
  return frames;
}
module.exports={rigs,poses};
