/* Standalone design study for USP Mini. No network, sensors or board state. */
'use strict';
const Faces = (() => {
const TAU = 2 * Math.PI, rad = Math.PI / 180;
const pad = n => String(n).padStart(2, '0');
const mod = (n, m) => (n % m + m) % m;
const hm = m => pad(Math.floor(mod(m,1440)/60)) + ':' + pad(mod(m,60));
const pick = (l, ru, uk, en) => [ru,uk,en][l];
const cities = [
  ['Киев','Київ','Kyiv', 50.45,30.523,'Europe/Kiev'],
  ['Львов','Львів','Lviv', 49.84,24.03,'Europe/Kiev'],
  ['Харьков','Харків','Kharkiv',49.99,36.23,'Europe/Kiev'],
  ['Одесса','Одеса','Odesa',46.48,30.73,'Europe/Kiev'],
  ['Днепр','Дніпро','Dnipro',48.46,35.05,'Europe/Kiev'],
  ['Варшава','Варшава','Warsaw',52.23,21.01,'Europe/Warsaw'],
  ['Лондон','Лондон','London',51.51,-0.13,'Europe/London'],
  ['Нью-Йорк','Нью-Йорк','New York',40.71,-74.01,'America/New_York'],
  ['Токио','Токіо','Tokyo',35.68,139.69,'Asia/Tokyo'],
  ['Тромсё','Тромсе','Tromsø',69.65,18.96,'Europe/Oslo'],
  ['Сидней','Сідней','Sydney',-33.87,151.21,'Australia/Sydney']
];
const weekdays = ['ВС ПН ВТ СР ЧТ ПТ СБ','НД ПН ВТ СР ЧТ ПТ СБ','SUN MON TUE WED THU FRI SAT'];
const months = ['ЯНВ ФЕВ МАР АПР МАЙ ИЮН ИЮЛ АВГ СЕН ОКТ НОЯ ДЕК',
  'СІЧ ЛЮТ БЕР КВІ ТРА ЧЕР ЛИП СЕР ВЕР ЖОВ ЛИС ГРУ',
  'JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC'];
const zoneFmt = new Map();
function local(utc, city) {
  const zone = cities[city][5];
  if (!zoneFmt.has(zone)) zoneFmt.set(zone, new Intl.DateTimeFormat('en-GB',{
    timeZone:zone,year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',
    minute:'2-digit',second:'2-digit',hourCycle:'h23'}));
  const f = {};
  for (const p of zoneFmt.get(zone).formatToParts(utc)) if (p.type !== 'literal') f[p.type] = +p.value;
  const day = Date.UTC(f.year, f.month-1, f.day);
  const min = (f.hour%24)*60 + f.minute;
  return {day, min, sec:f.second, offset:(day+min*60000-Math.floor(utc/60000)*60000)/60000};
}
// Use the first occurrence of a repeated wall time. Skip forward over a DST gap.
function fromWall(day, min, sec, city) {
  const target = day+(min*60+sec)*1000;
  const before = local(target-86400000,city).offset;
  const after = local(target+86400000,city).offset;
  const candidates = [...new Set([before,after])].map(z=>target-z*60000).sort((a,b)=>a-b);
  for (const t of candidates) if (t+local(t,city).offset*60000===target) return t;
  return candidates[candidates.length-1];
}
// Same local date, horizon and iterations as src/SunTimes.cpp. JS uses doubles.
function solar(day, offset, lat, lon) {
  const base = day/86400000 - 10957.5;
  function position(min) {
    const n = base + (min-offset)/1440;
    const L = mod(280.460+0.9856474*n,360);
    const g = mod(357.528+0.9856003*n,360)*rad;
    const lam = (L+1.915*Math.sin(g)+0.020*Math.sin(2*g))*rad;
    const eps = (23.439-0.0000004*n)*rad;
    const decl = Math.asin(Math.sin(eps)*Math.sin(lam));
    const ra = Math.atan2(Math.cos(eps)*Math.sin(lam),Math.cos(lam))/rad;
    const eq = 4*(mod(L-ra+180,360)-180);
    const num = Math.sin(-0.833*rad) - Math.sin(lat*rad)*Math.sin(decl);
    const den = Math.cos(lat*rad)*Math.cos(decl);
    return {noon:720-4*lon-eq+offset, c:den<1e-6?(num>0?2:-2):num/den};
  }
  const {noon,c} = position(position(720).noon);
  if (Math.abs(c)>1) return {kind:c>1?'night':'day'};
  function edge(sign) {
    let t=noon;
    for(let i=0;i<3;i++) {
      const pos=position(t);
      t=pos.noon+sign*4*Math.acos(Math.max(-1,Math.min(1,pos.c)))/rad;
    }
    return mod(Math.round(t),1440);
  }
  return {kind:'normal',rise:edge(-1),set:edge(1)};
}
function daylight(s,min) {
  if(s.kind!=='normal') return {lit:s.kind==='day',phase:null};
  const len=mod(s.set-s.rise,1440), elapsed=mod(min-s.rise,1440);
  if(!len) return {lit:false,phase:null};
  return {lit:elapsed<len, phase:elapsed<len?elapsed/len:null};
}
const cache=new Map();
function model(utc,city,lang) {
  const t=local(utc,city), d=new Date(t.day), data=cities[city];
  const key=[city,t.day,t.offset].join('/');
  if(!cache.has(key)) {
    if(cache.size>=24) cache.clear();
    cache.set(key,solar(t.day,t.offset,data[3],data[4]));
  }
  const sun=cache.get(key);
  return {...t, city:data[lang].toUpperCase(), l:lang,
    hh:pad(Math.floor(t.min/60)),mm:pad(t.min%60),ss:pad(t.sec),time:hm(t.min),
    wd:weekdays[lang].split(' ')[d.getUTCDay()], date:pad(d.getUTCDate()),
    mon:months[lang].split(' ')[d.getUTCMonth()],sun,...daylight(sun,t.min)};
}
const cardinal = [
  'ноль один два три четыре пять шесть семь восемь девять десять одиннадцать двенадцать тринадцать четырнадцать пятнадцать шестнадцать семнадцать восемнадцать девятнадцать',
  'нуль одна дві три чотири п’ять шість сім вісім дев’ять десять одинадцять дванадцять тринадцять чотирнадцять п’ятнадцять шістнадцять сімнадцять вісімнадцять дев’ятнадцять',
  'oh one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen'
].map(s=>s.split(' '));
const tens = ['двадцать тридцать сорок пятьдесят','двадцять тридцять сорок п’ятдесят',
  'twenty thirty forty fifty'].map(s=>s.split(' '));
const hourNames = ['двенадцать час два три четыре пять шесть семь восемь девять десять одиннадцать',
  'дванадцята перша друга третя четверта п’ята шоста сьома восьма дев’ята десята одинадцята',
  'twelve one two three four five six seven eight nine ten eleven'].map(s=>s.split(' '));
const ruNext='двенадцатого первого второго третьего четвёртого пятого шестого седьмого восьмого девятого десятого одиннадцатого'.split(' ');
const ukNext='дванадцяту першу другу третю четверту п’яту шосту сьому восьму дев’яту десяту одинадцяту'.split(' ');
function words(min, l) {
  const h=Math.floor(min/60),m=min%60,next=(h+1)%12;
  const cur=hourNames[l][h%12], to=hourNames[l][next];
  if(!m) {
    if(h===0||h===12) return [h?pick(l,'полдень','полудень','noon'):pick(l,'полночь','північ','midnight')];
    return l===2?[cur,'o’clock']:[pick(l,'ровно','рівно',''),cur];
  }
  if(m===15) return [[ 'четверть',ruNext[next] ],['чверть на',ukNext[next]],['quarter past',to]][l];
  if(m===30) return [[ 'половина',ruNext[next] ],['пів на',ukNext[next]],['half past',to]][l];
  if(m===45) return [[ 'без четверти',to ],['за чверть',to],['quarter to',to]][l];
  const a=cardinal[l];
  if(m<10) return [cur,a[0]+' '+a[m]];
  if(m<20) return [cur,a[m]];
  return [cur,tens[l][Math.floor(m/10)-2],...(m%10?[a[m%10]]:[])];
}
const names = ['Перекидные','Солнечная дуга','Время словами','Хронометр','Матрица','Орбиты','Плакат','Два города','Ночные'];
const bg='#080b11', white='#f3f5f8', grey='#a7b3c4', amber='#ffb946';
let g;
function rect(x,y,w,h,c,r=0) {
  g.fillStyle=c;
  if(!r) return g.fillRect(x,y,w,h);
  g.beginPath(); g.roundRect(x,y,w,h,r); g.fill();
}
function disc(x,y,r,c) {
  g.beginPath();g.arc(x,y,r,0,TAU);g.fillStyle=c;g.fill();
}
function arc(x,y,r,a,b,c,w=1) {
  g.beginPath();g.arc(x,y,r,a,b);g.strokeStyle=c;g.lineWidth=w;g.stroke();
}
function line(x,y,a,b,c,w=1) {
  g.beginPath();g.moveTo(x,y);g.lineTo(a,b);g.strokeStyle=c;g.lineWidth=w;g.stroke();
}
function label(txt,x,y,size,c=white,weight=700,align='center',width=220,family='Arial, sans-serif') {
  g.save();
  g.font=weight+' '+size+'px '+family;
  g.textAlign=align;g.textBaseline='alphabetic';g.fillStyle=c;
  const m=g.measureText(txt);
  const mid=(m.actualBoundingBoxAscent-m.actualBoundingBoxDescent)/2;
  g.translate(x,y);g.scale(Math.min(1,width/Math.max(1,m.width)),1);
  g.fillText(txt,0,mid);g.restore();
}
function clipped(x,y,w,h,fn) {
  g.save();g.beginPath();g.rect(x,y,w,h);g.clip();fn();g.restore();
}
function sunIcon(x,y,c,r=5) {
  disc(x,y,r,c);
  for(let i=0;i<8;i++){
    const a=i*TAU/8,X=Math.cos(a),Y=Math.sin(a);
    line(x+(r+2)*X,y+(r+2)*Y,x+(r+5)*X,y+(r+5)*Y,c,1.4);
  }
}
function moon(x,y,r,c,sky) {
  disc(x,y,r,c);disc(x+r*.43,y-r*.32,r*.88,sky);
}
function date(t) {return t.wd+'  '+t.date+' '+t.mon}
function row(t,c) {
  label(t.city,13,36,12,c,700,'left',101);
  label(date(t),227,36,12,grey,700,'right',106);
}
function flip(t,other,opts) {
  row(t,amber);
  const phase=opts.frame??1,prev=hm(t.min-1);
  function card(x,now,was) {
    const y=54,w=103,h=100,mid=y+h/2;
    const tilt=phase<1 && now!==was;
    function panel(val,top,scale=1,shade=0) {
      if(scale<.003) return;
      g.save();g.translate(0,mid);g.scale(1,scale);g.translate(0,-mid);
      clipped(x,top?y:mid,w,h/2,()=>{
        rect(x,y,w,h,top?'#30343b':'#23262e',9);
        label(val,x+w/2,mid,84,top?'#fff9e9':'#e8e3d6',800,'center',92);
        if(shade) rect(x,y,w,h,'rgba(0,0,0,'+shade+')',9);
      });g.restore();
    }
    panel(now,true);panel(tilt?was:now,false);
    if(tilt) {
      const k=Math.cos(Math.PI*phase);
      panel(k>0?was:now,k>0,Math.abs(k),.55*(1-Math.abs(k)));
    }
    rect(x,mid-1,w,2,'#07090c');
    for(const p of [x+1,x+w-5]) {
      rect(p,mid-6,4,12,'#121419',2); rect(p+1,mid-4,2,8,'#666872',1);
    }
  }
  card(10,t.hh,prev.slice(0,2));card(127,t.mm,prev.slice(3));
  for(let i=0;i<60;i++) {
    const h=i%5===0?11:5;
    rect(13+i*3,177-h/2,2,h,i<t.sec?amber:'#343943');
  }
  label(t.ss,227,177,20,amber,700,'right',29);
}
function landscape(points,c) {
  g.beginPath();g.moveTo(5,151);
  for (const [x,y] of points) g.lineTo(x,y);
  g.lineTo(235,151);g.closePath();g.fillStyle=c;g.fill();
}
function solarFace(t) {
  const {lit,phase,sun:s,l}=t, light=lit?'#ffdc76':'#bccfff';
  const sky=g.createLinearGradient(0,37,0,152);
  sky.addColorStop(0,bg);sky.addColorStop(.62,lit?'#183f59':'#101b3a');
  sky.addColorStop(1,lit?'#e79950':'#394477');
  clipped(5,22,230,130,()=>{
    rect(5,22,230,130,sky);
    if(!lit) {
      for(let i=0;i<26;i++) disc(10+((i*67)%217),35+(i*43)%88,i%4?.65:1,'#bfcbea');
      moon(203,52,10,light,'#0a0f1a');
    }
    label(t.time,120,49,46,white,700,'center',160);
    const at=p=>[26+188*p,134-48*4*p*(1-p)];
    for(let i=0;s.kind==='normal' && i<80;i++) {
      const done=phase!==null && i/80<phase;
      if(done || i%3!==0) line(...at(i/80),...at((i+1)/80),done?light:lit?'#d2e0e3':'#7286b2',done?2.4:1.35);
    }
    if(lit) {
      const [x,y]=at(phase??.5);disc(x,y,14,'#ffc65338');sunIcon(x,y,light,7);
    }
    landscape([[5,128],[21,137],[44,124],[52,127],[65,121],[94,141],[112,136],
      [134,139],[169,118],[181,127],[192,121],[215,139],[235,128]],lit?'#35516a':'#1d2b4b');
    landscape([[5,136],[30,143],[50,134],[76,141],[88,139],[133,149],[165,136],
      [180,137],[193,132],[204,137],[235,125]],lit?'#122434':'#0c1425');
    for(let i=0;i<13;i++) {
      const x=7+(i*7)%43+(i>6?180:0), bottom=150, h=9+(i*17)%23;
      g.fillStyle='#08101a';g.beginPath();g.moveTo(x,bottom-h);g.lineTo(x-5,bottom);
      g.lineTo(x+5,bottom);g.fill();
    }
    line(5,150,235,150,'#080b11',3);
  });
  if(s.kind!=='normal') {
    label(lit?pick(l,'ПОЛЯРНЫЙ ДЕНЬ','ПОЛЯРНИЙ ДЕНЬ','POLAR DAY'):pick(l,'ПОЛЯРНАЯ НОЧЬ','ПОЛЯРНА НІЧ','POLAR NIGHT'),120,174,16,light);
    return;
  }
  for(let i=0;i<2;i++){
    const x=i?176:64,c=i?'#fa9978':'#ffcd63',dir=i?1:-1;
    line(x-38,162-dir*4,x-38,162+dir*4,c,1.5);
    for(const d of [-1,1]) line(x-38,162+dir*4,x-38+d*4,162,c,1.5);
    label(i?pick(l,'ЗАКАТ','ЗАХІД','SUNSET'):pick(l,'ВОСХОД','СХІД','SUNRISE'),x+6,162,11,c,700,'center',74);
    label(hm(i?s.set:s.rise),x,182,21,white);
  }
  rect(119,159,1,31,'#35414b');
}
function wordFace(t) {
  const {l}=t, rows=words(t.min,l), ink='#96f2c0';
  label(date(t),14,37,12,grey,700,'left',150);
  for(let i=0;i<3;i++) rect(199+i*10,31,6,12,i<rows.length?ink:'#2b4138',2);
  const step=rows.length>2?32:41;
  const size=rows.length>2?32:rows.length>1?38:44;
  rows.forEach((w,i)=>{
    const y=105+(i-(rows.length-1)/2)*step;
    label(w.toUpperCase(),13,y,size,i===0?white:ink,800,'left',213);
  });
  rect(14,160,212,1,'#294338');
  const hour=+t.hh,index=hour<5?0:hour<12?1:hour<18?2:hour<22?3:0;
  const part=pick(l,['НОЧЬ','УТРО','ДЕНЬ','ВЕЧЕР'],['НІЧ','РАНОК','ДЕНЬ','ВЕЧІР'],['NIGHT','MORNING','AFTERNOON','EVENING']);
  label(part[index],14,178,13,ink,700,'left',110);
  label(t.time,226,178,21,white,700,'right',86);
}
function dial(t) {
  const x=94,y=109,c='#ff7354';
  const point=(v,r)=>[x+Math.sin(v*TAU)*r,y-Math.cos(v*TAU)*r];
  disc(x,y,83,'#121a22');arc(x,y,83,0,TAU,'#485463',1.2);
  for(let i=0;i<60;i++) {
    const major=i%5===0;
    line(...point(i/60,major?69:74),...point(i/60,79),major?white:'#788795',major?2.5:1);
  }
  for(let h=3;h<=12;h+=3) label(String(h),...point(h/12,56),18,white);
  g.save();g.lineCap='round';
  line(...point(t.min/720,-8),...point(t.min/720,38),white,7);
  line(...point((t.min+t.sec/60)/60,-10),...point((t.min+t.sec/60)/60,62),'#c0cddd',4.5);
  line(...point(t.sec/60,-18),...point(t.sec/60,70),c,1.6);g.restore();
  disc(x,y,5,c);disc(x,y,2,bg);
  rect(184,63,44,22,c,4);label(t.wd,206,74,13,bg);
  label(t.date,206,104,31,white);
  label(t.mon,206,129,13,grey);
  label(t.time,206,151,13,c,700,'center',45);
}
const dotPattern=[
  '0e11131519110e','040c040404040e','0e11010204081f','1e01010e01011e','02060a121f0202',
  '1f10101e01011e','0e10101e11110e','1f010204080808','0e11110e11110e','0e11110f01010e',
  '00000100010000'
].map(code=>code.match(/../g).map(s=>parseInt(s,16)));
function matrix(t) {
  const c='#ff9e2d';
  row(t,c);rect(12,54,216,1,'#4b311f');
  let i=0;
  for(const ch of t.time) {
    const colon=ch===':',bits=dotPattern[colon?10:+ch];
    for(let x=0;x<(colon?1:5);x++)for(let y=0;y<7;y++){
      disc(18+(i+x)*8.5,79+y*8.5,3.25,bits[y]&(1<<(colon?0:4-x))?c:'#301e14');
    }
    i+=colon?2:6;
  }
  rect(12,154,216,1,'#4b311f');
  for(let j=0;j<60;j++){
    rect(13+Math.floor(j/10)*29+(j%10%5)*5,169+(Math.floor(j/5)%2)*9,4,6,j<t.sec?c:'#412c19',1);
  }
  label(t.ss,226,177,23,c,700,'right',34);
}
function rings(t) {
  const cols=['#78a6ff','#57e9c0','#fa8eaa'],x=120,y=110;
  const k=[(t.min%720+t.sec/60)/720,(t.min%60+t.sec/60)/60,t.sec/60];
  for(let i=0;i<3;i++) {
    const r=80-i*12, a=-Math.PI/2;
    arc(x,y,r,0,TAU,['#152139','#0f2c2b','#32202b'][i],7);
    if(k[i]>0) arc(x,y,r,a,a+TAU*k[i],cols[i],7);
    disc(x+Math.sin(TAU*k[i])*r,y-Math.cos(TAU*k[i])*r,4,cols[i]);
  }
  label(t.wd+' '+t.date,120,84,12,grey);
  label(t.time,120,111,36,white,800,'center',96);
  label(t.ss,120,136,15,cols[2]);
}
function poster(t) {
  const c='#c2e956',ink='#121b12';
  rect(11,26,139,166,c,9);
  label(t.hh,80,69,90,ink,900,'center',124);
  label(t.mm,80,149,90,ink,900,'center',124);
  rect(158,26,71,166,'#1b2020',9);
  label(t.wd,193,47,16,c);
  label(t.date,193,81,40,white,800,'center',63);
  label(t.mon,193,109,14,grey);
  rect(171,128,45,1,'#454c48');
  label(t.ss,193,158,26,c);
  rect(171,180,45,2,'#505647');rect(171,180,45*t.sec/60,2,c);
}
function dual(t,other) {
  [t,other].forEach((v,i)=>{
    const y=i?113:26,base=i?'#15223a':'#102c2d',ink=i?'#93baff':'#74e2d1';
    rect(10,y,220,80,base,9);
    if(v.lit) sunIcon(29,y+18,ink,4); else moon(29,y+18,7,ink,base);
    label(v.city,45,y+18,13,ink,700,'left',124);
    const shift=(v.day-t.day)/86400000;
    label(v.wd+(shift?' '+(shift>0?'+':'')+shift:''),218,y+18,12,grey,700,'right',50);
    label(v.time,21,y+53,49,white,700,'left',140);
    label(v.ss,217,y+58,22,ink,700,'right',45);
  });
}
const segments=[63,6,91,79,102,109,125,7,127,111];
function night(t) {
  const a='#e96438',weak='#271411';
  function digit(x,n) {
    const top=58, thick=6,w=42,h=90;
    for(let i=0;i<7;i++){
      const c=segments[n]&(1<<i)?a:weak;
      if([0,3,6].includes(i)) rect(x+4,top+(i===0?0:i===3?h-6:h/2-3),w-8,thick,c,3);
      else rect(x+(i<3?w-thick:0),top+(i===1||i===5?6:h/2+3),thick,36,c,3);
    }
  }
  [...t.hh,...t.mm].forEach((n,i)=>digit(15+i*49+(i>1?21:0),+n));
  disc(120,86,3.5,a);disc(120,119,3.5,a);
  label(date(t),120,177,14,'#b76044');
}
function status(t,state) {
  const warn=state==='test',unknown=state==='invalid';
  label(unknown?'IP  --':'IP  192.0.2.15',10,13,10,grey,500,'left',147,'monospace');
  for(let i=0;i<4;i++) disc(182+12*i,13,4,unknown?(i?'#404954':'#ff453a'):i<2?'#47df79':'#404954');
  const c=unknown?'#ffcc59':warn?'#ffffff':'#65ec91';
  rect(8,200,224,34,warn?'#c32227':'#16222a',8);
  const msg=warn?pick(t.l,'ТЕСТ ТРЕВОГИ','ТЕСТ ТРИВОГИ','ALERT TEST'):
    unknown?pick(t.l,'СТАТУС НЕИЗВЕСТЕН','СТАН НЕВІДОМИЙ','STATUS UNKNOWN'):
    pick(t.l,'ТРЕВОГИ НЕТ','ТРИВОГИ НЕМАЄ','ALL CLEAR');
  label(msg,120,212,15,c,700,'center',192);
  label(t.city,120,227,9,warn?white:grey,600,'center',185);
  if(warn){g.strokeStyle='#ff3c36';g.lineWidth=4;g.strokeRect(2,2,236,236)}
}
const paint=[flip,solarFace,wordFace,dial,matrix,rings,poster,dual,night];
function draw(canvas,index,t,other,opts={}) {
  g=canvas.getContext('2d');g.save();rect(0,0,240,240,bg);
  const plain=opts.state==='clean';
  const invalid=opts.state==='invalid';
  clipped(4,plain?4:22,232,plain?232:175,()=>{
    if(plain)g.translate(0,10);
    if(invalid) {
      label('--:--',120,97,62,white);
      label(pick(t.l,'ВРЕМЯ НЕИЗВЕСТНО','ЧАС НЕВІДОМИЙ','TIME UNKNOWN'),120,154,15,amber);
    } else paint[index](t,other,opts);
  });
  if(!plain)status(t,opts.state);
  g.restore();
}
return {draw,model,solar,daylight,local,fromWall,words,names,cities,hm,pad};
})();
if(typeof module!=='undefined' && module.exports) module.exports=Faces;
