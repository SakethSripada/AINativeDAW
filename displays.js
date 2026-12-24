'use strict';
const N=(a,b,n,f)=>Array.from({length:n+1},(_,i)=>f(a+(b-a)*i/n,i));
const A={ synth:'#a68cff', bass808:'#ff6a48', drum:'#f0cd4c', sampler:'#ff86a8', instrument:'#dcb27c', eq:'#5fcbe6', compressor:'#b2d957', reverb:'#b4c4ee', delay:'#5f9dff', saturator:'#ff9c3c', arp:'#dd7fe2' };
function gridX(x,y,w,h,list,col='rgba(255,255,255,.05)'){ list.forEach(f=>rect(Math.round(x+w*f),y,1,h,col)); }

// ---- synth: a table of waves as a landscape, then the filter, then the shape of a note
function waveAt(p,ph){ let s=0,n=0; for(let k=1;k<=26;k++){ const a=Math.pow(k,-(2.6-1.75*p))*(k===1?1:(.35+.65*Math.pow(Math.cos(k*(.55+p*1.9)),2))); s+=a*Math.sin(TAU*k*ph+p*2*Math.sin(k)*(k>1?1:0)); n+=a*.62; } return s/Math.max(1,n*.72); }
function terrain(x,y,w,h,a,pos,o={}){
  const n=o.n||26, amp=h*(o.amp||.135), dx=w*(o.dx??.20), fw=w*.80, x0=x+w*.035, y0=y+h*(o.y0||.83), dy=h*(o.dy||.60), sel=Math.round(pos*(n-1));
  for(let i=n-1;i>=0;i--){ const z=i/(n-1), s=1-.20*z, X=x0+dx*z+fw*(1-s)*.0, Y=y0-dy*z, W=fw*s+fw*.10*z;
    const pts=N(0,1,150,ph=>[X+W*ph, Y-waveAt(z,ph)*amp*s]);
    const isSel=i===sel, near=Math.exp(-Math.pow((i-sel)/3.2,2));
    area(pts,y+h+2,vert(y,y+h,'#0d0c12','#17142a')); area(pts,Y+amp*1.1,vert(Y-amp*.9,Y+amp*1.05,al(a,.10+.26*near),al(a,0)));
    if(isSel) o.sel={pts,Y}; else stroke(pts,al(mix(a,'#ffb48a',near*.7),.20+.42*(1-z)*.7+.35*near),1); }
  if(o.sel){ glow(o.sel.pts,'#ffb48a',2.2,1.3); }
}
function filterCurve(x,y,w,h,fc,res,slope){ return N(0,1,140,t=>{ const f=20*Math.pow(1000,t), r=f/fc, m=1/Math.sqrt(Math.pow(1-r*r,2)+Math.pow(r/res,2)); let db=20*Math.log10(Math.pow(m,slope)); return [x+w*t, clamp(y+h*(.40-db/62),y-9,y+h+9)]; }); }
const D_synthWave=(x,y,w,h,o={})=>glass(x,y,w,h,A.synth,()=>{ terrain(x,y,w,h,A.synth,.42,o); },{glow:.20,gy:.95,bg:['#0d0c12','#17142a']});
function adsr(x,y,w,h,a,o={}){ const b=y+h-(o.b||16), t=y+(o.t||16), xs=x+12, p=[[xs,b]]; const X1=xs+w*.10,X2=X1+w*.26,X3=X2+w*.24,X4=X3+w*.24, su=b-(b-t)*.58; N(0,1,16,k=>p.push([xs+(X1-xs)*k,b-(b-t)*Math.pow(k,.6)])); N(0,1,24,k=>p.push([X1+(X2-X1)*k, su+(t-su)*Math.pow(1-k,2.4)])); p.push([X3,su]); N(0,1,24,k=>p.push([X3+(X4-X3)*k, b-(b-su)*Math.pow(1-k,2.4)])); area(p,b,vert(t,b,al(a,.42),al(a,.03))); glow(p,a,1.8); return {X1,X2,X3,X4,t,b,su}; }

