// Shapes of the mockups. Only what juce::Graphics does quickly: filled and stroked paths, linear
// and radial gradients, images. No blur, no shadow filter, no conic gradient, no blend mode.
'use strict';
let c;                                                   // the current 2D context
const PI = Math.PI, TAU = 2 * PI;
const T = { deep:'#101113', ground:'#17181a', well:'#17181a', canvas:'#1b1c1f', recess:'#212326', panel:'#26282b', grouped:'#2a2c2f', raised:'#2c2f32',
  menu:'#303336', row:'#363a3e', control:'#3c4044', line:'#303336', outline:'#3d4145', text:'#e6e3dc', text2:'#aeb0ae', text3:'#969a9c', off:'#63686d', ink:'#141516', on:'#ece7db', select:'#fffaf0' };
const hex = h => { h = h.replace('#',''); return [0,2,4].map(i => parseInt(h.substr(i,2),16)); };
const toHex = a => '#' + a.map(v => Math.round(Math.max(0,Math.min(255,v))).toString(16).padStart(2,'0')).join('');
const mix = (a,b,t) => { const x = hex(a), y = hex(b); return toHex(x.map((v,i) => v + (y[i]-v)*t)); };
const al = (h,a) => { const x = hex(h); return `rgba(${x[0]},${x[1]},${x[2]},${a})`; };
const lighten = (h,t) => mix(h,'#ffffff',t), darken = (h,t) => mix(h,'#000000',t);
const clamp = (v,a=0,b=1) => Math.max(a,Math.min(b,v));
function rng(seed){ let s = seed>>>0; return () => { s = (s*1664525+1013904223)>>>0; return s/4294967296; }; }

function rr(x,y,w,h,r){ c.beginPath(); c.roundRect(x,y,w,h,r); }
function fillR(x,y,w,h,r,f){ rr(x,y,w,h,r); c.fillStyle=f; c.fill(); }
function rect(x,y,w,h,f){ c.fillStyle=f; c.fillRect(x,y,w,h); }
function lin(x1,y1,x2,y2,...s){ const g=c.createLinearGradient(x1,y1,x2,y2); s.forEach(([o,k])=>g.addColorStop(o,k)); return g; }
function rad(x,y,r,...s){ const g=c.createRadialGradient(x,y,0,x,y,r); s.forEach(([o,k])=>g.addColorStop(o,k)); return g; }
function vert(y1,y2,a,b){ return lin(0,y1,0,y2,[0,a],[1,b]); }
function circ(x,y,r,f){ c.beginPath(); c.arc(x,y,r,0,TAU); c.fillStyle=f; c.fill(); }
function ring(x,y,r,w,s){ c.beginPath(); c.arc(x,y,r,0,TAU); c.lineWidth=w; c.strokeStyle=s; c.stroke(); }
function line(x1,y1,x2,y2,s,w=1){ c.beginPath(); c.moveTo(x1,y1); c.lineTo(x2,y2); c.lineWidth=w; c.strokeStyle=s; c.lineCap='butt'; c.stroke(); }
function poly(pts){ c.beginPath(); pts.forEach((p,i)=> i ? c.lineTo(p[0],p[1]) : c.moveTo(p[0],p[1])); }
function stroke(pts,s,w=1.5){ poly(pts); c.strokeStyle=s; c.lineWidth=w; c.lineJoin='round'; c.lineCap='round'; c.stroke(); }
function area(pts,base,f){ poly(pts); c.lineTo(pts[pts.length-1][0],base); c.lineTo(pts[0][0],base); c.closePath(); c.fillStyle=f; c.fill(); }
/** The lit curve of the family: two wide faint strokes under the line. */
function glow(pts,col,w=1.8,amount=1){ stroke(pts,al(col,.09*amount),w*5); stroke(pts,al(col,.18*amount),w*2.6); stroke(pts,lighten(col,.12),w); }
function clip(x,y,w,h,r,f){ c.save(); rr(x,y,w,h,r); c.clip(); f(); c.restore(); }

