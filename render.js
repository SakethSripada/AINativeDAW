const {chromium}=require('/opt/node22/lib/node_modules/playwright'); const fs=require('fs'), path=require('path');
(async()=>{ const only=process.argv[2]?process.argv[2].split(','):null, pages=process.argv[3]?process.argv[3].split(','):['simple','full','rack'];
 const b=await chromium.launch(), p=await b.newPage(); p.on('pageerror',e=>console.log('ERR',e.message)); await p.goto('file://'+path.join(__dirname,'index.html')); await p.evaluate(()=>Promise.all([400,500,600].map(w=>document.fonts.load(w+' 12px Plex','A')))); 
 const out=path.join(__dirname,'..','faces'); fs.mkdirSync(out,{recursive:true}); const ids=only||await p.evaluate(()=>Object.keys(DV));
 for(const id of ids) for(const pg of pages){ try{ const d=await p.evaluate(([i,g])=>{ const v=document.getElementById('v'); draw(v,i,g); return v.toDataURL('image/png'); },[id,pg]); fs.writeFileSync(path.join(out,`${id}-${pg}.png`),Buffer.from(d.split(',')[1],'base64')); }catch(e){ console.log(id,pg,e.message.split('\n')[0]); } }
 await b.close(); })();
