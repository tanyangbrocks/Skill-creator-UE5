const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1600,height:950}});const e=[];p.on('pageerror',x=>e.push(x.message));p.on('console',m=>{if(m.type()==='error')e.push(m.text())});
await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html');await p.waitForTimeout(300);
await p.evaluate(()=>{content(4).actions.push({id:'act_teleport',opt:null,mods:[]});commit();});await p.waitForTimeout(200);
await p.click('.node[data-id="4"] .xs.v.empty .ic.sel');await p.click('#pmenu .mit:has-text("座標")');
await p.evaluate(()=>{const a=content(4).actions.find(z=>z.id==='act_teleport');a.dest.x={k:'attr',e:{k:'selfent'},name:'血量'};commit();});
console.log(await p.evaluate(()=>JSON.stringify(C[4].actions.map(a=>[a.id,a.dest]))));
await p.click('#tabEng');await p.waitForTimeout(350);await p.click('#chips .ct:nth-child(4)');
console.log('items',(await p.$$('#plist .pitem')).length);
console.log(await p.evaluate(()=>validate().map(i=>i.msg)));
await p.screenshot({path:'p18.png'});
console.log(await p.evaluate(()=>JSON.stringify(toDoc().Contents.Contents.find(c=>c.NodeId===4).Actions.slice(-1)[0].DestExprJson)));console.log(e);await b.close()})()
