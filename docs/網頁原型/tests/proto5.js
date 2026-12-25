const {chromium}=require('playwright');
(async()=>{
 const b=await chromium.launch(); const p=await b.newPage({viewport:{width:1600,height:950}});
 const errs=[]; p.on('pageerror',e=>errs.push(e.message)); p.on('console',m=>{if(m.type()==='error')errs.push(m.text())});
 await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html'); await p.waitForTimeout(300);
 console.log('removed btns',await p.$$eval('#delNode,#delChain,#split,#clear',e=>e.length));
 // 長按清空
 const tb=await p.$eval('#trash',e=>{const r=e.getBoundingClientRect();return [r.left+30,r.top+30]});
 await p.mouse.move(...tb); await p.mouse.down(); await p.waitForTimeout(1000); await p.mouse.up();
 console.log('dialog',(await p.textContent('.modal')).slice(0,30)); await p.click('.modal button:last-child');
 console.log('nodes after clear',(await p.$$('.node')).length);
 const drag=async(sel,to,steps=8,mid)=>{ const r=await p.$eval(sel,e=>{const r=e.getBoundingClientRect();return [r.left+r.width/2,r.top+r.height/2]}); await p.mouse.move(...r); await p.mouse.down(); await p.mouse.move(r[0]+10,r[1]+10); if(mid){await mid();} await p.mouse.move(to[0],to[1],{steps}); return r; };
 // 能量拖到 (500,250)；游標移動中節點跟著游標
 await drag('#plist .pitem:nth-child(1)',[500,250]); console.log('mid nodes',(await p.$$('.node.dragging')).length); await p.mouse.up();
 // 執行：拖到能量右側很遠（只有一個右孔？能量有 Gate 一個右孔）→ 應吸（Require 才能接 Gate，所以用 Require）
 await drag('#plist .pitem:nth-child(8)',[780,230]); console.log('ghost',(await p.$$('.ghost')).length); await p.mouse.up();
 console.log('gate linked',await p.evaluate(()=>JSON.stringify(G.nodes.map(n=>[n.id,n.ports]))));
 // 執行拖到能量下方遠處（主孔）
 await drag('#plist .pitem:nth-child(6)',[520,640]); console.log('ghost2',(await p.$$('.ghost')).length); await p.mouse.up();
 console.log('main linked',await p.evaluate(()=>JSON.stringify(G.nodes.map(n=>[n.id,n.ports]))));
 // 拖整串：拖能量到別處
 const before=await p.evaluate(()=>G.nodes.map(n=>[n.x,n.y]));
 await drag('.node.k-Energy .hd',[400,200]); await p.mouse.up();
 console.log('moved',JSON.stringify(before),JSON.stringify(await p.evaluate(()=>G.nodes.map(n=>[n.x,n.y]))));
 // 刻印拖曳
 await p.click('#tabEng');await p.waitForTimeout(350); await drag('#plist .pitem:nth-child(1)',await p.$eval('.node.k-Structure:not(.k-Require) .hd',e=>{const r=e.getBoundingClientRect();return [r.left+50,r.top+10]})); await p.mouse.up();
 console.log('acts',await p.$$eval('.node.k-Structure .eng.act .nm',e=>e.map(x=>x.textContent)));
 // 拖到垃圾桶
 await drag('.node.k-Energy .hd',tb); await p.mouse.up(); console.log('after trash',(await p.$$('.node')).length);
 await p.screenshot({path:'p5.png'});
 console.log('errors',JSON.stringify(errs)); await b.close();
})();