const FONT = { read:[22,500], big:[17,500], title:[13,600], body:[11,400], strong:[11,600], small:[10,400], smallStrong:[10,600], tiny:[9,500] };
function font(s){ const f=FONT[s]; c.font=`${f[1]} ${f[0]}px Plex`; return f[0]; }
function text(s,x,y,st='body',col=T.text,a='left'){ const z=font(st); c.fillStyle=col; c.textAlign=a; c.textBaseline='alphabetic'; c.fillText(s,x,Math.round(y+z*.36)); }
function tw(s,st='body'){ font(st); return c.measureText(s).width; }

function topLine(x,y,w,r,col){ c.save(); c.beginPath(); c.rect(x-1,y-1,w+2,r+1); c.clip(); rr(x+.5,y+.5,w-1,r*3+4,r); c.strokeStyle=col; c.lineWidth=1; c.stroke(); c.restore(); }
function raised(x,y,w,h,top,bot,r=5){ fillR(x,y+1,w,h-1,r,'rgba(0,0,0,.38)'); fillR(x,y,w,h-1,r,vert(y,y+h,top,bot)); topLine(x,y,w,r,'rgba(255,255,255,.07)'); }
function sunk(x,y,w,h,r=5,f=T.well){ fillR(x,y+1,w,h-1,r,'rgba(255,255,255,.055)'); fillR(x,y,w,h-1,r,f); topLine(x,y,w,r,'rgba(0,0,0,.42)'); }

const ICON = { power:"M12 2v10 M18.4 6.6a9 9 0 1 1-12.77.04", chev:"M6 9l6 6 6-6", left:"m15 18-6-6 6-6", right:"M9 18l6-6-6-6", undo:"M9 14 4 9l5-5 M4 9h10.5a5.5 5.5 0 0 1 5.5 5.5 5.5 5.5 0 0 1-5.5 5.5H11", redo:"M15 14l5-5-5-5 M20 9H9.5A5.5 5.5 0 0 0 4 14.5 5.5 5.5 0 0 0 9.5 20H13",
 cross:"M18 6 6 18 M6 6l12 12", max:"M15 3h6v6 M21 3l-7 7 M3 21l7-7 M9 21H3v-6", dock:"M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2z M3 15h18",
 heart:"M12 20.5C5 15.5 2.5 12 2.5 8.6 2.5 5.8 4.7 3.8 7.2 3.8c2 0 3.7 1.1 4.8 3 1.100-1.900 2.800-3 4.800-3 2.500 0 4.700 2 4.700 4.800 0 3.400-2.500 6.900-9.500 11.900z", plus:"M5 12h14 M12 5v14", search:"M21 21l-4.34-4.34 M3 11a8 8 0 1 0 16 0a8 8 0 1 0 -16 0z", folder:"M20 20a2 2 0 0 0 2-2V8a2 2 0 0 0-2-2h-7.900a2 2 0 0 1-1.690-.9L9.600 3.900A2 2 0 0 0 7.930 3H4a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2Z", head:"M3 14h3a2 2 0 0 1 2 2v3a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-7a9 9 0 0 1 18 0v7a2 2 0 0 1-2 2h-1a2 2 0 0 1-2-2v-3a2 2 0 0 1 2-2h3",
 link:"M9 17H7A5 5 0 0 1 7 7h2 M15 7h2a5 5 0 0 1 0 10h-2 M8 12h8", dice:"M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1 -2 2h-14a2 2 0 0 1 -2 -2v-14a2 2 0 0 1 2 -2z M8 8h.01 M16 16h.01 M12 12h.01" };
