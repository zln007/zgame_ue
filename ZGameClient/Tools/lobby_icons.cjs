// Original lobby vectors, shared with the approved design. Source coordinates are 100 × 100.
const color=['','#84dc42','#4dc0ff','#d287ff','#ffb624']
const d=(p,c,sw=0,line='#301b25')=>'<path d="'+p+'" fill="'+c+'" stroke="'+line+'" stroke-width="'+sw+'"/>'
const dot=(x,y,r,c,sw=0)=>'<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+c+'" stroke-width="'+sw+'"/>'
const group=(transform,s)=>'<g transform="'+transform+'">'+s+'</g>'
const flip=s=>group('translate(100,0) scale(-1,1)',s)
const flare=(x,y,r=10,c='#fff9ce')=>group('translate('+x+','+y+') scale('+r/10+')',d('M0 -12 L3 -3 11 0 3 3 0 12 -3 3 -11 0 -3 -3Z',c))
const kite='M50 7L86 39 82 56 50 94 16 56 13 39Z'
const starPath='M50 4 Q53 4 56 11L67 33 91 36 Q100 37 94 45 L75 64 79 87 Q80 96 71 91 L50 80 27 92 Q20 95 21 86 L25 63 6 45 Q0 38 9 36 L33 33 45 10 Q48 4 50 4Z'
const star=d(starPath,'#ffb11c',6,'#4a2316')+d('M50 9L51 50 11 41 37 37Z','#fff59e')+d('M51 50L90 41 70 61 74 86 50 73 27 86Z','#ed7314')+d('M51 50L37 37 48 15 50 39 68 37 90 41Z','#ffdc32')+d('M15 41L36 38 50 12','none',3,'#fffad5')
const gem=(a,b,c)=>d('M6 39L23 16 72 12 93 34 53 90 12 52Z',b,5)+d('M25 20L42 16 29 39 11 40Z',a)+d('M42 17L62 17 77 38 29 39Z',c)+d('M12 44L30 42 53 84Z',c)+d('M53 84L75 40 88 36Z','#541e87')+d('M32 42L76 39 51 49Z',a)+d('M50 78L36 46 45 49Z',a)+flare(28,31,11)
const coin=dot(51,52,43,'#9a4912',5)+dot(48,46,41,'#ffbd29',4)+dot(48,46,34,'#fff082')+dot(48,47,29,'#b25a11')+dot(50,50,26,'#fa9712')+d('M48 23L57 40 74 46 57 54 49 73 40 56 24 50 39 41Z','#ffe966',2,'#c6750c')+d('M48 24L48 48 24 50 39 41Z','#fff8c2')+flare(22,23,12)
const blade=d('M13 84L34 63','none',13)+d('M13 84L34 63','none',6,'#ac603b')+d('M27 55L70 12 93 5 86 30 43 71Z','#f4fbff',6)+d('M35 63L88 11 82 29 41 69Z','#87b6dc')+d('M42 60L80 22','none',3,'#5391bd')+d('M14 45L24 46 55 77 54 86 42 83 15 56Z','#ffa826',5)+d('M18 48L24 49 51 77 44 76Z','#fff09a')+dot(13,86,8,'#ffbb3e',4)+dot(11,84,3,'#fff4ad')
const shield=d('M49 4Q65 16 91 18L87 54Q82 79 49 96Q17 79 13 54L9 18Q31 18 49 4Z','#e78b1d',5)+d('M49 10 Q65 20 86 22L83 38 49 22 17 38 14 22Q32 21 49 10Z','#ffe982')+d('M50 20L78 30 75 52Q73 69 50 82Q26 67 25 51L22 30Z','#1844a3',4)+d('M49 23L49 78Q31 65 28 51L26 33Z','#388de0')+d('M43 39L50 29 56 40 66 36 66 50 50 69 33 50 33 36Z','#ffcb32',3)+d('M49 34L49 60 37 47Z','#fff18c')+flare(76,21)
const stack=d('M6 27L46 12 65 75 23 89Z','#8543be',5)+d('M10 29L23 25 20 72Z','#d899fc')+d('M31 9Q31 5 40 7L90 19Q97 20 94 29L76 92Q75 96 67 94L19 82Q13 80 16 72Z','#f8ae2e',5)+d('M36 11L89 23 84 30 41 21 23 76 20 73Z','#fff388')+d('M41 21L83 31 68 82 29 73Z','#2c66bb',4)+d('M44 24L80 33 37 54Z','#48a1f3')+group('translate(38,32) scale(.39) rotate(13,50,50)',star)+flare(84,22,10)
const book=d('M7 23Q27 13 49 27Q73 12 93 22L93 82Q70 76 51 91 Q28 77 7 82Z','#a54625',5)+d('M12 15Q34 12 49 24Q68 10 87 13L88 72Q70 70 50 82Q32 71 12 73Z','#fcdd90',4)+d('M16 18Q32 15 47 27L47 71Q29 62 16 66Z','#fff6cf')+d('M54 28Q68 17 84 16V64Q67 65 54 72Z','#ffeeb8')+d('M50 26V78','none',3,'#845028')+d('M21 35Q31 34 40 40M21 45Q31 44 40 50M21 55Q30 54 37 60','none',3,'#b67940')+d('M66 16L77 13V44L71 39 66 46Z','#e94741',2)+flare(66,55,10,'#d48a26')
const meteor=d('M10 80Q-1 46 55 19L48 32Q68 12 96 7L81 34 88 30Q79 72 41 88Z','#ec4920',5)+d('M15 70Q19 43 60 31L54 44 84 19Q75 52 40 74Z','#ffac15')+d('M22 78L66 42 44 77Z','#fffa99')+dot(32,66,25,'#572b38',5)+d('M12 62L31 46 46 53 42 65 27 71 18 79Z','#94503b')+d('M20 49L25 62 38 66 43 83M33 65L47 56','none',4,'#ffbb25')+flare(65,58,8)
const crown=d('M9 25L30 42 48 10 66 42 91 22 79 75 Q50 86 20 75Z','#ffbe27',5)+d('M17 39L32 54 49 21 49 67 26 68Z','#ffed75')+d('M24 75Q50 68 76 74','none',6,'#fff294')+d('M48 35L60 51 49 65 38 51Z','#ed4935',3)+dot(11,24,6,'#ffe774',4)+dot(90,22,6,'#ffe774',4)+dot(48,11,7,'#ffdf62',4)
const arrow=d('M27 11L76 50 27 89 22 73 51 50 22 27Z','#ffe69a',7,'#422019')
const starDark=d(starPath,'#473344',6,'#231526')+d('M11 40L36 36 50 9 64 36 88 41','none',3,'#89625c')
const check=d('M13 52L37 76 88 20','none',24)+d('M13 52L37 76 88 20','none',14,'#cdff98')
const human=d('M49 4Q62 13 88 16L84 56Q77 82 49 94Q19 80 14 56L11 16Q36 15 49 4Z','#fff1aa',6)+d('M49 16L77 26 73 57Q69 69 49 82Q28 69 24 55L21 26Z','#155ab5',4)+d('M48 20L48 76Q28 64 27 53L25 30Z','#46b6ef')+flare(48,45,18)
const skull=d('M27 69Q6 65 10 38Q13 10 50 9Q87 9 90 40 Q95 65 73 69L72 83Q50 92 28 83Z','#ffefc7',6)+d('M16 54Q26 68 34 62L37 79Q50 86 69 78L71 85H29L28 67Z','#bd9784')+d('M21 39L44 47Q41 63 28 58Q20 54 21 39ZM78 39L56 47Q60 65 72 58Q79 54 78 39ZM49 55L57 67H42Z','#3b2337')+d('M43 84V75M56 84V75','none',4)
const plus=d('M41 14H59V41H86V59H59V86H41V59H14V41H41Z','#fff6bf',5)
const icons={coin,gem:gem('#ffe9ff','#ba59fd','#efb5ff'),star,empty:starDark,check,shield,stack,book,meteor,swords:flip(blade)+blade,crown,arrow,back:flip(arrow),skull,human,plus,gem1:gem('#faffc1','#6db72a','#a4ef4c'),gem2:gem('#d3faff','#2085db','#78d9ff'),gem3:gem('#f9eaff','#963be1','#e198ff'),gem4:gem('#fff4ae','#eb8715','#ffc132'),filter:d('M8 19H92L60 53V80L40 89V53Z','#e8f5ff',5),down:group('rotate(90,50,50)',arrow),spark:flare(50,50,38),close:d('M24 24L76 76M76 24L24 76','none',21)+d('M24 24L76 76M76 24L24 76','none',12,'#fff4d2'),lock:d('M27 48V32Q27 8 50 8Q73 8 73 32V48','none',12,'#765b44')+d('M16 42H84V89H16Z','#e4c087',5,'#765b44')+dot(50,61,7,'#79583d')+d('M50 61V74','none',6,'#79583d'),up:d('M49 8L91 51H69V88H30V51H8Z','#fff3b0',6),advance:d('M5 23L50 7 95 23 87 43 50 29 13 43ZM10 55L50 39 90 55 77 76 50 65 23 76Z','#ffcf42',5)+d('M16 24L50 12 83 24 50 19Z','#fffabb')}

