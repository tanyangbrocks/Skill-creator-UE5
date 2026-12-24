# spec-P5：index.html 第 1101–1350 行規格摘要

格式：行號｜函式或常數｜行為或值｜意義或用途

## 節點渲染尾段（render 內，接孔與發光）
1101｜render 內 forEach（細節接孔）｜r.innerHTML='<span data-tip="'+portLabel(p)+'">'+sym+'</span><i class="dot'+(used?' used':'')+'"></i>'｜接孔列由符號 span（tooltip 為 portLabel(p)）與圓點 i.dot 組成，已連線時加 class used
1102｜同上｜di=portsOf(n).filter(q=>!isMain(n,q)).indexOf(p)｜細節接孔的順序索引（排除主流程孔）
1102｜同上｜r.style.top=(46+di*38)+'px'｜接孔列的 top = 46 + 索引×38 px
1102｜同上｜d.style.minHeight=Math.max(parseInt(d.style.minHeight||0),46+(di+1)*38+8)+'px'｜節點最小高度撐到 46+(di+1)*38+8，取既有值與此值的較大者
1103｜同上｜dt=r.querySelector('.dot'); dt.dataset.tip=used?'按一下斷開':'按住拖到要連的節點'｜圓點提示字：已連＝「按一下斷開」，未連＝「按住拖到要連的節點」
1104｜同上｜dt.addEventListener('mousedown',e=>portDown(e,n,p)); d.appendChild(r)｜圓點 mousedown 進 portDown；接孔列加入節點
1107｜render 內 chainGlow｜if(chainGlow[n.id]){ cs=chainGlow[n.id]; d.style.setProperty('--mc',cs[0]); d.classList.add('mglow'); d.dataset.mcs=cs.join('|')｜節點屬於發光鏈時：CSS 變數 --mc＝色陣列第 0 色，加 class mglow，dataset.mcs＝各色以「|」連接
1108｜同上｜gl=document.createElement('i'); gl.className='gl'; gl.style.setProperty('--gc',cs[0]); d.insertBefore(gl,d.firstChild)｜建立 i.gl 光暈元素，CSS 變數 --gc＝cs[0]，插在節點最前面
1109｜render 內｜d.addEventListener('mousedown',e=>nodeDown(e,n))｜節點 mousedown 進 nodeDown（選取與拖曳）
1110｜render 內｜view.appendChild(d)｜節點加入 view
1112｜render 尾｜if(fxNode){ pendingFx=null; spawnRing(fxNode); }｜有待播特效節點時清除 pendingFx 並呼叫 spawnRing
1113｜render 尾｜renderFloats()｜繪製懸空刻印
1115｜nodeEl｜id=>view.querySelector('.node[data-id="'+id+'"]')｜依 id 取節點 DOM
1116｜portDown(e,n,p)｜e.stopPropagation(); e.preventDefault(); 若 n.ports[p]!=null：delete n.ports[p]; commit(); toast('已斷線'); return；否則 startLink(n.id,p)｜按圓點：已連則斷線並提示「已斷線」，未連則開始拖線

## 排版
1118｜常數｜HG=88, VG=40, PAD=30, PORTX=34｜HG：父到右側子的水平間距；VG：垂直間距；PAD：（此段未使用）；PORTX：連線從接孔外緣出發的 x 偏移。註解：MAINX＝往下主流程接點距圖騰左緣（MAINX 定義不在本段）
1119｜computeLayout｜seen=new Set()｜已放置節點集合，避免重複
1121｜computeLayout.dims｜{w:e?e.offsetWidth:NW,h:e?e.offsetHeight:100}｜節點尺寸；DOM 不存在時寬＝NW、高＝100
1122｜computeLayout.rowCenter｜找 .prow[data-port="p"]，有則 r.offsetTop+r.offsetHeight/2，否則 30｜接孔列垂直中心，預設 30
1123–1134｜computeLayout.place(n,x,y)｜seen.add; n.x=x; n.y=y；right=x+d.w, bottom=y+d.h, cursor=y；cx=x+d.w+HG｜設定座標；初始右緣、下緣、游標；子節點的 x＝父右緣+HG
1126–1130｜place 內細節分支｜對每個非主流程接孔 p：c=n.ports[p] 對應節點，無或已 seen 則跳過；cy=Math.max(y+rowCenter(n,p)-18, cursor)；r=place(c,cx,cy)；cursor=r.bottom+VG*0.6；right=Math.max(right,r.right)；bottom=Math.max(bottom,r.bottom)｜細節子節點往右排，y 對齊接孔中心減 18 且不低於游標；游標下移 VG×0.6
1131｜place 內｜mp=主流程接孔；m=其連接節點｜取主流程子節點
1132｜place 內｜if(m&&!seen.has(m.id)){ r=place(m,x,bottom+VG); right=Math.max(right,r.right); bottom=r.bottom; }｜主流程子節點放在同 x、y＝bottom+VG（整個細節分支下緣之下）
1133｜place｜return {right,bottom}｜回傳佔用範圍
1135｜computeLayout 尾｜G.nodes.filter(n=>!parentOf(n.id)).forEach(r=>{ if(!seen.has(r.id)) place(r,r.x||0,r.y||0); })｜根節點（無父）以自身 x、y（無則 0）為起點排版
1137｜applyLayout｜computeLayout(); 每個節點 e.style.left=n.x+'px'; e.style.top=n.y+'px'; drawLinks()｜套用座標到 DOM 並重畫連線

## 連線資料
1138｜變數｜let linkSegs=[], linkExtra=''｜連線段列表；額外 SVG 字串（拖曳預覽線）
1139–1152｜drawLinks(extra)｜linkSegs=[]; linkExtra=extra||''；遍歷每節點的 n.ports 條目 [p,cid]，c=node(cid)、ce=nodeEl(cid)，缺則跳過｜重建所有連線段
1145｜drawLinks 主流程｜x1=n.x+MAINX, y1=n.y+pe.offsetHeight, x2=c.x+MAINX, y2=c.y, my=(y1+y2)/2｜主流程線：從父底部 MAINX 處出發，到子頂部 MAINX 處，中間水平段在 my
1146｜同上｜linkSegs.push({pts:[[x1,y1],[x1,my],[x2,my],[x2,y2-1]],col:'#6ab4ff'})｜主流程線折線四點，終點 y 少 1，顏色 #6ab4ff
1148｜drawLinks 細節｜r=pe.querySelector('.prow[data-port="'+p+'"]'); 無則 return｜找接孔列
1149｜同上｜x1=n.x+pe.offsetWidth+PORTX, y1=n.y+r.offsetTop+r.offsetHeight/2, x2=c.x, y2=c.y+19, mx=x1+(x2-x1)/2｜細節線：起點在節點右緣+PORTX、接孔列中心；終點在子節點左緣、y+19；中段 x 取中點
1150｜同上｜pts:[[x1,y1],[mx,y1],[mx,y2],[x2-1,y2]], col:p==='Gate'?'#ffd84a':'#5fe6a0'｜細節線折線四點，終點 x 少 1；接孔名為 Gate 用 #ffd84a，其餘 #5fe6a0
1153｜drawLinks 光環｜rg=document.getElementById('rings'); 對每段線取首點與末點，加 <g transform="translate(x.toFixed(1),y.toFixed(1))"><circle class="orb" r="11" stroke="col"/><circle class="orb2" r="11" stroke="col"/></g>；rg.innerHTML=rh｜每條線兩端各畫兩個半徑 11 的光環圓（class orb、orb2），描邊色同線色
1154｜drawLinks 尾｜renderLinks()｜重畫能量線

## 能量線（閃電）
1156｜註解｜能量線：沿連線路徑畫抖動閃電，加光暈、分岔火花與流動光點｜
1157｜polyLen(pts)｜累加相鄰點 Math.hypot 距離｜折線總長
1158｜polyAt(pts,d)｜逐段取長 l；d<=l 或最後一段時 t=l?Math.min(1,d/l):0，回傳 [x,y,dx,dy]（插值點與該段方向向量）；否則 d-=l；走完回傳 [末點x,末點y,1,0]｜取折線上距離 d 處的點與切線方向
1159｜jagged(pts,amp)｜L=polyLen, out=[[起點]], d=0｜產生抖動折線，amp 為振幅
1160｜jagged 迴圈｜while(d<L-6){ d+=7+Math.random()*13; if(d>=L-3) break; [x,y,dx,dy]=polyAt(pts,d); len=Math.hypot(dx,dy)||1; nx=-dy/len, ny=dx/len; tp=Math.sin(Math.PI*d/L)**.5; o=(Math.random()*2-1)*amp*tp; out.push([x+nx*o,y+ny*o]) }｜每步前進 7~20 px（7+隨機×13）；沿法線偏移，偏移量隨 sin(π·d/L) 的平方根在中段最大、兩端趨零
1161｜jagged 尾｜out.push([末點x,末點y]); return out｜補上終點
1162｜pathOf(a)｜'M'+各點「x.toFixed(1),y.toFixed(1)」以' L'連接｜轉 SVG path 字串，保留 1 位小數
1163｜fork(q,w,col,depth)｜x,y=q；ang=Math.random()*6.283；pts=[[x,y]]；n=3+Math.floor(Math.random()*3)；h=''｜分岔火花：隨機方向，3~5 段
1164｜fork 迴圈｜for k<n：ang+=(Math.random()-.5)*1.3; l=6+Math.random()*12; x+=Math.cos(ang)*l; y+=Math.sin(ang)*l; pts.push；若 depth<1&&k===1&&Math.random()<.5 則 h+=fork([x,y],w*.6,col,depth+1)｜每段角度擾動±0.65、長 6~18；k=1 處 50% 機率再分岔一層，寬度×0.6，深度上限 1
1165｜fork 回傳｜h+ 兩條 path：①stroke=col, stroke-width=(w*2.2).toFixed(1), stroke-opacity=".45", fill none, stroke-linecap round；②stroke="#fff", stroke-width=w.toFixed(1), stroke-opacity=".9", fill none, stroke-linecap round, stroke-linejoin round｜火花＝彩色寬暈＋白色細芯
1166｜renderLinks 起首｜t=performance.now()/1000; glow='',base='',core='',spark=''｜時間（秒）與四層 SVG 字串
1168｜renderLinks 每段｜L=polyLen(sg.pts); if(L<2) return; fl=.78+Math.random()*.22｜長度小於 2 略過；fl 為閃爍係數 0.78~1.0
1169｜同上｜a=jagged(sg.pts,6.5), b=jagged(sg.pts,3.5), d=pathOf(a)｜外層閃電振幅 6.5、白芯振幅 3.5
1170｜glow 層｜path d, stroke=sg.col, stroke-width="15", stroke-opacity=(.5*fl).toFixed(2), fill none, stroke-linejoin round, stroke-linecap round｜光暈：寬 15，透明度 0.5×fl
1171｜base 層｜path pathOf(sg.pts)（原始直線折線）, stroke=sg.col, stroke-width="3", stroke-opacity=".35", fill none｜底線：寬 3，透明度 .35，不抖動
1172｜core 層｜①path d, stroke=sg.col, stroke-width="5.5", stroke-opacity=fl.toFixed(2), fill none, round/round；②path pathOf(b), stroke="#fff", stroke-width="2.3", stroke-opacity=fl.toFixed(2), fill none, round/round｜彩色主閃電寬 5.5＋白色內芯寬 2.3
1173｜spark 分岔數｜nf=Math.random()<.5?1:(Math.random()<.5?2:0)；每次 k=1+Math.floor(Math.random()*(a.length-2))，spark+=fork(a[k],1.4,sg.col,0)｜50% 一條、25% 兩條、25% 零條；從閃電中間點長出，寬度參數 1.4
1174｜spark 光點｜for m<2：f=((t*.35+i*.37+m*.5)%1)；[px,py]=polyAt(sg.pts,L*f)；加 <circle class="glow" cx cy r="10" fill=sg.col fill-opacity=".75"/> 與 <circle cx cy r=(m?2.6:3.8) fill="#fff"/>｜每條線兩顆光點沿路徑流動，速度 0.35 圈/秒，每條線相位差 i×0.37，兩顆差 0.5；外暈半徑 10、白芯半徑 m=0 時 3.8、m=1 時 2.6（座標 toFixed(1)）
1175｜renderLinks 輸出｜svg.innerHTML='<g class="glow">'+glow+'</g>'+base+core+spark+linkExtra｜疊層順序：光暈組（class glow）→底線→主閃電→火花與光點→額外預覽線
1177｜setInterval｜每 80ms：if(!document.hidden&&linkSegs.length) renderLinks()｜閃電動畫約 12.5 次/秒，頁面隱藏或無連線時不畫

## 背景火星（canvas #embers）
1178｜註解｜背景：飄散的白色火星（拖著短尾巴的發光光絮）｜
1179｜IIFE 起｜cv=#embers, cx=getContext('2d'); W=0,H=0,P=[]｜畫布、尺寸、粒子陣列
1180｜fit｜r=cv.getBoundingClientRect(); W=cv.width=Math.max(1,r.width|0); H=cv.height=Math.max(1,r.height|0)｜畫布像素尺寸等於顯示尺寸，至少 1
1181｜mk(init)｜dot=Math.random()<.5, big=Math.random()<.18, by=Math.pow(Math.random(),.6)｜50% 為圓點粒子；18% 為大絮；by 為初始高度分布（偏高處）
1181｜mk 圓點（dot）｜{dot:1, x:Math.random()*W*1.15-W*.1, y:init?Math.random()*H:H+10, r:.9+Math.random()*3, vx:8+Math.random()*22, vy:-(14+Math.random()*34), ph:Math.random()*6.28, sw:6+Math.random()*16, life:0, max:7+Math.random()*9, a:.4+Math.random()*.6, tail:0}｜圓點：半徑 0.9~3.9；水平速 8~30；垂直速 -14~-48；擺動振幅 sw 6~22；壽命 7~16 秒；透明度 0.4~1.0；無尾
1181｜mk 光絮｜{x:Math.random()*W*1.15-W*.1, y:init?H*(1-by*1.05):H+8+Math.random()*60, r:big?1.5+Math.random()*1.6:.5+Math.random()*1.1, vx:18+Math.random()*46, vy:-(26+Math.random()*80), ph:Math.random()*6.28, sw:10+Math.random()*30, life:0, max:4+Math.random()*7, a:.55+Math.random()*.45, tail:.05+Math.random()*.07}｜光絮：半徑大者 1.5~3.1、小者 0.5~1.6；水平速 18~64；垂直速 -26~-106；擺動 10~40；壽命 4~11 秒；透明度 0.55~1.0；尾長係數 0.05~0.12
1182｜初始化｜fit(); window.addEventListener('resize',fit); for(i<240){ q=mk(true); q.life=Math.random()*q.max; P.push(q) }｜240 顆粒子，初始壽命隨機
1183｜last=performance.now()｜上一幀時間
1184｜loop(now)｜requestAnimationFrame(loop); 頁面隱藏則 return; dt=Math.min(.05,(now-last)/1000); last=now; 若 !W||!H 則 fit() 並 return｜dt 上限 0.05 秒
1185｜loop｜cx.clearRect(0,0,W,H)｜清畫布
1186｜loop 底部漸層｜g=cx.createLinearGradient(0,H,0,H*.45); addColorStop(0,'rgba(255,255,255,.07)'); addColorStop(1,'rgba(255,255,255,0)'); fillRect(0,H*.45,W,H*.55)｜底部往上到 45% 高度的白色淡光（底端 alpha .07）
1187｜loop｜lineCap='round'; fillStyle='#fff'; strokeStyle='#fff'; shadowColor='#fff'｜繪圖樣式
1188｜粒子更新｜q.life+=dt; q.ph+=dt*2.2; wx=Math.sin(q.ph)*q.sw, wy=Math.cos(q.ph*.7)*q.sw*.3; vx=q.vx+wx, vy=q.vy+wy; q.x+=vx*dt; q.y+=vy*dt｜相位速度 2.2 rad/s；x 擺動 sin、y 擺動 cos(0.7 倍頻)×0.3 振幅
1189｜重生條件｜q.life>q.max||q.y<-20||q.x>W+20 → P[i]=mk(false); return｜超壽、飄出上方 20px 或右側 W+20 即重生
1190｜透明度｜f=Math.min(1,q.life/.6,(q.max-q.life)/1.8)*(.7+.3*Math.sin(q.ph*4+i)); cx.globalAlpha=Math.max(0,q.a*f)｜淡入 0.6 秒、淡出最後 1.8 秒；再乘 0.7~1.0 的閃爍（sin(ph*4+i)）
1191｜圓點繪製｜if(q.dot){ shadowBlur=q.r*7; beginPath; arc(q.x,q.y,q.r,0,6.283); fill; return }｜圓點陰影模糊 r×7
1192｜光絮尾巴｜shadowBlur=q.r*6; lineWidth=q.r*1.5; moveTo(q.x,q.y); lineTo(q.x-vx*q.tail,q.y-vy*q.tail); stroke｜尾巴沿速度反向，長＝速度×tail；線寬 r×1.5；陰影 r×6
1193｜光絮頭｜beginPath; arc(q.x,q.y,q.r*.9,0,6.283); fill｜頭部圓，半徑 r×0.9
1194｜loop 尾｜cx.globalAlpha=1; cx.shadowBlur=0；以 (last) 立即啟動 loop｜重置狀態

## 選取與連線拖曳
1196｜select(id)｜if(sel===id) return; sel=id; 所有 .node toggle class 'sel'（+e.dataset.id===id）; renderProps()｜選取節點並更新屬性面板
1197–1206｜startLink(pid,port)｜p=node(pid), pe=nodeEl(pid)｜開始拖線
1199｜同上｜主流程：x1=p.x+MAINX, y1=p.y+pe.offsetHeight；否則 x1=p.x+pe.offsetWidth+PORTX, y1=p.y+r.offsetTop+r.offsetHeight/2｜起點與 drawLinks 一致
1200｜mv｜[x,y]=toCanvas(ev.clientX,ev.clientY); drawLinks('<path d="M'+x1+','+y1+' L'+x+','+y+'" stroke="#e8c24c" stroke-width="2" stroke-dasharray="5 4" fill="none"/>')｜預覽線：直線、色 #e8c24c、寬 2、虛線 5 4
1201–1204｜up｜移除 mousemove／mouseup 監聽；t=document.elementFromPoint；ne=t.closest('.node')；若有 ne：err=connect(pid,port,+ne.dataset.id)；失敗 toast('不能連：'+err)；成功 commit(); toast('已連線'); connectFx(cid0(ne)); return；否則 drawLinks()｜放開在節點上嘗試連線，提示「不能連：…」或「已連線」並播連線特效（cid0(ne) 的定義不在本段）
1205｜監聽｜document mousemove、mouseup｜

## 拖放磁吸
1207｜註解｜圖騰本體跟著游標；靠近時在接點位置出現虛影＋虛線｜
1208｜nodeH(n)｜e?e.offsetHeight:110｜節點高，預設 110
1209｜rowOff(n,p)｜有 DOM 則 r.offsetTop+r.offsetHeight/2；否則 70+Math.max(0,dp.indexOf(p))*32（dp 為非主流程接孔）｜接孔列中心偏移，無 DOM 時估算
1210｜portTargetAt(cx,cy)｜elementFromPoint 的 closest('.node')；回傳 {node:node(+nd.dataset.id), nodeEl:nd} 或 null｜取游標下的節點
1211｜clearHot｜移除所有 .node.hot 的 hot｜
1212｜removeGhost｜移除 view 內 .ghost｜
1213｜MAGNET=300｜註解：約 1.5 個節點寬｜磁吸距離 300
1214｜findMagnet(px,py,D)｜dn=D.root, dh=nodeH(dn), dw=wOf(dn); best=null｜
1216｜tryC(d,m)｜if(d<MAGNET&&(!best||d<best.d)) best=Object.assign({d,dh},m)｜距離小於 300 且更近才取代
1218｜迴圈｜略過 D.chain 內的節點；th=nodeH(T), tw=wOf(T)｜
1220｜同上｜free=portsOf(T).filter(p=>!linkErr(T,p,dn,true)), det=free.filter(p=>!isMain(T,p))｜可連空孔與其中的細節孔
1221–1226｜child 候選｜對每個 free 孔 p：m=isMain(T,p)；sx=m?T.x:T.x+tw+HG；sy=m?T.y+th+VG:T.y+rowOff(T,p)-18；d=Math.hypot(px-sx,py-sy)｜拖入節點成為 T 的子：主流程目標點在 T 正下方（T.y+th+VG），細節目標點在右側 HG 處、對齊接孔-18
1224｜同上｜若 !m&&det.length===1&&px>=T.x+tw-20&&px<=T.x+tw+HG+MAGNET&&py>=T.y-100&&py<=T.y+th+100 則 d=Math.min(d,MAGNET*0.9)｜僅剩一個可往右連的孔時，在右側一帶（x：T.x+tw-20 至 T.x+tw+HG+MAGNET，y：T.y-100 至 T.y+th+100）距離上限壓到 270
1225｜同上｜若 m&&px>=T.x-100&&px<=T.x+tw-100&&py>=T.y+th-20&&py<=T.y+th+VG+MAGNET 則 d=Math.min(d,MAGNET*0.9)｜主流程孔下方一帶（x：T.x-100 至 T.x+tw-100，y：T.y+th-20 至 T.y+th+VG+MAGNET）距離壓到 270
1226｜同上｜tryC(d,{kind:'child',T,p,sx,sy,dn})｜
1227–1228｜parent 候選｜對 portsOf(dn) 每個 p，若 linkErr(dn,p,T) 為真則跳過；m=isMain(dn,p)；sx=m?T.x:T.x-dw-HG；sy=m?T.y-dh-VG:T.y+18-rowOff(dn,p)；tryC(Math.hypot(px-sx,py-sy),{kind:'parent',T,p,sx,sy,dn})｜拖入節點成為 T 的父：主流程在 T 正上方，細節在 T 左側 dw+HG 處
1230｜findMagnet 尾｜if(best){ r=simulate(best,D); best.tx=r.x; best.ty=r.y } return best｜以模擬排版求得吸附後的落點 tx、ty
1233–1238｜simulate(m,D)｜saved 備份所有節點 x、y；child：m.T.ports[m.p]=dn.id; computeLayout(); res={x:dn.x,y:dn.y}; delete m.T.ports[m.p]；parent：T0 記 T 原座標；dn.x=0; dn.y=0; dn.ports[m.p]=m.T.id; computeLayout(); ox=m.T.x, oy=m.T.y; delete dn.ports[m.p]; res={x:T0.x-ox,y:T0.y-oy}；最後還原座標｜暫時連線並排版，量出被拖節點的落點，再還原
1239｜orth(x1,y1,x2,y2,main)｜main：'M'+x1+','+y1+' V'+my+' H'+x2+' V'+y2（my=(y1+y2)/2）；否則 'M'+x1+','+y1+' H'+mx+' V'+y2+' H'+x2（mx=(x1+x2)/2）｜正交折線 path 字串
1240–1246｜showGhost(m)｜建立 div.ghost；left=m.tx, top=m.ty, width=wOf(m.dn), height=m.dh；textContent=title(m.dn)；加到 view｜虛影框
1242｜同上｜main=isMain(m.kind==='child'?m.T:m.dn,m.p)；col=main?'#6aa9ff':(m.p==='Gate'?'#e8c24c':'#5fcf8f')｜預覽線色：主流程 #6aa9ff，Gate #e8c24c，其餘 #5fcf8f
1243｜同上（child）｜th=nodeH(m.T)；main?orth(m.T.x+MAINX,m.T.y+th,m.tx+MAINX,m.ty,true):orth(m.T.x+wOf(m.T)+PORTX,m.T.y+rowOff(m.T,m.p),m.tx,m.ty+19,false)｜
1244｜同上（parent）｜main?orth(m.tx+MAINX,m.ty+m.dh,m.T.x+MAINX,m.T.y,true):orth(m.tx+wOf(m.dn)+PORTX,m.ty+rowOff(m.dn,m.p),m.T.x,m.T.y+19,false)｜
1245｜同上｜drawLinks('<path d="'+d+'" fill="none" stroke="'+col+'" stroke-width="2" opacity=".45"/>')｜預覽線寬 2、透明度 .45
1247｜overEl(ev,sel)｜elementFromPoint 的 closest(sel) 轉布林｜游標是否在選擇器元素上

## 刻印列表（flat）與搬移
1248｜註解｜執行節點的刻印排成一條清單；修飾掛在上方最近的非流程動作，最前面掛在 c.mods｜
1249｜flatOf(c)｜先 c.mods 各為 {t:'m',m}；再每個 c.actions 的 a 為 {t:'a',a}，其後接 a.mods 各為 {t:'m',m}｜展開成一維清單
1250｜unflat(c,f)｜acts=[], lead=[], cur=null；遇 'a'：it.a.mods=[]; acts.push; 若 !(actDef(it.a.id)||{}).flow 則 cur=it.a；遇 'm'：(cur?cur.mods:lead).push(it.m)；c.actions=acts; c.mods=lead｜還原：修飾掛到最近的非流程動作，之前的放 c.mods
1252–1253｜startMove(ev,src)｜ev.button!==0 則 return；nel=closest('.node'); nid=nel?+nel.dataset.id:null; stopPropagation；src.nid=nid；若 src.fl&&!src.root 則 src.nid=null；dragStart(ev,{type:'pal',data:(src.kind==='act'?'pal:act:':'pal:mod:')+src.id,label:src.label,move:src},()=>{ sel=nid; refresh(); })｜拖已放好的刻印，單擊（未拖動）則選取該節點並刷新
1254｜flatPos(n,obj)｜c=content(n.id)；Energy 節點回傳 c.mods.indexOf(obj)；否則 flatOf(c).findIndex(it=>(it.a||it.m)===obj)｜刻印在清單中的位置
1255–1272｜finishMove(D,ev)｜mv=D.move; wasMod=dragMod; dragMod=false; wasMod 則 setTimeout(refresh,0); showGap(null); trash 移除 hot｜結束搬移
1257｜同上 del｜root 則從 G.floats 以 indexOf 刪除 mv.fl；否則從 mv.arr 刪除 mv.obj｜
1258｜同上｜若在 #trash 或 #left 上：del(); commit(); toast('已移除「'+mv.label+'」'); return｜拖到垃圾桶或左側面板即刪除
1260｜同上｜i0=srcNode&&!mv.root?flatPos(srcNode,mv.obj):-1；cnt=mv.kind==='act'?1+(mv.obj.mods||[]).length:1｜原位置與佔用清單數量（動作含其修飾）
1261–1263｜同上 mcell｜gz=mv.kind==='mod'?游標下 closest('.mcell'):null；若 gz：ta=ownerOfCell(gz)；ta 空或等於自身則 return；del(); mv.obj.gx=+gz.dataset.gx; mv.obj.gy=+gz.dataset.gy; (ta.mods=ta.mods||[]).push(mv.obj); normalizeMods(ta); sel 設為所在節點 id；commit(); return｜修飾刻印丟到格子（.mcell）上時掛到該格擁有者並記錄格座標
1264｜同上｜t=engTarget(D.data,ev)｜
1265–1268｜同上（無目標）｜若 emptyCanvas：[cx,cy]=toCanvas；root 則 mv.fl.x=cx-16; mv.fl.y=cy-16; commit; return；否則 del(); delete gx、gy; putFloat(mv.kind,mv.obj,cx-16,cy-16); commit(); return；非空白處 toast('放到「執行」節點的縫隙或空格；放在空白處會懸空；拖到垃圾桶或左側面板可刪除')｜懸空座標＝游標-16
1269–1270｜同上｜g=gapAt(t.nodeEl,ev); idx=g?g.idx:null；若 idx!=null&&srcNode&&t.node.id===mv.nid&&idx>i0 則 idx=idx>=i0+cnt?idx-cnt:i0｜同節點內往後搬時修正索引
1271｜同上｜del(); err=insertEng(t.node,D.data,idx,mv.obj)；有錯 toast(err); return；sel=t.node.id; commit()｜
1273｜ownerOfCell(gz)｜gz.dataset.fl 存在則找 G.floats 中 id==gz.dataset.fl 的 f，回傳 f.obj 或 null；否則 nn=closest('.node')，回傳 content(+nn.dataset.id).actions[+gz.dataset.ai] 或 null｜格子所屬刻印
1274｜emptyCanvas(ev)｜overEl '#wrap' 且不在 '.node'、'.float'、'#trash' 上｜是否空白畫布
1275｜putFloat(kind,obj,x,y)｜G.floats=G.floats||[]; G.nextFid=(G.nextFid||1); G.floats.push({id:G.nextFid++,x,y,type:kind,obj})｜新增懸空刻印
1276–1281｜insertEng(n,data,idx,obj)｜c=content(n.id)｜插入刻印
1277｜同上（動作）｜data 以 'pal:act:' 開頭：若 n.structure!=='Execute' 回傳 '動作與流程刻印要放在「執行」節點上'；d=actDef(data.slice(8))；f=flatOf(c)；na=obj||{id:d.id,opt:d.opts?d.opts[0].v:null,mods:[]}；f.splice(idx==null?f.length:idx,0,{t:'a',a:na},...(obj?(obj.mods||[]).map(m=>({t:'m',m})):[])); unflat(c,f); return ''｜新動作預設 opt 取第一個選項值；idx 空則加最後；搬移時連同其修飾
1278｜同上（修飾）｜d=modDef(data.slice(8)); m=obj||{id:d.id,opt:d.opts&&d.opts.length?d.opts[0].v:null,points:1}；若 obj 則 delete m.gx、m.gy｜新修飾預設 points:1
1279｜同上｜n.kind==='Energy'：c.mods.splice(idx==null?c.mods.length:idx,0,m); return ''｜能量圖騰直接放 c.mods
1280｜同上｜n.structure==='Execute'：f=flatOf(c); f.splice(...,{t:'m',m}); unflat(c,f); return ''｜執行節點放進清單
1281｜同上｜return '修飾刻印要放在「執行」或「能量圖騰」節點上'｜其他節點的錯誤訊息
1282｜clickAdd(data)｜n=sel!=null?node(sel):null；無則 toast('把刻印拖到節點裡的縫隙；或先選一個節點再點刻印，會加在最後面'); return；err=insertEng(n,data,null)；有錯 toast(err); return；commit()｜點刻印加到選取節點最後面
1283｜註解｜拖刻印時找節點內最近縫隙，畫白線，放開插入｜
1284｜gapAt(nodeEl,ev)｜box=nodeEl.querySelector('[data-exbox]')，無則 null；rows=box 直接子 [data-fi]；br=box.getBoundingClientRect()｜
1285｜gapAt 迴圈｜best=null,bd=1e9；g 從 0 到 rows.length：y=g<rows.length?rows[g].getBoundingClientRect().top-2:(rows.length?最後一列 bottom+1:br.bottom-6)；dd=Math.abs(ev.clientY-y)；取最小者 best={g,idx:g<rows.length?+rows[g].dataset.fi:+(box.dataset.total||0),y,left:br.left,width:br.width}｜縫隙線 y：列頂-2；末端為最後一列底+1；空盒為盒底-6
1286｜showGap(g)｜取或建 #gapline（加到 body）；無 g 則 display='none'；否則 display='block'; left=g.left+'px'; width=g.width+'px'; top=(g.y-1)+'px'｜白色縫隙線，top 為 y-1
1287–1288｜engTarget(data,ev)｜t=overEl '#wrap'?portTargetAt(...):null；ok＝動作：n.structure==='Execute'；修飾：n.kind==='Energy'||n.structure==='Execute'；ok?t:null｜可放置目標判斷
1289–1296｜dragStart(e,spec,onClick)｜e.button!==0||e.ctrlKey 則 return；e.preventDefault；sx,sy 起點；D=null｜通用拖曳
1292｜同上 mv｜D 為空時 Math.hypot 位移<5 則 return；否則 D=beginDrag(spec,ev)，為空則 stop() 並 return；之後 moveDrag(D,ev)｜拖動門檻 5 px
1294｜同上 up｜stop(); 若 !D 則 onClick&&onClick(); 否則 endDrag(D,ev)｜
1297｜nodeDown(e,n)｜e.button!==0||e.ctrlKey 則 return；select(n.id); dragStart(e,{type:'node',id:n.id})｜

## beginDrag / moveDrag / endDrag
1298–1302｜beginDrag（node）｜n=node(spec.id)；[cx,cy]=toCanvas；old=parentOf(n.id)，有則 delete old[0].ports[old[1]]；D={type:'node',root:n,chain:new Set(chainOf(n.id)),ox:cx-n.x,oy:cy-n.y,created:false}；render(); applyLayout(); chain 內節點加 class 'dragging'｜拖節點會先從父斷開，連同後面整串一起拖
1303–1307｜beginDrag（pal:totem:）｜k=spec.data.slice(10)；n=(k==='Energy'||k==='Define')?addNode(k,null,cx-NW/2,cy-20):addNode('Structure',k,cx-NW/2,cy-20)；n 為空回傳 null；D={type:'node',root:n,chain:new Set([n.id]),ox:NW/2,oy:20,created:true}；render; applyLayout; 加 'dragging'｜新建圖騰：游標在節點上緣中央（x 偏移 NW/2、y 偏移 20）
1308｜beginDrag（刻印）｜chip=div.floatchip; textContent=spec.label||'刻印'; 加到 body｜跟著游標的標籤
1309｜同上｜spec.data.startsWith('pal:mod:') 則 dragMod=true; refresh()｜拖修飾時進入顯示格子模式
1310｜同上｜return {type:'eng',data:spec.data,chip,move:spec.move}｜
1313｜moveDrag（eng）｜chip.style.left=(ev.clientX+12)+'px'; top=(ev.clientY+8)+'px'；D.move 時 trash toggle 'hot'（在 #trash 或 #left 上）；clearHot；移除 .xs.hot、.mcell.hot 的 hot｜標籤偏移 (+12,+8)
1313｜同上 dragMod｜游標下 closest('.mcell') 存在則加 hot、showGap(null)、return｜
1313｜同上 calc｜data 以 'pal:calc:' 開頭：z=closest('.xs')，cd=CALC.find(q=>q[0]===D.data.slice(9))；z&&z._fill&&accepts(z._type,cd[2]) 則 z 加 hot；return｜運算刻印只對相容插槽高亮
1313｜同上 其餘｜t=engTarget；有則 t.nodeEl 加 hot、showGap(gapAt(...))；否則 showGap(null)｜
1314–1316｜moveDrag（node）｜D.root.x=cx-D.ox; D.root.y=cy-D.oy; removeGhost(); applyLayout(); trash toggle hot（在 #trash 上）；m=findMagnet(D.root.x,D.root.y,D); 有則 showGhost(m)｜
1319｜endDrag（eng+move）｜chip.remove(); clearHot(); 移除 .mcell.hot,.xs.hot; finishMove(D,ev); return｜
1320｜endDrag（eng）｜chip.remove(); clearHot(); wasMod=dragMod; dragMod=false; wasMod 則 setTimeout(refresh,0)｜
1321｜同上 mcell｜wasMod 且游標在 .mcell 上：a=ownerOfCell(gz), d=modDef(...)；a&&d 則 (a.mods=a.mods||[]).push({id:d.id,opt:d.opts&&d.opts.length?d.opts[0].v:null,points:1,gx:+gz.dataset.gx,gy:+gz.dataset.gy}); normalizeMods(a); nid!=null 則 sel=nid; showGap(null); commit(); return；之後清 .xs.hot｜
1322–1323｜同上 calc｜z 無或無 _fill：toast('運算刻印要拖進條件欄位的插槽'); return；!accepts(z._type,d[2])：toast('型別不符：這個插槽要放「'+TYN[z._type]+'」'); return；否則 z._fill(d[3]())｜
1324–1327｜同上 其餘｜showGap(null)；無目標且空白畫布：act 則 putFloat('act',{id:d.id,opt:d.opts?d.opts[0].v:null,mods:[]},cx-16,cy-16)，mod 則 putFloat('mod',{id:d.id,opt:...,points:1},cx-16,cy-16)；commit; return｜懸空座標＝游標-16
1326｜同上｜無目標：act toast('動作與流程刻印要拖進「執行」節點的縫隙')，mod toast('修飾刻印要拖進「執行」或「能量圖騰」節點的縫隙')｜
1327｜同上｜g=gapAt; err=insertEng(t.node,data,g?g.idx:null); 有錯 toast(err); return; sel=t.node.id; commit()｜
1329｜endDrag（node）｜removeGhost(); trash 移除 hot｜
1330｜同上｜在 #trash 上：ids=[...D.chain]; removeNodes(ids); 若 D.created：refresh(); toast('已取消')；否則 commit(); toast('已刪除 '+ids.length+' 個節點'); return｜
1331｜同上｜D.created&&!overEl(ev,'#wrap')：removeNodes; refresh(); toast('已取消'); return｜新圖騰沒拖進畫布則取消
1332–1334｜同上｜m=findMagnet；有則 D.root.x=m.tx; D.root.y=m.ty；err=m.kind==='child'?connect(m.T.id,m.p,D.root.id):connect(D.root.id,m.p,m.T.id)；msg=err?'沒接上：'+err:'已磁吸連線'；成功 okConnect=true；無磁吸 msg=D.created?'已放下；沒接在執行流上就不會執行':'已移動（連同後面整串）'｜
1335｜同上｜sel=D.root.id; D.created 則 pendingFx={id:D.root.id}; commit(); toast(msg); okConnect 則 connectFx(D.root.id)｜

## 垃圾桶
1337｜trash｜trash=#trash; trashTimer=null｜
1338–1341｜mousedown｜e.button!==0 則 return；加 class 'holding'；setTimeout 800ms：trashTimer=null; 移除 holding；await dialog('⚠ 清空整張圖','<div>要清空這個技能組的所有節點嗎？（清空後可用「上一步」還原）</div>',[['取消',null],['確定清空','ok','border-color:var(--err);color:var(--err)']])；r==='ok' 則 G=fresh(); C={}; groups[cur].G=G; groups[cur].C=C; sel=null; commit(); toast('已清空')｜長按 0.8 秒清空，需對話框確認
1342｜mouseup／mouseleave｜若 trashTimer 存在：clearTimeout; trashTimer=null; toast('長按垃圾桶 0.8 秒才會清空')；移除 holding｜提早放開的提示

## 左側清單起首
1344｜註解｜左側清單｜
1345｜變數｜let tab='totem', sub='行動'｜預設分頁與子分頁
1346｜GCOL｜行動:'#66d9ff', 流程:'#ff7ab8', 運算:'#c9ff7a', 白:'#ff4f9a', 分析:'#c9ff7a', 橙:'#ff9a3c', 藍:'#5a8dff', 紅:'#ff5a5a', 綠:'#5fcf8f', 紫:'#b07aff', 黃:'#ffd84a', 黑:'#aab0c6', 元素:'#4ee0d0', 法則:'#d08cff'｜各刻印群組顏色
1347｜MODGROUPS｜()=>[...new Set(DATA.mods.map(m=>m.group))]｜修飾群組去重
1348｜modOpen｜new Set(['分析:運算','分析:對象'])｜預設展開的修飾群組
1349｜CALCG｜[['運算','#c9ff7a',['cmp','logic','bin','dist','comp','coord'],['列表取值']],['對象','#7af0d8',['ent','eattr','epos','var','nen','npr','hurt','st'],[]]]｜運算刻印分組：名稱、顏色、所含類別鍵、額外項目
1350｜subTabs｜()=>['行動','流程','修飾','分析']｜子分頁順序

## 本段讀完確認
- 讀取範圍：第 1101–1350 行，共 250 行。
- 讀取區段（Read 工具）：1101–1160、1161–1220、1221–1280、1281–1350，無跳讀。
- 先以 awk 檢查本段每行長度，無超過 1800 字元的行，故無需 fold 分段。
- 不確定或本段外的項目：
  - MAINX、NW、wOf、toCanvas、connect、linkErr、isMain、portsOf、chainOf、parentOf、content、actDef、modDef、CALC、TYN、accepts、normalizeMods、dialog、toast、commit、refresh、connectFx、cid0、spawnRing、renderFloats、renderProps、chainGlow、pendingFx、dragMod、svg、view 等的定義不在本段，只記錄了呼叫方式。
  - 1118 行註解提到 MAINX、PX，但 PAD 與 PX 在本段未被使用，僅照抄常數值。
  - 1153 行 rh 迴圈的 k 參數未被使用。
  - 1349 行 CALCG 內第四欄「['列表取值']」的用途（額外項目）要看後文才能確定。