/** Glyph of each device on a 24 grid: also for the browser, the picker and the mixer's slots. */
const GLYPH = { synth:"M2 17c2.500 0 2.500-10 5-10s2.500 10 5 10 2.500-10 5-10 2.500 5 5 5 M4 21h16", bass808:"M2 12c1-9 3-9 4 0s3 7 4 0 2.500-5 3.300 0 2 3 2.700 0h6", drum:"M3 8a9 4 0 1 0 18 0a9 4 0 1 0 -18 0z M3 8v8a9 4 0 0 0 18 0V8",
 sampler:"M3 10v4 M6.600 6v12 M10.200 9v6 M13.800 3v18 M17.400 8v8 M21 11v2", instrument:"M4 20V9c0-4 3-6 6.500-6S16 6 16 9s4 2 4 6v5z M4 15h16 M8 15v5 M12 15v5 M16 15v5", eq:"M2 14c4 0 4-7 8-7s4 10 8 10 3-5 4-5", compressor:"M4 20 12 11 20 8 M4 4v16h16", reverb:"M3 21V10a9 7 0 0 1 18 0v11 M7.500 21v-9a4.500 4 0 0 1 9 0v9 M11 21v-6h2v6",
 delay:"M2.500 12a3.500 3.500 0 1 0 7 0a3.500 3.500 0 1 0 -7 0z M12.500 12a2.400 2.400 0 1 0 4.800 0a2.400 2.400 0 1 0 -4.800 0z M20 12a1.300 1.300 0 1 0 2.600 0a1.300 1.300 0 1 0 -2.600 0z", saturator:"M2 19h4c5 0 5-14 10-14h6", arp:"M3 18h3 M8 13h3 M13 8h3 M18 3h3 M18 18h3 M13 18h.01" };
function icon(d,x,y,s,col,fill=false,w=2){ c.save(); c.translate(x-s/2,y-s/2); c.scale(s/24,s/24); const p=new Path2D(d); if(fill){c.fillStyle=col;c.fill(p);} c.strokeStyle=col; c.lineWidth=w; c.lineCap='round'; c.lineJoin='round'; c.stroke(p); c.restore(); }

