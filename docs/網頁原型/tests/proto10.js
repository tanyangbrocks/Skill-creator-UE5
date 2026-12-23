const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1600,height:950}});const e=[];p.on('pageerror',x=>e.push(x.message));p.on('console',m=>{if(m.type()==='error')e.push(m.text())});
await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html');await p.waitForTimeout(300);
const s=await p.$('.node[data-id="4"] select.add');await s.selectOption('a:act_teleport');
await p.selectOption('.node[data-id="4"] .xs.v.empty select.xsel','coord');
await p.selectOption('.node[data-id="4"] .xs.v .xs.n.empty select.xsel >> nth=0','pattr');
console.log(await p.evaluate(()=>JSON.stringify(C[4].actions.map(a=>[a.id,a.dest]))));
await p.click('#tabEng');await p.click('#chips .ct:nth-child(4)');
console.log('items',(await p.$$('#plist .pitem')).length);
console.log(await p.evaluate(()=>validate().map(i=>i.msg)));
await p.screenshot({path:'p18.png'});
console.log(await p.evaluate(()=>JSON.stringify(toDoc().Contents.Contents.find(c=>c.NodeId===4).Actions.slice(-1)[0].DestExprJson)));console.log(e);await b.close()})()