const heart=d('M50 92 Q37 83 13 56 C-10 25 22 -4 50 20 C75 -4 108 23 87 56 Q71 77 50 92Z','#e6243a',6)+d('M51 82Q21 56 18 47C7 20 34 11 50 31C67 9 98 21 82 44L53 66Z','#ff4b4c')+d('M32 23Q18 21 19 39L25 35Q28 30 36 30Z','#ffbfa8')+flare(69,32,8)
const bolt=d('M40 7H82L60 40H86L23 95 36 57 13 58Z','#f58b13',6)+d('M44 11H75L46 44H77L32 81 46 50H22Z','#ffda39')+d('M46 13L58 13 39 40 26 47Z','#fffbb5')
const focus=dot(50,50,35,'#325770',6)+dot(50,50,28,'#9cf4fb')+dot(50,50,20,'#204064')+dot(50,50,12,'#ff7248',4)+d('M50 4V26M50 74V96M4 50H26M74 50H96','none',10)+d('M50 4V26M50 74V96M4 50H26M74 50H96','none',5,'#fff5ae')
const boot=d('M20 8L60 13 54 49 81 62 Q98 69 89 88 Q69 93 48 86L13 84 11 68 18 55Z','#8e4229',6)+d('M23 32L53 35 49 54 68 65 49 72 19 68Z','#cd6934')+d('M17 7L66 12 63 31 13 26Z','#eba347',5)+d('M13 70Q66 82 91 72L89 87 55 90 13 82Z','#68403b',5)+d('M21 41L50 45 49 55 20 52Z','#fcc349',4)+dot(40,48,7,'#fffa8a',3)
const burst=d('M10 15L37 23 55 4 66 26 93 20 81 48 96 68 67 72 53 96 34 73 5 83 16 53 4 42 20 36Z','#f15231',5)+flare(50,51,27,'#ffed6a')+flare(31,28,7)
const hourglass=d('M23 15H77Q76 39 58 50Q76 64 77 85H23Q22 64 42 50Q23 37 23 15Z','#b1e8f3',6)+d('M33 32H67L50 50ZM30 78L50 58 70 78Z','#fc9820')+d('M28 25Q29 37 40 42L35 25Z','#fffbd3')+d('M15 6H85V21H15ZM15 79H85V94H15Z','#ffbe3b',5)+d('M23 11H77M23 84H77','none',4,'#fff39e')
const feather=d('M47 86Q13 94 11 66L20 63Q5 57 6 39L16 41 6 10Q40 21 46 44Z','#fff2c7',5)+d('M44 81L17 67 36 67 13 46 36 55 16 24 43 47Z','#8fcfff')
const horse=d('M16 31L26 26 23 7 42 20 60 10 55 21Q82 26 94 59L82 57 92 78 57 90 53 62 40 57 25 74 8 66 7 52Z','#b76331',6)+d('M45 24Q76 21 88 51L74 47 85 71 72 63 66 78Q71 42 45 24Z','#ffbd50',3)+d('M14 54L29 40 37 47 22 64Z','#ef9c53')+d('M15 47L35 59M21 29L51 52','none',6,'#ffd566')+dot(32,37,5,'#241521')
const staff=d('M20 84L65 29','none',17)+d('M20 84L65 29','none',9,'#ba6b36')+dot(60,36,28,'#ffb028',5)+dot(63,31,22,'#7945cc',5)+dot(68,26,14,'#d187ff')+flare(67,25,9)+dot(18,85,8,'#ffb829',4)
const care=d('M34 8H65V34H91V66H65V91H34V66H8V34H34Z','#5fb622',6)+d('M38 13H60V39H86V51H14V39H38Z','#b8ed37')+group('translate(44,45)scale(.54)',heart)
const summon=dot(50,50,43,'#8f42cf',6)+dot(50,50,34,'#382564',3)+d('M50 20L69 75 21 40H79L31 75Z','none',6,'#fbd6ff')+flare(50,21,7)
Object.assign(icons,{hp:heart,atk:blade,def:shield,know:book,rate:bolt,crit:burst,reach:focus,speed:boot,clock:hourglass,job1:group('translate(-2 17)scale(.83)',shield)+group('translate(22 -4)scale(.8)',blade),job2:flip(blade)+blade.replaceAll('#87b6dc','#b666de'),job3:horse,job4:staff,job5:care,job7:feather+flip(feather),job9:summon})
// The five editable instruction types share these pictograms in both panels.
const rune = Array.from({length:8},(_,i)=>group('rotate('+i*45+' 50 50)',d('M40 4H60L63 27H37Z','#b560f6',5))).join('')
Object.assign(icons,{
  trigger: bolt,
  modifier: rune+dot(50,50,33,'#9b46cb',5)+dot(50,50,23,'#edbeff',4)+d('M50 26L66 50L50 74L34 50Z','#8530bd',4),
  condition: d('M4 50L24 10H76L96 50L76 90H24Z','#279bea',6)+d('M10 50L27 16H73L89 50L75 36H26Z','#82e4ff')+
    d('M36 39Q39 21 56 27Q72 33 60 46L49 54V59','none',10,'#fff3c6')+dot(49,72,5,'#fff3c6'),
  target: focus,
  action: d('M7 31H48V9L95 50L48 91V69H7Z','#60c32d',6)+d('M12 37H54V23L85 50L53 44H12Z','#caf45b')
})
module.exports = icons