// ------------------------------------------------------------------ controls
const SW = PI*.75, ang = f => -PI/2 + SW*(2*clamp(f)-1);
function cap(kind,x,y,r,f,accent,dis){
  const a = ang(f), on = accent, P=(rr0,rr1,col,w)=>{ c.beginPath(); c.moveTo(x+Math.cos(a)*rr0,y+Math.sin(a)*rr0); c.lineTo(x+Math.cos(a)*rr1,y+Math.sin(a)*rr1); c.strokeStyle=col; c.lineWidth=w; c.lineCap='round'; c.stroke(); };
  const pw = Math.max(1.7, r*.09);
  if (kind!=='halo') { circ(x,y+r*.16,r*1.03,'rgba(0,0,0,.22)'); circ(x,y+r*.08,r*1.02,'rgba(0,0,0,.32)'); }
  if (kind==='slate') {
    circ(x,y,r,vert(y-r,y+r,'#5b6066','#34383c'));
    circ(x,y,r-Math.max(1.4,r*.09),vert(y-r,y+r,'#4a4f54','#3c4044'));
    c.beginPath(); c.arc(x,y,r-.5,0,TAU); c.strokeStyle=vert(y-r,y+r,'rgba(255,255,255,.26)','rgba(255,255,255,.02)'); c.lineWidth=1; c.stroke();
    P(r*.45,r-2.4,T.select,pw);
  } else if (kind==='metal') {
    circ(x,y,r,vert(y-r,y+r,'#f1f2f2','#6f7579')); circ(x,y,r-1.2,vert(y-r,y+r,'#c9cdd0','#868c91'));
    const i=r*.80; circ(x,y,i,vert(y-i,y+i,'#8f959a','#d2d6d8')); circ(x,y,i-1,vert(y-i,y+i,'#cfd3d5','#a3a9ad'));
    c.save(); c.beginPath(); c.arc(x,y,i-1,0,TAU); c.clip();
    [[-.55,.42,.34],[PI-.55,.42,.30],[.9,.3,.10],[PI+.9,.3,.10]].forEach(([m,h,o],k)=>{ c.beginPath(); c.moveTo(x,y); c.arc(x,y,r,m-h,m+h); c.closePath(); c.fillStyle= k<2?`rgba(255,255,255,${o})`:`rgba(0,0,0,${o})`; c.fill(); }); c.restore();
    for(let q=i-3;q>3;q-=2.2) ring(x,y,q,.5,'rgba(0,0,0,.07)');
    P(i*.42,i-1.5,'#17181a',pw*1.15);
  } else if (kind==='bone') {
    circ(x,y,r,vert(y-r,y+r,'#fffaf0','#b7a888')); circ(x,y,r-Math.max(1.2,r*.08),vert(y-r,y+r,'#efe6d3','#d8cbb0'));
    circ(x,y,r*.62,vert(y-r*.6,y+r*.6,'#d9ccb1','#efe7d5')); P(r*.30,r-3,'#4a2f1c',pw*1.1);
  } else if (kind==='scallop') {
    c.beginPath(); const n=9; for(let i=0;i<=n*14;i++){ const t=i/(n*14)*TAU, q=r*(1.05-.13*Math.pow(.5+.5*Math.cos(t*n),3)); const X=x+Math.cos(t+a)*q,Y=y+Math.sin(t+a)*q; i?c.lineTo(X,Y):c.moveTo(X,Y);} c.closePath(); c.fillStyle=vert(y-r,y+r,'#4b4542','#171514'); c.fill(); c.strokeStyle=vert(y-r,y+r,'rgba(255,255,255,.30)','rgba(255,255,255,.02)'); c.lineWidth=1; c.stroke();
    circ(x,y,r*.74,vert(y-r*.7,y+r*.7,'#211e1c','#3b3633')); circ(x,y,r*.74-1,vert(y-r*.7,y+r*.7,'#35302d','#292523')); P(r*.18,r*.93,'#f6e7cf',pw*1.25);
  } else if (kind==='halo') {
    circ(x,y,r,rad(x,y-r*.2,r,[0,al(on,dis?.04:.20)],[1,al(on,.05)])); ring(x,y,r-.5,1,al(on,.30));
    const q=r*.66; circ(x+Math.cos(a)*q,y+Math.sin(a)*q,Math.max(2,r*.12),dis?T.off:'#ffffff');
  } else if (kind==='candy') {
    circ(x,y,r,vert(y-r,y+r,lighten(on,.45),darken(on,.30))); circ(x,y,r-1.3,vert(y-r,y+r,lighten(on,.13),darken(on,.09))); P(r*.40,r-3,T.ink,pw*1.2);
  } else if (kind==='disc') {
    circ(x,y,r,vert(y-r,y+r,'#4a5058','#2b2f35')); circ(x,y,r-1,vert(y-r,y+r,'#30353c','#363c44')); const q=r*.66; circ(x+Math.cos(a)*q,y+Math.sin(a)*q,Math.max(2,r*.13),on);
  }
}
/** A knob: cx and top of the cell, diameter over the arc. Label and value under it. */
function knob(cx,top,d,f,o){
  const cy=top+d/2, sw = d<30?2.2: d<44?2.8 : d<60?3.4:4.6, R=d/2-sw/2, body=R-sw/2-(d<30?1.8:d<60?2.8:4.2), from=o.bi?.5:0, col=o.dis?T.off:o.accent;
  c.lineCap='round'; if(o.dis) c.globalAlpha=.55;
  c.beginPath(); c.arc(cx,cy,R,ang(0),ang(1)); c.strokeStyle=o.track||T.deep; c.lineWidth=sw; c.stroke();
  if(Math.abs(f-from)>.002){ const a0=ang(Math.min(from,f)),a1=ang(Math.max(from,f)); if(d>=56){ c.lineCap='butt'; c.beginPath(); c.arc(cx,cy,R,a0,a1); c.strokeStyle=al(col,.16); c.lineWidth=sw*2.4; c.stroke(); c.lineCap='round'; } c.beginPath(); c.arc(cx,cy,R,a0,a1); c.strokeStyle=o.heat?heat(cx-R,cx+R):col; c.lineWidth=sw; c.stroke(); }
  cap(o.cap||'slate',cx,cy,body,f,o.accent,o.dis);
  if(o.mod!=null){ const r2=R-sw-.4; c.beginPath(); c.arc(cx,cy,r2,ang(Math.min(f,o.mod)),ang(Math.max(f,o.mod))); c.strokeStyle=o.modCol||'#ffb27a'; c.lineWidth=1.6; c.stroke(); }
  c.globalAlpha=1;
  const lab = d>=56?'strong':'small', gap = d>=56?12:10;
  if(o.label) text(o.label,cx,cy+d/2+gap,lab,o.dis?T.off:(d>=56?T.text:T.text2),'center');
  if(o.value!=null) text(o.value,cx,cy+d/2+gap+14,'body',o.dis?T.off:T.text,'center');
}
function heat(x1,x2){ return lin(x1,0,x2,0,[0,'#ffd27a'],[.55,'#ff9a3d'],[1,'#ff4e2e']); }
function choice(x,y,w,s,o={}){ const h=o.h||22; if(o.label) text(o.label,x-8,y+h/2,'body',T.text2,'right'); sunk(x,y,w,h,5); text(s,x+8,y+h/2,o.style||'body',o.col||T.text); icon(ICON.chev,x+w-11,y+h/2,10,T.text3); }
function button(x,y,w,s,on,o={}){ const h=o.h||22, col=o.accent; if(on) raised(x,y,w,h,col?lighten(col,.10):'#f4efe4',col?darken(col,.07):'#e2ddd0'); else raised(x,y,w,h,'#43474c','#393c40'); text(s,x+w/2,y+h/2,on?'strong':'body',on?T.ink:T.text,'center'); }
function segs(x,y,items,sel,o={}){ const h=o.h||24, ws=o.w?items.map(()=>o.w/items.length):items.map(s=>tw(s,'strong')+18), w=ws.reduce((a,b)=>a+b,0)+4; sunk(x,y,w,h,5); let q=x+2; items.forEach((s,i)=>{ if(i===sel){ const k=o.accent; raised(q,y+2,ws[i],h-5,k?lighten(k,.10):'#f4efe4',k?darken(k,.07):'#e2ddd0',3); } text(s,q+ws[i]/2,y+h/2-.5,i===sel?'strong':'body',i===sel?T.ink:T.text2,'center'); q+=ws[i]; }); return w; }
function slider(x,y,w,label,val,f,o={}){ const h=o.h||20; sunk(x,y,w,h,5); clip(x,y,w,h-1,5,()=>{ const x0=o.bi?x+w/2:x, x1=x+w*f; rect(Math.min(x0,x1),y,Math.abs(x1-x0),h,o.accent?al(o.accent,.30):T.row); }); topLine(x,y,w,5,'rgba(0,0,0,.42)'); text(label,x+8,y+h/2,'small',o.dis?T.off:T.text2); text(val,x+w-8,y+h/2,'small',o.dis?T.off:T.text,'right'); }
function handle(x,y,col,r=5){ circ(x,y,r*2.1,al(col,.16)); circ(x,y,r+1.3,T.deep); circ(x,y,r,col); circ(x,y,r*.42,'rgba(255,255,255,.85)'); }