// ---- 808: one hit from strike to silence, with the body as heavy as it sounds
function boom(x,y,w,h,a,o={}){
  const T1=o.T||1.8, mid=y+h*.52, amp=h*.40, dec=o.dec||.62, cyc=t=>52*t+ (52*1.9)*.030*(1-Math.exp(-t/.030)), env=t=>Math.min(1,t/.002)*Math.exp(-t/dec)*(t>1.5?Math.max(0,1-(t-1.5)/.3):1);
  const at=q=>T1*Math.pow(q,1.9), W=w-28, X=x+14;
  for(let k=4;k>=1;k--){ const up=N(0,1,400,q=>[X+W*q, mid-amp*(1+k*.055)*env(at(q))]), dn=N(0,1,400,q=>[X+W*(1-q), mid+amp*(1+k*.055)*env(at(1-q))]); poly(up.concat(dn)); c.closePath(); c.fillStyle=al(a,.055); c.fill(); }
  const pts=N(0,1,1500,q=>{ const t=at(q); const s=Math.sin(TAU*cyc(t)); return [X+W*q, mid-amp*env(t)*Math.tanh(1.7*s)/Math.tanh(1.7)]; });
  poly(pts); c.lineTo(X+W,mid); c.lineTo(X,mid); c.closePath(); c.fillStyle=lin(X,0,X+W,0,[0,'#ffd2a6'],[.10,'#ff9a5e'],[.35,a],[1,darken(a,.45)]); c.globalAlpha=.88; c.fill('evenodd'); c.globalAlpha=1;
  stroke(pts,lin(X,0,X+W,0,[0,'#fff0dc'],[.25,lighten(a,.25)],[1,darken(a,.2)]),1.1);
  rect(X,mid,W,1,'rgba(255,255,255,.16)');
  const pit=N(0,1,120,q=>[X+W*q, y+h*.80-h*.68*Math.exp(-at(q)/.035)]); 
  if(o.pitch!==false){ c.setLineDash([]); stroke(pit,'rgba(255,255,255,.75)',1.4); handle(pit[30][0],pit[30][1],T.select,3.6); }
  (o.ticks||[.02,.05,.1,.2,.5,1,1.8]).forEach(t=>{ const q=Math.pow(t/T1,1/1.9), px=X+W*q; rect(px,y+h-18,1,5,'rgba(255,255,255,.22)'); if(q<.97) tag(t<1?Math.round(t*1000)+' ms':t+' s',px+4,y+h-11,T.text3); });
}
// ---- drum: what a hit is made of, as three layers on one time line
function hit(x,y,w,h,a,o={}){
  const b=y+h-22, H=h-44, X=x+16, W=w-32, r=rng(7);
  const noise=N(0,1,Math.floor(W/4),q=>[X+W*q, (.16+.5*r())*Math.exp(-q*4.6)*(o.noise||1)]);
  noise.forEach(([px,v])=>{ const hh=Math.max(1.5,v*H); fillR(px-1.1,b-hh,2.4,hh,1.2,vert(b-H*.6,b,'#d9dde2','#5d646c')); });
  const bod=N(0,1,900,q=>[X+W*q, b-H*.86*Math.exp(-q*2.7)*Math.pow(Math.abs(Math.sin(TAU*(q*9+1.5*(1-Math.exp(-q*22))))),.8)*(q<.01?q*100:1)]);
  area(bod,b,vert(b-H*.9,b,al(a,.95),al(darken(a,.35),.30))); const env=N(0,1,80,q=>[X+W*q,b-H*.86*Math.exp(-q*2.7)]); stroke(env,al(a,.55),1.2);
  const sn=N(0,.09,40,q=>[X+W*q, b-H*Math.exp(-Math.pow(q/.022,1.1))]); area(sn,b,vert(b-H,b,'#ffffff','rgba(255,150,80,.55)'));
  rect(x,b,w,1,'rgba(255,255,255,.12)');
  if(o.labels!==false){ pill('Snap',X+W*.035,y+18,'#ffd9bd'); pill('Body',X+W*.20,b-H*.62,lighten(a,.25)); pill('Noise',X+W*.46,b-H*.30,'#d9dde2'); }
  [0,100,200,300,400].forEach((t,i)=>{ if(i&&i<4) tag(t+' ms',X+W*t/420,b+11,T.text3,'center'); });
}
// ---- sampler
function sampleWave(x,y,w,h,a,o={}){
  const mid=y+h/2+(o.dy||0), H=h*.40, r=rng(42), hits=[[0,1,9],[.115,.42,22],[.25,.86,13],[.36,.38,24],[.5,.95,9],[.61,.40,20],[.66,.5,18],[.75,.88,12],[.87,.46,20],[.93,.36,26]];
  const env=q=>{ let e=0; hits.forEach(([t,v,d])=>{ if(q>=t) e=Math.max(e,v*Math.exp(-(q-t)*d)); }); return e; };
  const n=Math.floor(w*1.0), top=[],bot=[],ti=[],bi=[]; for(let i=0;i<=n;i++){ const q=i/n, e=env(q)*(.72+.28*r()), e2=env(q)*(.66+.34*r()); top.push([x+w*q,mid-H*e-.6]); bot.push([x+w*q,mid+H*e2+.6]); ti.push([x+w*q,mid-H*e*.52]); bi.push([x+w*q,mid+H*e2*.52]); }
  const body=(t,b,f)=>{ poly(t.concat([...b].reverse())); c.closePath(); c.fillStyle=f; c.fill(); };
  const s=o.start??.0, e=o.end??1;
  body(top,bot,'#4a464b');
  c.save(); c.beginPath(); c.rect(x+w*s,y,w*(e-s),h); c.clip(); body(top,bot,vert(mid-H,mid+H,lighten(a,.10),darken(a,.12))); body(ti,bi,al('#ffffff',.26)); c.restore();
  if(o.loop){ const [l0,l1]=o.loop; rect(x+w*l0,y,w*(l1-l0),h,al(a,.10)); fillR(x+w*l0,y,w*(l1-l0),15,0,al(a,.85)); text('Loop',x+w*l0+7,y+7.500,'smallStrong',T.ink); line(x+w*l0+.5,y,x+w*l0+.5,y+h,al(a,.9)); line(x+w*l1-.5,y,x+w*l1-.5,y+h,al(a,.9)); }
  [[s,1],[e,-1]].forEach(([q,d])=>{ const px=x+w*q; rect(px-(d<0?2:0),y,2,h,T.select); c.beginPath(); c.moveTo(px,y+h); c.lineTo(px+d*13,y+h); c.lineTo(px+d*13,y+h-9); c.lineTo(px,y+h-17); c.closePath(); c.fillStyle=T.select; c.fill(); });
  (o.play||[]).forEach(q=>{ rect(x+w*q-14,y,14,h,lin(x+w*q-14,0,x+w*q,0,[0,al('#ffffff',0)],[1,al('#ffffff',.16)])); rect(x+w*q,y,1.4,h,'#ffffff'); });
}
// ---- recorded instrument: the piano seen from above; strings of sounding notes light up
function stage(x,y,w,h,a){ rect(x,y,w,h,vert(y,y+h,'#17120e','#241a12')); rect(x,y,w,h,rad(x+w*.52,y+h*.5,w*.60,[0,'rgba(255,205,140,.26)'],[1,'rgba(255,205,140,0)'])); }
function grand(x,y,s,a,lit){ // s: width of the keyboard; drawn lying, keys at the left
  const L=s*1.42; c.save(); c.translate(x,y);
  const shape=()=>{ c.beginPath(); c.moveTo(0,0); c.lineTo(L*.30,0); c.bezierCurveTo(L*.55,0,L*.56,s*.36,L*.72,s*.47); c.bezierCurveTo(L*.86,s*.55,L,s*.60,L,s*.80); c.bezierCurveTo(L,s*.96,L*.94,s,L*.86,s); c.lineTo(0,s); c.closePath(); };
  c.save(); c.translate(5,8); shape(); c.fillStyle='rgba(0,0,0,.35)'; c.fill(); c.restore();
  shape(); c.fillStyle=lin(0,0,L*.7,s,[0,'#4a4138'],[.45,'#221d19'],[1,'#0f0d0c']); c.fill(); c.strokeStyle='rgba(255,230,190,.28)'; c.lineWidth=1; c.stroke();
  // the open case: a gold plate over the wood of the soundboard
  c.save(); c.translate(L*.155,s*.055); c.scale(.815,.89); shape(); c.restore(); c.fillStyle=lin(0,0,L,s,[0,'#d9a760'],[.5,'#a8743a'],[1,'#6b4322']); c.fill(); c.strokeStyle='rgba(0,0,0,.45)'; c.lineWidth=1.5; c.stroke();
  c.save(); c.translate(L*.155,s*.055); c.scale(.815,.89); shape(); c.restore(); c.clip();
  for(let i=0;i<5;i++) line(L*.17,s*(.06+i*.235),L*(.62+i*.10),s*(.15+i*.235),'rgba(255,226,160,.30)',5);
  const n=46; for(let i=0;i<n;i++){ const q=i/(n-1), yy=s*(.075+.85*q), end=L*(.30+.66*Math.pow(q,.62)), on=lit.includes(i); if(on){ line(L*.17,yy,end,yy+s*.015,'rgba(255,240,200,.28)',6); line(L*.17,yy,end,yy+s*.015,'#fff6dc',1.8); } else line(L*.17,yy,end,yy+s*.015,`rgba(40,22,8,${.42+.2*(q)})`,.6+q*.5); }
  rect(L*.225,s*.03,s*.045,s*.95,lin(L*.225,0,L*.225+s*.045,0,[0,'#26201b'],[1,'#0d0b0a'])); for(let i=0;i<n;i++){ const yy=s*(.075+.85*i/(n-1)); fillR(L*.225+1,yy-s*.007,s*.045-2,s*.012,1,lit.includes(i)?'#fff0c8':'#4d4239'); }
  c.restore(); c.save(); c.translate(x,y); // keyboard
  const kx=L*.022, kw=L*.095, ky=s*.03, kh=s*.94; fillR(kx-3,ky-3,kw+6,kh+6,2,'#0a0908'); const m=28; for(let i=0;i<m;i++){ const on=[8,10,12,15].includes(i); rect(kx,ky+kh*i/m+.4,kw,kh/m-.8,on?lin(kx,0,kx+kw,0,[0,'#ffe2ad'],[1,'#ffd085']):lin(kx,0,kx+kw,0,[0,'#fbf6ea'],[1,'#d5ccb9'])); } for(let i=0;i<m-1;i++) if([0,1,3,4,5].includes(i%7)) fillR(kx+kw*.42,ky+kh*(i+1)/m-kh/m*.29,kw*.58,kh/m*.58,1,'#16130f');
  c.restore();
}
function guitar(x,y,w,h,a,lit){ const ny=y+h*.20, nh=h*.56; rect(x,ny-7,w,nh+14,'rgba(0,0,0,.4)'); rect(x,ny-4,w,nh+8,vert(ny,ny+nh,'#5a3a24','#2e1c11')); const r=rng(5); for(let i=0;i<26;i++){ const yy=ny+nh*r(); line(x,yy,x+w,yy+4*r(),'rgba(0,0,0,.10)',1+r()); }
  for(let i=0;i<13;i++){ const fx=x+w*(1-Math.pow(2,-i/7.2))/(1-Math.pow(2,-12.6/7.2)); rect(fx,ny-4,2.6,nh+8,lin(fx,0,fx+3,0,[0,'#f3e7cf'],[1,'#8f816a'])); const px=x+w*(1-Math.pow(2,-(i+.5)/7.2))/(1-Math.pow(2,-12.6/7.2)); if([2,4,6,8].includes(i)) circ(px,ny+nh/2,4,'#e6dcc6'); }
  for(let i=0;i<6;i++){ const yy=ny+nh*(.07+i*.172), on=lit.includes(i); if(on){ line(x,yy,x+w,yy,'rgba(255,230,180,.22)',8); } line(x,yy+2.500,x+w,yy+2.500,'rgba(0,0,0,.45)',1.4); line(x,yy,x+w,yy,on?'#fff3d6':i<3?'#cfc7b8':'#c79a5e',.8+i*.32); } }

