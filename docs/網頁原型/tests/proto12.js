// D13：設定變數／設定實體屬性有名稱與數值運算式欄位；存取、驗證、往返序列化
const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage({viewport:{width:1600,height:950}});const errs=[];p.on('pageerror',x=>errs.push(x.message));
await p.goto('file:///home/user/skill-creator-ue5/docs/網頁原型/index.html');await p.waitForTimeout(300);
await p.click('#tabEng');await p.waitForTimeout(300);
const r=await p.evaluate(()=>{
  const nid=G.nodes.find(n=>n.structure==='Execute').id;
  const acts=C[nid].actions;
  acts.push({id:'flow_setvar',opt:null,p:'',mods:[]});
  acts.push({id:'flow_setprop',opt:'hp',p:'',mods:[]});
  commit();
  const out={};
  out.msgs0=validate().filter(i=>i.msg.includes('設定')).map(i=>i.msg);
  out.rows=document.querySelectorAll('.node[data-id="'+nid+'"] .eng.fl').length;
  // 填值
  acts[acts.length-2].p='x1'; acts[acts.length-2].val={k:'const',v:3,value:3};
  acts[acts.length-1].ent={k:'selfent'}; acts[acts.length-1].val={k:'const',v:5,value:5};
  commit();
  out.msgs1=validate().filter(i=>i.msg.includes('設定')).map(i=>i.msg);
  const doc=toDoc(); const j=JSON.stringify(doc);
  out.hasFields=j.includes('ValueExprJson')&&j.includes('EntityExprJson');
  const g2=JSON.parse(j); fromDoc(g2);
  const a2=C[nid].actions.filter(a=>a.id==='flow_setvar'||a.id==='flow_setprop');
  out.roundTrip=a2.length===2&&a2[0].p==='x1'&&a2[0].val&&a2[1].ent&&a2[1].ent.k==='selfent'&&a2[1].val&&a2[1].opt==='hp';
  return out;});
console.log(JSON.stringify(r));
const ok = r.msgs0.length>=3 && r.msgs1.length===0 && r.hasFields && r.roundTrip && r.rows>=2 && errs.length===0;
console.log('errors',errs); console.log(ok?'PASS':'FAIL'); await b.close(); process.exit(ok?0:1)})()