/** The glass of a display: near black, tinted from below, with a dark rim and a light lip. */
function glass(x,y,w,h,accent,paint,o={}){
  const r=o.r??7; fillR(x-1,y-1,w+2,h+2.5,r+1,vert(y,y+h,'rgba(0,0,0,.55)','rgba(255,255,255,.10)'));
  clip(x,y,w,h,r,()=>{ rect(x,y,w,h,o.bg?vert(y,y+h,...o.bg):vert(y,y+h,mix('#0d0e10',accent,.03),mix('#101114',accent,.10)));
    if(o.glow!==0) rect(x,y,w,h,rad(x+w*(o.gx??.5),y+h*(o.gy??1.05),w*.62,[0,al(accent,o.glow??.15)],[1,al(accent,0)])); paint(x,y,w,h);
    rect(x,y,w,Math.min(26,h*.16),lin(0,y,0,y+Math.min(26,h*.16),[0,'rgba(0,0,0,.34)'],[1,'rgba(0,0,0,0)'])); });
}
function tag(s,x,y,col=T.text3,a='left'){ text(s,x,y,'small',col,a); }
/** A small label that stays readable over a drawing. */
function pill(s,x,y,col,a='left',o={}){ const w=tw(s,'small')+12, X=a==='right'?x-w:a==='center'?x-w/2:x; fillR(X,y-8,w,16,4,o.bg||'rgba(12,13,15,.72)'); text(s,X+w/2,y,'small',col,'center'); return w; }

