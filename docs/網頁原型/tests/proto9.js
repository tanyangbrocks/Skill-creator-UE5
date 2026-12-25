const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1600,height:950}});const e=[];p.on('pageerror',x=>e.push(x.message));p.on('console',m=>{if(m.type()==='error')e.push(m.text())});
await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html');await p.waitForTimeout(300);
console.log('cond',await p.evaluate(()=>C[3].cond),'|',await p.evaluate(()=>C[2].cond));
await p.click('.node[data-id="3"] .xs.b > .xbtn');
console.log('after clear',await p.evaluate(()=>JSON.stringify(C[3].cx)));
await p.click('.node[data-id="3"] .xs.empty .ic.sel');await p.click('#pmenu .mit:has-text("邏輯運算")');
console.log(await p.evaluate(()=>JSON.stringify(C[3].cx)));
await p.click('#tabEng');await p.waitForTimeout(350);await p.click('#chips .ct:nth-child(4)');
const it=p.locator('#plist .pitem',{hasText:'比較'}).first(); const sl=p.locator('.node[data-id="3"] .xs.empty').first();
const a=await it.boundingBox(), t=await sl.boundingBox();
await p.mouse.move(a.x+20,a.y+8);await p.mouse.down();await p.mouse.move(a.x+60,a.y+40,{steps:4});await p.mouse.move(t.x+10,t.y+8,{steps:8});await p.mouse.up();
console.log(await p.evaluate(()=>C[3].cond));
const it2=p.locator('#plist .pitem',{hasText:'實體對象'}).first(); const sl2=p.locator('.node[data-id="3"] .xs.b.empty').first(); const a2=await it2.boundingBox(), t2=await sl2.boundingBox();
await p.mouse.move(a2.x+20,a2.y+8);await p.mouse.down();await p.mouse.move(a2.x+60,a2.y+40,{steps:4});await p.mouse.move(t2.x+10,t2.y+8,{steps:8});await p.mouse.up();
console.log('msgs',await p.$$eval('#msgs > *',x=>x.map(y=>y.textContent)));
console.log('issues',await p.evaluate(()=>validate().map(i=>i.msg)));
console.log(await p.evaluate(()=>JSON.stringify(toDoc().Contents.Contents.find(c=>c.NodeId===3)).slice(0,250)));
await p.screenshot({path:'p17.png'});console.log(e);await b.close()})()
