const {chromium}=require('playwright');const fs=require('fs');
const ink='#1d2226';
function rnd(s){return()=>{s=(s*16807)%2147483647;return s/2147483647}}
const r=rnd(57);
function panel(i){const cx=512,top=250,by=610,W=640,a=512-W/2+i*W/8*1,b=a+W/8;const da=a-cx,db=b-cx;
 return {d:`M${cx},${top} C${cx+da*.62},${top} ${a},${top+150} ${a},${by} Q${(a+b)/2},${by-44} ${b},${by} C${b},${top+150} ${cx+db*.62},${top} ${cx},${top}Z`,a,b,da,db,cx,top,by}}
function big(small){
 const N=small?4:8;
 function pan(i){const cx=512,top=small?200:235,by=small?600:590,W=small?800:690,a=512-W/2+i*W/N,b=a+W/N;const da=a-cx,db=b-cx;
  return {d:`M${cx},${top} C${cx+da*.62},${top} ${a},${top+150} ${a},${by} Q${(a+b)/2},${by-(small?70:46)} ${b},${by} C${b},${top+150} ${cx+db*.62},${top} ${cx},${top}Z`,a,b,da,db,cx,top,by}}
 let s='';
 if(!small){for(let x=70;x<960;x+=11){const e=Math.abs(x-512)/450;s+=`<path d="M${x},60 V${Math.abs(x-512)<365?420:430+r()*380}" stroke="${ink}" stroke-width="${1.5+3.2*Math.pow(e,2)+r()}" opacity=".75"/>`}
 for(let k=0;k<60;k++){const x=90+r()*850,y=80+r()*650,l=36+r()*34;const d=(x-512)/370;if(Math.abs(d)<1&&y+l>590-400*Math.sqrt(1-d*d)-20)continue;s+=`<path d="M${x},${y} l${-l*.28},${l}" stroke="#eee8d6" stroke-width="6" stroke-linecap="round"/>`}}
 const pole=small?'M512,560 V740 a75,75 0 0 0 150,0 V715':'M512,540 V742 a58,58 0 0 0 116,0 V722';
 const pw=small?70:48;
 s+=`<path d="${pole}" fill="none" stroke="${ink}" stroke-width="${pw}" stroke-linecap="round"/><path d="${pole}" fill="none" stroke="#a9806c" stroke-width="${pw-(small?34:22)}" stroke-linecap="round"/>`;
 for(let i=0;i<N;i++){const p=pan(i);const fill=i%2==0?'#f2b93b':'#ece5d2';
  s+=`<clipPath id="c${small}${i}"><path d="${p.d}"/></clipPath><path d="${p.d}" fill="${fill}"/>`;
  if(!small){const sh=.2+.8*i/7;s+=`<g clip-path="url(#c${small}${i})">`;for(let k=1;k<9;k++){const u=Math.pow(k/9,1.5-.8*sh),e=p.b-(p.b-p.a)*u,de=e-p.cx,w=(1+6*sh)*(1-u);if(w<1)continue;s+=`<path d="M${p.cx},${p.top} C${p.cx+de*.62},${p.top} ${e},${p.top+150} ${e},${p.by}" fill="none" stroke="${ink}" stroke-width="${w}"/>`}s+='</g>'}
  s+=`<path d="${p.d}" fill="none" stroke="${ink}" stroke-width="${small?34:15}" stroke-linejoin="round"/>`}
 s+=small?`<path d="M490,205 L512,110 L534,205Z" fill="${ink}" stroke="${ink}" stroke-width="16"/>`:`<path d="M497,240 L512,160 L527,240Z" fill="${ink}" stroke="${ink}" stroke-width="8"/>`;
 const bg='#a9b7bf';
 const ground=small?'':`<rect x="0" y="822" width="1024" height="30" fill="#8d6b58"/><path d="M0,820H1024M0,838H1024M0,854H1024" stroke="${ink}" stroke-width="7"/><rect y="854" width="1024" height="200" fill="${ink}"/>`;
 const m=small?20:34,rr=small?170:140;
 return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024"><defs><filter id="rough" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency=".022" numOctaves="3" seed="4"/><feDisplacementMap in="SourceGraphic" scale="${small?0:13}" xChannelSelector="R" yChannelSelector="G"/></filter>
 <filter id="grain" x="0" y="0" width="100%" height="100%"><feTurbulence type="fractalNoise" baseFrequency=".7" numOctaves="2" seed="9"/><feColorMatrix values="0 0 0 0 .1  0 0 0 0 .1  0 0 0 0 .1  0 0 0 1.4 -.62"/></filter>
 <clipPath id="f${small}"><rect x="${m}" y="${m}" width="${1024-2*m}" height="${1024-2*m}" rx="${rr}"/></clipPath></defs>
 <g filter="url(#rough)"><g clip-path="url(#f${small})"><rect width="1024" height="1024" fill="${bg}"/>${ground}${s}${small?'':'<rect width="1024" height="1024" filter="url(#grain)" opacity=".5"/>'}</g>
 <rect x="${m}" y="${m}" width="${1024-2*m}" height="${1024-2*m}" rx="${rr}" fill="none" stroke="${ink}" stroke-width="${small?44:24}"/></g></svg>`}
(async()=>{const b=await chromium.launch();for(const [sm,size,out] of [[0,1024,'icon.png'],[1,128,'icon-small.png']]){const p=await b.newPage({viewport:{width:size,height:size}});await p.setContent(`<style>*{margin:0}svg{width:${size}px;height:${size}px;display:block}</style>${big(sm)}`);await p.screenshot({path:out,omitBackground:true});}
await b.close()})()