// ------------------------------------------------------------------ frame
const HEAD=36, FOOT=36;
function plate(x,y,w,h,D){ fillR(x,y,w,h,8,vert(y,y+h,mix(T.raised,D.accent,D.tint??.07),mix(T.panel,D.accent,(D.tint??.07)*.45))); if(D.texture) clip(x,y,w,h,8,()=>D.texture(x,y,w,h)); }
function badge(D,x,y,s,off){ fillR(x,y,s,s,s*.26,off?T.control:vert(y,y+s,lighten(D.accent,.12),darken(D.accent,.12))); icon(GLYPH[D.id],x+s/2,y+s/2,s*.66,off?T.text3:T.ink,false,2.3); }
function iconBtn(ic,x,y,o={}){ if(o.on) fillR(x-11,y-11,22,22,5,'rgba(255,255,255,.08)'); icon(ICON[ic],x,y,o.s||13,o.col||T.text2,o.fill,o.w||2); }
function presetBar(D,x,y,w,h){ sunk(x,y,w,h,6,'#141517'); iconBtn('left',x+13,y+h/2,{s:12}); iconBtn('right',x+31,y+h/2,{s:12}); line(x+44.5,y+5,x+44.5,y+h-6,'rgba(255,255,255,.07)'); text(D.preset,x+54,y+h/2,'strong',T.text); icon(ICON.chev,x+54+tw(D.preset,'strong')+11,y+h/2,10,T.text3); icon(ICON.heart,x+w-15,y+h/2,12,D.fav?D.accent:T.text3,!!D.fav); }
function win(D,page,w,h){
  c.clearRect(0,0,w,h); plate(0,0,w,h,D);
  rr(0,0,w,HEAD,[8,8,0,0]); c.fillStyle=vert(0,HEAD,mix('#3c4044',D.accent,.11),mix('#303438',D.accent,.07)); c.fill(); topLine(0,0,w,8,'rgba(255,255,255,.10)'); rect(0,HEAD,w,1,'rgba(0,0,0,.35)');
  const m=HEAD/2; icon(ICON.power,18,m,13,D.accent,false,2.4); badge(D,33,m-10,20); text(D.name,61,m,'title'); 
  const pw=Math.min(300,w*.36), px=Math.round((w-pw)/2)-6; presetBar(D,px,m-12,pw,24);
  let q=w-16; iconBtn('cross',q,m); q-=24; iconBtn('dock',q,m); q-=18; icon(ICON.chev,q-3,m,9,T.text3); text('100 %',q-11,m,'small',T.text2,'right'); q-=tw('100 %','small')+31; iconBtn('redo',q,m,{col:T.off}); q-=22; iconBtn('undo',q,m); q-=18;
  sunk(q-44,m-11,44,22,5); raised(q-42,m-9,20,17,lighten(D.accent,.10),darken(D.accent,.07),3); text('A',q-32,m-.5,'strong',T.ink,'center'); text('B',q-12,m-.5,'body',T.text2,'center');
  // foot: pages on the left, what every device has on the right
  const y=h-FOOT; rect(12,y,w-24,1,'rgba(0,0,0,.22)'); segs(12,y+6,['Simple','Full'],page==='simple'?0:1); if(D.foot) D.foot(w,y);
}
function outFoot(D,items){ return (w,y)=>{ let x=w-12; meter(x-96,y+13,96,.72,.66); x-=112; [...items].reverse().forEach(([l,v,f,bi])=>{ const sw=104; slider(x-sw,y+8,sw,l,v,f,{accent:D.accent,bi}); x-=sw+8; }); }; }
function meter(x,y,w,a,b){ [a,b].forEach((v,i)=>{ const Y=y+i*6; fillR(x,Y,w,4,2,T.deep); clip(x,Y,w*v,4,2,()=>rect(x,Y,w,4,lin(x,0,x+w,0,[0,'#a7b3a8'],[.7,'#c9c98c'],[.86,'#e3c45e'],[1,'#f0804f']))); }); }
function rack(D,w,h=300,sel=false){
  plate(0,0,w,h,D); rr(0,0,w,30,[8,8,0,0]); c.fillStyle=vert(0,30,mix('#3c4044',D.accent,.11),mix('#303438',D.accent,.07)); c.fill(); topLine(0,0,w,8,'rgba(255,255,255,.10)'); rect(0,30,w,1,'rgba(0,0,0,.35)');
  icon(ICON.power,15,15,11.5,D.accent,false,2.4); badge(D,27,6,18); text(D.short||D.name,51,15,'strong'); const n=51+tw(D.short||D.name,'strong')+10; iconBtn('max',w-34,15,{s:11}); icon("M12 11.500v1 M5 11.500v1 M19 11.500v1",w-14,15,13,T.text2,false,2.6);
  const px=n+2, pw=w-50-px; sunk(px,4.5,pw,21,5,'#141517'); iconBtn('left',px+11,15,{s:10}); iconBtn('right',px+pw-11,15,{s:10}); let s=D.preset; font('small'); while(c.measureText(s).width>pw-44) s=s.slice(0,-2)+'…'; text(s,px+pw/2,15,'small',T.text,'center');
  if(sel){ rr(.75,.75,w-1.5,h-1.5,7.5); c.strokeStyle='rgba(236,231,219,.6)'; c.lineWidth=1.5; c.stroke(); }
}
/** A group on the full page. */
function group(x,y,w,h,title,D,o={}){ fillR(x,y,w,h,6,'rgba(0,0,0,.16)'); topLine(x,y,w,6,'rgba(0,0,0,.20)'); if(title) text(title,x+10,y+13,'smallStrong',o.on===false?T.off:mix(T.text2,D.accent,.35)); }
/** The same row with its labels on one line under a larger knob beside it. */
const under=(top,big,d)=>top+big+(big>=56?12:10)-d-(d>=56?12:10);
function knobs(x,y,w,list,D,d=34){ const n=list.length, s=w/n; list.forEach((k,i)=>{ if(!k) return; const [label,value,f,o={}]=k; knob(x+s*(i+.5),y,o.d||d,f,{accent:D.accent,cap:D.cap,label,value,...o}); }); }

