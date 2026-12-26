const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1600,height:950}});const e=[];p.on('pageerror',x=>e.push(x.message));p.on('console',m=>{if(m.type()==='error')e.push(m.text())});
await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html');await p.waitForTimeout(300);
console.log('selects', await p.$$eval('.node select.add',x=>x.length));
await p.click('#tabEng');await p.waitForTimeout(350);
async function drag(label,tabIdx,node,rowSel,frac,commitIt){ await p.click('#chips .ct:nth-child('+tabIdx+')'); const it=p.locator('#plist .pitem',{hasText:label}).first(); const a=await it.boundingBox(); const row=p.locator(node+' '+rowSel).first(); const r=await row.boundingBox();
 await p.mouse.move(a.x+20,a.y+8);await p.mouse.down();await p.mouse.move(a.x+80,a.y+40,{steps:4});await p.mouse.move(r.x+60,r.y+r.height*frac,{steps:8});
 const ln=await p.evaluate(()=>{const l=document.getElementById('gapline');return l&&l.style.display==='block'?Math.round(+l.style.top.replace('px','')):null}); console.log(label,'gapline top',ln,'row top',Math.round(r.y));
 if(commitIt) await p.mouse.up(); else {await p.mouse.up();} }
// 流程「等待」拖到執行#4 第一列上緣 → 插在最前面
await drag('等待',2,'.node[data-id="4"]','[data-fi="0"]',0.1,true);
console.log(await p.evaluate(()=>JSON.stringify(C[4].actions.map(a=>[a.id,a.mods.map(m=>m.id)]))), await p.evaluate(()=>JSON.stringify(C[4].mods)));
// 修飾「傷害增幅」→ 拖到最後一列下緣
await p.click('#chips .ct:nth-child(3)'); await p.locator('#plist .acc').nth(0).click();
const rows=await p.$$('.node[data-id="4"] [data-fi]'); const lastN=rows.length;
await drag('穿透',3,'.node[data-id="4"]','[data-fi="'+(lastN-1)+'"]',0.95,true);
console.log(await p.evaluate(()=>JSON.stringify(C[4].actions.map(a=>[a.id,a.mods.map(m=>m.id)]))), await p.evaluate(()=>JSON.stringify(C[4].mods)));
// 動作拖到非執行節點（如果#3）→ 提示
await p.click('#chips .ct:nth-child(1)'); const it=p.locator('#plist .pitem').first(); const a=await it.boundingBox(); const t=await p.locator('.node[data-id="3"]').boundingBox();
await p.mouse.move(a.x+20,a.y+8);await p.mouse.down();await p.mouse.move(a.x+80,a.y+40,{steps:4});await p.mouse.move(t.x+60,t.y+40,{steps:8});await p.mouse.up();
console.log('msgs',await p.$$eval('#msgs > *',x=>x.map(y=>y.textContent)));
// 能量圖騰全域刻印
await p.click('#chips .ct:nth-child(3)'); const it2=p.locator('#plist .pitem',{hasText:'穿透'}).first(); const a2=await it2.boundingBox(); const t2=await p.locator('.node[data-id="1"]').boundingBox();
await p.mouse.move(a2.x+20,a2.y+8);await p.mouse.down();await p.mouse.move(a2.x+80,a2.y+40,{steps:4});await p.mouse.move(t2.x+60,t2.y+90,{steps:8});await p.mouse.up();
console.log('global',await p.evaluate(()=>JSON.stringify(C[1].mods.map(m=>m.id))));
// 點擊加到選取節點
await p.click('.node[data-id="4"] .nd-title, .node[data-id="4"] header, .node[data-id="4"]',{position:{x:100,y:12}});
await p.click('#chips .ct:nth-child(2)'); await p.click('#plist .pitem:nth-child(3)');
console.log('click-add',await p.evaluate(()=>JSON.stringify(C[4].actions.map(a=>a.id))));
await p.screenshot({path:'p19.png'});console.log(e);await b.close()})()