// ---- eq
const EQB=[{n:1,k:'hp',f:42,q:.8,g:0,col:'#ff8f7a'},{n:2,k:'bell',f:92,g:4.5,q:1.1,col:'#ffc35c'},{n:3,k:'bell',f:330,g:-5.2,q:1.3,col:'#b6dd6a'},{n:4,k:'bell',f:2600,g:3.8,q:.9,col:'#5fcbe6'},{n:5,k:'shelf',f:8200,g:5,q:.7,col:'#b79cff'}];
function eqDb(b,f){ const r=f/b.f; if(b.k==='hp') return -10*Math.log10(1+Math.pow(1/r,8)); if(b.k==='shelf') return b.g/(1+Math.pow(1/r,2.6)); const l=Math.log2(r)*b.q*1.5; return b.g*Math.exp(-l*l); }
function eqGraph(x,y,w,h,a,o={}){
  const X=f=>x+w*Math.log10(f/20)/3, m=y+h*(o.mid||.47), S=h*(o.s||.030), Y=d=>m-d*S, fr=n=>N(0,1,n,t=>20*Math.pow(1000,t));
  const zones=[['Sub',20,60],['Bass',60,200],['Low mids',200,600],['Mids',600,2000],['Presence',2000,6000],['Air',6000,20000]];
  zones.forEach(([s,f0,f1],i)=>{ if(i%2) rect(X(f0),y,X(f1)-X(f0),h,'rgba(255,255,255,.018)'); if(o.zones!==false) text(s,(X(f0)+X(f1))/2,y+14,o.small?'tiny':'small',T.text3,'center'); });
  [50,100,200,500,1000,2000,5000,10000].forEach(f=>{ rect(Math.round(X(f)),y,1,h,'rgba(255,255,255,.045)'); if(!o.small||[100,1000,10000].includes(f)) tag(f<1000?''+f:f/1000+'k',X(f)+4,y+h-10,T.text3); });
  [-12,-6,6,12].forEach(d=>{ rect(x,Math.round(Y(d)),w,1,'rgba(255,255,255,.035)'); if(!o.small) tag((d>0?'+':'−')+Math.abs(d),x+w-8,Y(d)-7,T.text3,'right'); }); rect(x,Math.round(m),w,1,'rgba(255,255,255,.13)');
  const r=rng(11), nz=N(0,1,70,()=>r()), sp=k=>N(0,1,220,t=>{ const f=20*Math.pow(1000,t), i=t*69, j=Math.floor(i), u0=i-j, u=u0*u0*(3-2*u0), z=(nz[j]*(1-u)+nz[Math.min(70,j+1)]*u); let v=.78-.42*Math.pow(t,1.5)+.13*Math.exp(-Math.pow((t-.25)/.07,2))+.10*Math.sin(t*46)*(1-t)+.13*(z-.5)-(t<.1?(.1-t)*5:0)-(t>.9?(t-.9)*3:0); if(k) v+=EQB.reduce((s,b)=>s+eqDb(b,f),0)*.011; return [x+w*t,y+h-h*.74*clamp(v)]; });
  const pre=sp(0), post=sp(1); area(post,y+h,vert(y+h*.3,y+h,al(a,.30),al(a,.05))); stroke(pre,'rgba(255,255,255,.16)',1); stroke(post,al(a,.55),1.1);
  EQB.forEach(b=>{ const p=fr(160).map(f=>[X(f),clamp(Y(eqDb(b,f)),y-9,y+h+9)]); area(p,m,al(b.col,b.n===o.sel?.34:.15)); if(b.n===o.sel) stroke(p.filter(q=>Math.abs(q[1]-m)>.8),al(b.col,.8),1.1); });
  const tot=fr(260).map(f=>[X(f),clamp(Y(EQB.reduce((s,b)=>s+eqDb(b,f),0)),y-9,y+h+9)]); stroke(tot,'rgba(255,255,255,.12)',7); stroke(tot,'#ffffff',2.1);
  EQB.forEach(b=>{ const py=Y(b.k==='hp'?-1.6:b.k==='shelf'?b.g*.5:EQB.reduce((s,q)=>s+eqDb(q,b.f),0)), px=X(b.f), R=o.small?6.500:9; if(b.n===o.sel){ circ(px,py,R+9,al(b.col,.22)); ring(px,py,R+4,1.4,T.select); } circ(px,py,R+1.3,T.deep); circ(px,py,R,vert(py-R,py+R,lighten(b.col,.15),darken(b.col,.10))); text(''+b.n,px,py+.3,o.small?'tiny':'smallStrong',T.ink,'center'); });
  return {X,Y};
}
// ---- compressor
function squash(x,y,w,h,a,o={}){
  const r=rng(9), b=y+h-(o.b??18), H=h-(o.b??18)-26, n=Math.floor(w/2), thr=.52, inn=[],gr=[]; let g=0;
  for(let i=0;i<=n;i++){ const q=i/n*4.0, ph=q%1, ph2=(q*2)%1, e=Math.max(Math.exp(-ph*6.500),.62*Math.exp(-((q+.5)%1)*8),.34*Math.exp(-ph2*7))*(.93+.07*r()); inn.push(e); const want=e>thr?(e-thr)*.75:0; g+= (want-g)*(want>g?.45:.066); gr.push(g); }
  const px=i=>x+w*i/n; const top=inn.map((e,i)=>[px(i),b-H*e]); area(top,b,vert(b-H,b,'rgba(225,230,235,.40)','rgba(225,230,235,.10)'));
  const out=inn.map((e,i)=>[px(i),b-H*Math.max(0,e-gr[i])]); area(out,b,vert(b-H,b,lighten(a,.05),darken(a,.45))); stroke(out,lighten(a,.35),1.2);
  const gl=gr.map((v,i)=>[px(i),y+v*H*1.5]); poly(gl); c.lineTo(x+w,y); c.lineTo(x,y); c.closePath(); c.fillStyle=vert(y,y+H*.5,'rgba(255,166,92,.18)','rgba(255,150,80,.62)'); c.fill(); stroke(gl,'#ffb27a',1.6);
  const ty=b-H*thr; c.setLineDash([5,4]); line(x,ty,x+w,ty,T.select,1.2); c.setLineDash([]); if(o.lab!==false) pill('Threshold −24 dB',x+w-8,ty-13,T.select,'right');
  rect(x,b,w,1,'rgba(255,255,255,.12)');
}
function grDial(cx,cy,R,a,v,o={}){ // v: reduction in dB, 0 to 20, not linear: 1 dB is easy to see
  const pos=d=>Math.pow(d/20,.62), A0=PI*1.0+.18, A1=TAU-.18, at=d=>A1-(A1-A0)*pos(d);
  c.lineCap='butt'; c.beginPath(); c.arc(cx,cy,R,A0,A1); c.strokeStyle='rgba(255,255,255,.07)'; c.lineWidth=R*.15; c.stroke();
  c.beginPath(); c.arc(cx,cy,R,at(v),A1); c.strokeStyle=lin(cx-R,0,cx+R,0,[0,'#ff7a45'],[.45,'#ffb27a'],[1,a]); c.stroke();
  [0,1,2,3,5,7,10,15,20].forEach(d=>{ const t=at(d),C=Math.cos(t),S=Math.sin(t); line(cx+C*R*1.13,cy+S*R*1.13,cx+C*R*1.20,cy+S*R*1.20,'rgba(255,255,255,.45)',1); if([0,3,7,20].includes(d)||(!o.small&&d===10)) text(''+d,cx+C*R*1.36,cy+S*R*1.36,'small',T.text2,'center'); });
  const t=at(v),C=Math.cos(t),S=Math.sin(t); c.beginPath(); c.moveTo(cx+S*3,cy-C*3); c.lineTo(cx+C*R*1.05,cy+S*R*1.05); c.lineTo(cx-S*3,cy+C*3); c.closePath(); c.fillStyle=T.select; c.fill(); circ(cx,cy,6.500,vert(cy-6,cy+6,'#6a7076','#2b2e31'));
}
// ---- reverb: a space seen from where you stand. Further away is later.
function space(x,y,w,h,a,o={}){
  const vx=x+w*(o.vx??.5), vy=y+h*.50, n=o.n||15, warm='#ffd9b0'; rect(x,y,w,h,vert(y,y+h,'#0c0e16','#161a2a'));
  rect(x,y,w,h,rad(vx,vy,w*.42,[0,al(warm,.34)],[.18,al('#c9b8d6',.22)],[.55,al(a,.10)],[1,al(a,0)]));
  const W=w*.60, H=h*.70, sc=k=>1/(1+k*.30), y1=vy+H*.62, arch=(s)=>{ const l=vx-W*s,rr0=vx+W*s,b=vy+H*.62*s,t=vy-H*.80*s; c.beginPath(); c.moveTo(l,b); c.lineTo(l,vy-H*.10*s); c.bezierCurveTo(l,t*1+(vy-t)*.10,vx-W*s*.55,t,vx,t); c.bezierCurveTo(vx+W*s*.55,t,rr0,t+(vy-t)*.10,rr0,vy-H*.10*s); c.lineTo(rr0,b); c.closePath(); };
  const s1=sc(n-1); // floor
  c.beginPath(); c.moveTo(vx-W,vy+H*.62); c.lineTo(vx-W*s1,vy+H*.62*s1); c.lineTo(vx+W*s1,vy+H*.62*s1); c.lineTo(vx+W,vy+H*.62); c.closePath(); c.fillStyle=vert(vy,vy+H*.62,al(warm,.20),al(a,.05)); c.fill();
  for(let i=-3;i<=3;i++){ const q=i/3; line(vx+W*s1*q,vy+H*.62*s1,vx+W*q,vy+H*.62,al(a,.10)); }
  for(let k=n-1;k>=0;k--){ const s=sc(k), e=Math.exp(-k*(o.decay||.16)); arch(s); c.strokeStyle=al(mix(a,'#ffffff',.15),.05+.13*e); c.lineWidth=Math.max(1,11*s*e); c.stroke(); arch(s); c.strokeStyle=al(mix(a,'#ffffff',.35),.18+.72*e*(k?1:.8)); c.lineWidth=Math.max(.7,2.2*s); c.stroke(); }
  const r=rng(3); for(let i=0;i<(o.dots||26);i++){ const k=.4+r()*5.500, s=sc(k), sx=r()<.5?-1:1, yy=vy+H*s*(-.35+.8*r()); circ(vx+sx*W*s*.985,yy,2.6*s+.7,al('#ffffff',.75*Math.exp(-k*.22))); }
  rect(x,y,w*.32,Math.min(h,w*.32),rad(x,y,w*.32,[0,'rgba(10,12,20,.92)'],[.5,'rgba(10,12,20,.75)'],[1,'rgba(10,12,20,0)']));
  if(o.labels!==false) [['0.25 s',1.2],['0.5 s',2.8],['1 s',6],['2 s',12]].forEach(([t,k])=>{ const s=sc(k); if(s*W>40||k===12) pill(t,vx+W*s,vy+H*.62*s+2,k<7?T.text2:T.text3,'center'); });
}
// ---- delay: the sound hops from side to side in time with the bar
function hops(x,y,w,h,a,o={}){
  const mid=y+h/2, X=x+(o.l??66), W=w-(o.l??66)-20, off=h*.25, n=o.n||9, beats=o.beats||8;
  for(let i=0;i<=beats*2;i++) rect(Math.round(X+W*i/(beats*2)),y+18,1,h-36,`rgba(255,255,255,${i%2?.03:i%8?.06:.13})`);
  rect(X-8,mid,W+16,1,'rgba(255,255,255,.12)'); if(o.lab!==false){ text('Left',x+14,mid-off,'small',T.text2); text('Right',x+14,mid+off,'small',T.text2); for(let i=0;i<beats;i++) tag((1+Math.floor(i/4))+'.'+(i%4+1),X+W*i/beats+4,y+h-9,T.text3); }
  const R0=h*(o.r||.115), step=1.5/beats, P=i=>[X+W*i*step/1.0*.5*2*.5, i===0?mid:mid+(i%2?-off:off), i?R0*1.12*Math.pow(.82,i-1):R0*.80];
  const pts=[]; for(let i=0;i<n;i++){ const p=P(i); if(p[0]<X+W+2) pts.push(p); }
  pts.forEach((p,i)=>{ const q=pts[i+1]; if(!q) return; c.beginPath(); c.moveTo(p[0],p[1]); c.bezierCurveTo(p[0]+(q[0]-p[0])*.48,p[1],q[0]-(q[0]-p[0])*.48,q[1],q[0],q[1]); c.strokeStyle=al(mix('#ffffff',a,i/6>1?1:i/6),.50*Math.pow(.84,i)); c.lineWidth=1.6; c.stroke(); });
  pts.forEach((p,i)=>{ const t=clamp(i/7), col=i?mix(a,'#5a4fb8',t):'#ffffff', al0=Math.pow(.93,i); circ(p[0],p[1],p[2]*2.3,rad(p[0],p[1],p[2]*2.3,[0,al(col,.42*al0)],[1,al(col,0)])); circ(p[0],p[1],p[2],i?rad(p[0]-p[2]*.3,p[1]-p[2]*.35,p[2]*1.35,[0,al(lighten(col,.45),al0)],[1,al(col,al0)]):vert(p[1]-p[2],p[1]+p[2],'#ffffff','#cfd8ea')); });
}
// ---- saturator
const tube=v=>{ const g=2.9, b=.18; return (Math.tanh(g*v+b)-Math.tanh(b))/1.20; };
function burn(x,y,w,h,a,o={}){
  const mid=y+h*.5,H=h*.40; [-1,1].forEach(s=>{ rect(x,mid-s*H*.93-.5,w,1,'rgba(255,190,120,.30)'); rect(x,s>0?y:mid+H*.93,w,s>0?mid-H*.93-y:y+h-mid-H*.93,lin(0,s>0?mid-H*.93:mid+H*.93,0,s>0?y:y+h,[0,'rgba(255,70,30,.30)'],[1,'rgba(255,70,30,.02)'])); }); rect(x,mid,w,1,'rgba(255,255,255,.10)');
  const f=q=>(.98*Math.sin(TAU*q*2.6)+.30*Math.sin(TAU*q*7.8+.7))*(.35+.65*Math.pow(Math.sin(PI*clamp(q*.98+.01)),.7));
  const i=N(0,1,320,q=>[x+w*q,mid-H*.78*f(q)*.72]), u=N(0,1,420,q=>[x+w*q,mid-H*tube(f(q)*.95)*.95]); const g=(s)=>lin(0,mid-H,0,mid+H,[0,'#fff1c9'],[.14,'#ffb347'],[.5,s],[.86,'#ffb347'],[1,'#fff1c9']);
  poly(u); c.lineTo(x+w,mid); c.lineTo(x,mid); c.closePath(); c.fillStyle=lin(0,mid-H,0,mid+H,[0,'rgba(255,170,60,.55)'],[.5,'rgba(255,90,30,.05)'],[1,'rgba(255,170,60,.55)']); c.fill();
  stroke(i,'rgba(255,255,255,.38)',1.3); stroke(u,'rgba(255,120,40,.16)',9); stroke(u,g('#ff7a2e'),2.4);
}
function curveBox(x,y,w,h,a,f,o={}){ const p=N(-1,1,90,v=>[x+w*(v+1)/2,y+h/2-h*.44*f(v)]); if(o.grid!==false){ line(x,y+h/2,x+w,y+h/2,'rgba(255,255,255,.10)'); line(x+w/2,y,x+w/2,y+h,'rgba(255,255,255,.10)'); line(x,y+h*.94,x+w,y+h*.06,'rgba(255,255,255,.12)'); } if(o.glow!==false) glow(p,a,2); else stroke(p,o.col||a,o.w||1.8); }
const CURVES={ Tanh:v=>Math.tanh(2.4*v), Soft:v=>v/(.35+Math.abs(v))*1.35, Arctan:v=>Math.atan(3.5*v)/1.3, Tube:v=>tube(v)*1.05, Diode:v=>v>0?1-Math.exp(-3.4*v):Math.max(-.45,v*.6), Clip:v=>clamp(1.9*v,-1,1), Fold:v=>Math.sin(PI*1.35*v), Tape:v=>Math.tanh(1.6*v)*.92+.10*Math.sin(3*v) };
// ---- arpeggiator
const ARP=[[0,.9,.8],[1,.6,.8],[2,.7,.8],[3,1,1.7],null,[2,.5,.5],[1,.6,.8],[4,.85,.8],[0,.95,.8],[2,.6,.8,2],[3,.7,.8],[5,1,1.8],null,[4,.6,.8],[2,.7,.8],[1,.5,.8]];
function steps(x,y,w,h,a,o={}){
  const L=o.l??40, X=x+L, W=w-L-10, rows=6, bh=o.bars??46, gy=y+12, gh=h-bh-26, rh=gh/rows, sw=W/16, names=['C4','E♭4','G4','C5','E♭5','G5'], now=o.now??7;
  rect(X+sw*now,gy,sw,h-24,al(a,.13));
  for(let r=0;r<rows;r++){ const yy=gy+gh-rh*(r+1); if(L) text(names[r],x+L-8,yy+rh/2,'small',r===4?lighten(a,.2):T.text3,'right'); for(let i=0;i<16;i++) fillR(X+i*sw+1.5,yy+1.5,sw-3,rh-3,3,Math.floor(i/4)%2?'rgba(255,255,255,.028)':'rgba(255,255,255,.055)'); }
  ARP.forEach((s,i)=>{ if(!s){ if(bh) text('Tie',X+(i+.5)*sw,y+h-12-bh/2,'tiny',T.off,'center'); return; } const [r,v,g,rep]=s, yy=gy+gh-rh*(r+1), on=i===now, col=mix(darken(a,.38),lighten(a,.10),v), n=rep||1; for(let k=0;k<n;k++){ const nx=X+i*sw+1.5+k*sw/n, nw=Math.max(4,(sw*g/n)-3); if(on) fillR(nx-3,yy-1.5,nw+6,rh+3,6,al(a,.28)); fillR(nx,yy+1.5,nw,rh-3,3.500,on?vert(yy,yy+rh,'#ffffff',lighten(a,.45)):vert(yy,yy+rh,lighten(col,.14),col)); }
    if(bh){ const H=bh-6, by=y+h-10; fillR(X+i*sw+3,by-H,sw-6,H,3,'rgba(255,255,255,.04)'); fillR(X+i*sw+3,by-H*v,sw-6,H*v,3,on?lighten(a,.4):vert(by-H,by,al(a,.95),al(a,.45))); } });
  if(bh&&L) text('Velocity',x+L-8,y+h-10-(bh-6)/2,'small',T.text3,'right');
}