const NOTE_W=[0,2,4,5,7,9,11];
/** Playable keys. lit: note numbers; range [lo,hi]: what the sound covers. */
function keys(x,y,w,h,lo,oct,D,o={}){ const n=oct*7+1, kw=w/n, lit=o.lit||[]; clip(x,y,w,h,5,()=>{ rect(x,y,w,h,'#0b0c0d');
  for(let i=0;i<n;i++){ const nn=lo+Math.floor(i/7)*12+NOTE_W[i%7], isLit=lit.includes(nn), out=o.range&&(nn<o.range[0]||nn>o.range[1]); rr(x+i*kw+.5,y-4,kw-1,h+3,3); c.fillStyle= isLit?vert(y,y+h,lighten(D.accent,.12),D.accent):out?vert(y,y+h,'#5b5c5b','#6d6e6c'):vert(y,y+h,'#cfcac0','#efebe2'); c.fill(); if(i%7===0) text('C'+(lo/12-1+Math.floor(i/7)),x+(i+.5)*kw,y+h-8,'tiny',isLit?T.ink:'#6b6a66','center'); if(o.root===nn){ circ(x+(i+.5)*kw,y+h-20,3.5,darken(D.accent,.25)); } }
  for(let i=0;i<n-1;i++){ const k=i%7; if([0,1,3,4,5].includes(k)){ const nn=lo+Math.floor(i/7)*12+NOTE_W[k]+1,isLit=lit.includes(nn); rr(x+(i+1)*kw-kw*.29,y-4,kw*.58,h*.62+4,2.5); c.fillStyle=isLit?vert(y,y+h*.6,D.accent,darken(D.accent,.2)):vert(y,y+h*.6,'#1b1c1f','#33363a'); c.fill(); } }
  rect(x,y,w,5,vert(y,y+5,'rgba(0,0,0,.55)','rgba(0,0,0,0)')); }); }
