# spec-P6：docs/網頁原型/index.html 第 1351–1604 行規格

格式：行號｜函式或常數｜行為或值｜意義或用途

## 調色盤 renderPalette（1351–1379）
1351｜renderPalette()｜函式開頭，無參數｜重繪左側調色盤（圖騰頁或刻印頁）
1352｜renderPalette｜`#sw` 的 class `pg2` 依 `tab==='eng'` 切換｜刻印頁時左側面板滑到第二頁
1352｜renderPalette｜`#tabTotem` 的 class `on` 依 `tab==='totem'` 切換；`#tabEng` 的 class `on` 依 `tab==='eng'` 切換｜頁籤高亮
1353｜renderPalette｜取 `#chips`、`#plist`，兩者 innerHTML 設為 ''｜清空子分頁晶片列與清單
1354｜CATG｜`{傷害:'⚔',控制:'⛓',改造:'⚙',侵略:'☠',輔助:'❦',額外操作:'✦',限制:'⚠'}`｜修飾群組名稱對應的備用符號
1355｜pkClass(drag,d)｜drag 以 `pal:act:` 開頭：取 `actDef(drag.slice(8))`，若 a 且 a.flow 回傳 `' pk-flow'`，否則 `' pk-act'`｜行動圖示色類別
1355｜pkClass｜drag 以 `pal:calc:` 開頭回傳 `' pk-calc'`｜分析項類別
1355｜pkClass｜drag 以 `pal:mod:` 開頭：取 `modDef(drag.slice(8))`，若存在則 `d.style.setProperty('--c', GCOL[m.group.split('（')[0]]||'#8d93a6')`，`d.dataset.cat=(m.group.match(/（(.+)）/)||[0,''])[1]`，回傳 `' pk-mod'`｜修飾項顏色與分類名；預設色 #8d93a6
1355｜pkClass｜其他回傳 `''`｜
1356｜item(label,right,drag,lock,click)｜建立 div，class=`'pitem'+(lock?' lock':'')+pkClass(drag,d)`，再 `classList.add('tile')`｜清單項目
1356｜item｜innerHTML=`<span class="tn"></span>`，`d.firstChild.textContent=label.replace('（選單）','')`｜顯示名稱去掉「（選單）」
1357｜item｜`d.dataset.tip=label.replace('（選單）','')+(right?'\n'+right.replace('🔒','需要 '):'')+(lock?'\n玩家等級不足（右上 ⚙ 可改玩家等級）':'')`｜提示文字：名稱＋換行＋右側資訊（🔒 換成「需要 」）＋鎖定提示
1358｜item｜非 lock 時綁 mousedown：`dragStart(e,{type:'pal',data:drag,label}, (drag 以 pal:act: 或 pal:mod: 開頭)?()=>clickAdd(drag):click)`｜拖曳起點；第三參數為「沒拖動只點一下」的回呼：行動／修飾用 clickAdd，其餘用傳入的 click
1359｜item｜`drag.match(/^pal:(act|mod|calc):(.+)/)` 有匹配才加圖示｜
1360｜item｜mm[1]==='act'：`ic=iconEl(mm[2],'ic ei')`｜行動圖示
1361｜item｜mm[1]==='mod'：`ic=iconEl('mod:'+mm[2],'ic mic',CATG[d.dataset.cat]||'◆')`｜修飾圖示，備用符號為分類符號，無則 '◆'
1362｜item｜否則（calc）：`ic=iconEl('calc:'+mm[2],'ic cic',label.slice(0,1))`｜分析圖示，備用字為標籤第一字
1363｜item｜`d.insertBefore(ic,d.firstChild)`｜圖示插到名稱前
1364｜item｜`cont.appendChild(d)`｜加進目前容器
1365｜cont｜`let cont=list`｜目前容器，預設為 `#plist`
1366｜acc(key,label,col,fill)｜open=`modOpen.has(key)`；hd=div class `'acc'+(open?' open':'')`，`--c`=col，innerHTML=`<span class="ar">▸</span><span></span>`，`hd.children[1].textContent=label`｜可摺疊群組標題（箭頭 ▸）
1367｜acc｜body=div class `'accb'+(open?' open':'')`，內含 div class `accin`｜群組內容容器
1368｜acc｜hd.onclick：`o=!modOpen.has(key)`，o 則 add 否則 delete；`hd` 與 `body` 的 class `open` 依 o 切換｜點擊展開／收合並記憶在 modOpen
1369｜acc｜`list.appendChild(hd); list.appendChild(body); cont=inn; fill(); cont=list`｜填入期間 cont 指向 accin，結束還原
1370｜renderPalette｜`if(tab==='totem')`｜圖騰頁分支
1371｜totem 項目｜對每個 TOTEM_ITEMS `[k,name,desc]`：`item(name,'','pal:totem:'+k,false,click)`；click：n=(k==='Energy'||k==='Define')?`addNode(k,null)`:`addNode('Structure',k)`，n 存在則 `pendingFx={id:n.id}; commit()`｜點一下直接新增節點並設 pendingFx（新增特效）
1371｜totem 項目｜`it=list.lastChild`；`classList.add('pk-tot','tt-'+k)`；`it.insertBefore(emblemEl(k),it.firstChild)`｜圖騰徽記放最前
1372｜renderPalette｜`return`｜圖騰頁到此結束
1373｜子分頁晶片｜對 `subTabs()` 每個 s：div class `ct`；sn=`s.split('（')[0]`；lab=`(s.match(/（(.+)）/)||[0,s])[1]`；`appendChild(iconEl('sub:'+s,'ic'))`；`dataset.tip=lab`；s===sub 則加 `on`；`--c`=`GCOL[sn]||'#8d93a6'`｜子分頁晶片
1373｜晶片 onclick｜`sub=s; renderPalette()`｜切換子分頁
1374｜sub==='流程'｜`DATA.flow.forEach(a=>item(a.name+(a.opts?'（選單）':''),'0pt','pal:act:'+a.id,false,()=>toast('把它拖到「執行」節點上')))`｜流程項目，右側顯示 '0pt'
1375｜sub==='分析'｜對 CALCG `[nm,col,ids,todo]` 呼叫 `acc('分析:'+nm,nm,col,...)`｜分析群組
1375｜分析 ids｜每個 id 找 `CALC.find(z=>z[0]===id)`，有則 `item(d[1],TYN[d[2]],'pal:calc:'+d[0],false,()=>toast('把它拖進條件欄位的插槽裡'))`｜右側顯示型別名 TYN
1375｜分析 todo｜每個 n：div class `'pitem tile lock'`；`dataset.tip=n+'\n還沒做'`；innerHTML `<span class="tn"></span>`，文字 n；`insertBefore(iconEl('x','ic',n.slice(0,1)),firstChild)`；`cont.appendChild`｜尚未實作的分析項，不可拖
1376｜sub==='行動'｜對 DATA.actions 每個 a：lv=`minLv(a)`；pt=`a.opts?Math.min(...a.opts.map(o=>o.ap)):a.ap`；`item(a.name+(a.opts?'（選單）':''), pt+'pt'+(lv>1?' 🔒LV'+lv:''), 'pal:act:'+a.id, lv>settings.level, ()=>toast('把它拖到「執行」節點上'))`｜行動項目；等級不足即 lock
1377｜else（修飾）｜`MODGROUPS().forEach(g=>...)`：col=`GCOL[g.split('（')[0]]||'#8d93a6'`；ms=`DATA.mods.filter(m=>m.group===g)`｜修飾依群組
1378｜修飾群組｜`acc(g,(g.match(/（(.+)）/)||[0,g])[1],col,...)`；每個 m：lv=minLv(m)；pt=`m.opts&&m.opts.length?Math.min(...m.opts.map(o=>o.ap)):m.ap`；`item(m.name+(m.opts?'（選單）':''),(m.restr?'+':'')+pt+'pt'+(lv>1?' 🔒LV'+lv:''),'pal:mod:'+m.id,lv>settings.level,()=>toast('把它拖到「執行」或「能量圖騰」節點上'))`｜restr 的修飾右側前綴 '+'

## 左欄收合與頁籤切換（1380–1387）
1380｜setLeft(c)｜`[60,160,260,360,460].forEach(t=>setTimeout(alignForm,t))`｜收合動畫期間 5 次重新對齊形態選單
1380｜setLeft｜`#main`、`#app` 的 class `lc` 依 c 切換；`#left` 的 class `collapsed` 依 c 切換｜
1380｜setLeft｜`#lcol` 的 class `flip` 依 c；`dataset.tip=c?'展開面板':'收合面板'`｜
1380｜setLeft｜`setTimeout(()=>window.dispatchEvent(new Event('resize')),340)`｜340ms 後觸發 resize
1381｜#lcol.onclick｜`setLeft(!#left.classList.contains('collapsed'))`｜切換收合
1382｜tabBusy｜`let tabBusy=false`｜頁籤切換動畫進行旗標
1383｜switchTab(t)｜`if(tab===t||tabBusy) return; tabBusy=true`；els=[`#plist`,`#chips`]；toEng=`t==='eng'`｜
1384｜switchTab｜els 加 class `toEng?'out-l':'out-r'`｜舊內容向左（去刻印頁）或向右滑出
1385｜switchTab｜`setTimeout(...,200)`：`tab=t; renderPalette()`；els 移除 `out-l`、`out-r`，加 `toEng?'pre-r':'pre-l'`；`void els[0].offsetWidth`（強制重排）；els 移除 `pre-r`、`pre-l`；`tabBusy=false`｜200ms 後換內容，並從對側滑入
1386｜#tabTotem.onclick｜`switchTab('totem')`｜
1387｜#tabEng.onclick｜`switchTab('eng')`｜

## 節點內直接編輯元件（1389–1404）
1390｜h(tag,cls,txt)｜建立元素；cls 有則設 className；txt!=null 則設 textContent｜DOM 輔助
1391｜ctl(e)｜對 e 綁 mousedown 並 `stopPropagation`，回傳 e｜避免點控制項時觸發節點拖曳
1392｜selC(opts,cur,fn,cls,keyOf)｜若 cls==='xsel' 且 opts 非空且 opts[0][0]!=='' 則回傳 `iconSel(opts,cur,fn,'xs2',keyOf)`｜帶圖示的下拉
1392｜selC｜否則建 `select`（class=cls||''）；每個 `[v,t]` 建 option（value=v，v===cur 則 selected）；`onchange=()=>fn(e.value)`；回傳 `ctl(e)`｜原生下拉
1393｜numC(val,min,max,fn)｜input class `num`，type number，min=min，max!=null 才設 max，value=val，`onchange=()=>fn(e.value)`，`ctl`｜數字輸入
1394｜txtC(val,ph,fn)｜input class `txt`，type text，value=`val||''`，placeholder=ph，onchange 呼叫 `fn(e.value)`｜文字輸入
1395｜btnC(t,fn)｜button class `xbtn`，文字 t，onclick：`ev.stopPropagation(); fn()`｜小按鈕
1396｜box(d,cap)｜div class `edit`；cap 有則先加 div class `cap`（文字 cap）；加進 d；回傳 b｜編輯區塊（附標題）
1397｜modRowEl(m,arr,i,chip,fl)｜r=div class `'eng mod'+(chip?' chip':'')`；d=modDef(m.id)；d 不存在直接回傳 r｜修飾列
1398｜modRowEl｜`--c`=`GCOL[d.group.split('（')[0]]||'#8d93a6'`；`dataset.cat=(d.group.match(/（(.+)）/)||[0,''])[1]`｜
1399｜modRowEl｜bd=`iconEl('mod:'+d.id,'ic mic')`，加 class `grab`，mousedown→`startMove(ev, fl?{obj:m,kind:'mod',id:d.id,label:d.name,fl,root:true}:{obj:m,arr,kind:'mod',id:d.id,label:d.name})`｜修飾圖示即拖曳把手；fl 有值代表浮動根
1399｜modRowEl｜`bd.dataset.tip=d.name+'（'+r.dataset.cat+'）　'+(d.restr?'':'+')+modAP(m)+'pt\n'+(MODTIP[d.id]||'')`｜提示：名稱（分類）＋全形空格＋（非 restr 則 '+'）點數＋換行＋說明（注意 restr 與調色盤相反：調色盤是 restr 才有 '+'）
1400｜modRowEl｜d.opts 存在且非空：`iconSel(d.opts.map(o=>[o.v,o.name+'（'+o.ap+'）']),m.opt,v=>{m.opt=v;commit();},'',k=>'mod:'+d.id+':'+k)`｜修飾選項下拉
1401｜modRowEl｜`numC(m.points||0,0,null,v=>{ m.points=Math.max(0,Math.floor(+v)||0); commit(); })`，`dataset.tip='加點'`｜加點數字，最小 0、無上限
1402｜modRowEl｜`btnC('✕',()=>{ arr.splice(i,1); commit(); })`｜刪除
1403｜modRowEl｜回傳 r｜

## 修飾二維擺放（1405–1410）
1406｜dragMod、MAXC｜`let dragMod=false; const MAXC=4`｜拖曳修飾中旗標；每列最多 4 欄
1407｜autoCell(i)｜`i<MAXC-1 ? [i+1,0] : [(i-(MAXC-1))%MAXC, 1+Math.floor((i-(MAXC-1))/MAXC)]`｜自動排位：第 0 列放 x=1..3（x=0 是動作本身），之後從第 1 列起每列 4 格
1408｜layoutMods(a)｜used=Set(['0,0'])；對每個 m：ok=gx、gy 皆整數且皆 >=0 且 'gx,gy' 不在 used；ok 則加入 used 並 out.push({m,x:gx,y:gy})，否則 out.push({m,x:-1,y:-1})｜有合法固定座標的先佔位
1409｜layoutMods｜`i=0`；對 x<0 者：`do{c=autoCell(i++)}while(used.has(c[0]+','+c[1]))`，加入 used，設 o.x、o.y；回傳 out｜未定位者依序找空格
1410｜normalizeMods(a)｜L=layoutMods(a)；每個 `o.m.gx=o.x; o.m.gy=o.y`；L 排序 `p.y-q.y||p.x-q.x`；`a.mods=L.map(o=>o.m)`｜把算出的座標寫回並依列優先排序

## 行動列與行動塊（1411–1425）
1411｜actionRowEl(a,ad,onRemove,fl,arrOf)｜r=div class `'eng a'+(ad.flow?' fl':'')`｜行動列
1412｜actionRowEl｜bd=`iconEl(ad.id,'ic ei')`，加 `grab`，mousedown→`startMove(ev, fl?{obj:a,kind:'act',id:ad.id,label:ad.name,fl,root:true}:{obj:a,arr:arrOf,kind:'act',id:ad.id,label:ad.name})`｜行動圖示為拖曳把手
1412｜actionRowEl｜`bd.dataset.tip=ad.name+(ad.flow?'':'　'+actionAP(a)+'pt')`；再加 `h('span','nm',ad.name)`｜提示與名稱
1413｜flow_setprop｜加圖示 `iconEl('calc:enemy','ic sm')`（tip='實體'）與 `slotEl(a,'ent','e',commit)`｜設定屬性需實體插槽
1414｜opts｜`iconSel(ad.opts.map(o=>[o.v,o.name+(ad.flow?'':'（'+o.ap+'點'+(o.lv>1?'，LV'+o.lv:'')+'）')]),a.opt,v=>{a.opt=v;commit();},'',k=>ad.id+':'+k)`｜行動選項；非流程顯示「（N點，LVn）」，lv>1 才顯示 LV
1415｜flow_call｜defs=`G.nodes.filter(z=>z.kind==='Define'&&z.name)` 的 `[name,name]`；有定義則 `iconSel([['','（未選）']].concat(defs),a.p||'',v=>{a.p=v;commit();},'',k=>'flow_call')`，否則 `h('span','lb','尚無定義圖騰')`｜呼叫定義圖騰
1416｜ad.ph｜`txtC(a.p,ad.ph,v=>{a.p=v;commit();})`；id==='flow_setvar' 時 `style.flex='0 0 9em'`、`minWidth='0'`、`width='9em'`｜有佔位字的行動用文字輸入
1417｜flow_setvar／flow_setprop｜加 `iconEl('calc:const','ic sm')`（tip='設成的值'）與 `slotEl(a,'val','n',commit)`｜值插槽（數值型 n）
1418｜act_teleport｜加 `iconEl('dest','ic sm')`（tip='目的地'）與 `slotEl(a,'dest','v',commit)`｜目的地插槽（向量型 v）
1419｜actionRowEl｜非 flow 加 `h('span','ap',actionAP(a)+'pt')`；加 `btnC('✕',onRemove)`｜點數與刪除
1421｜ablockEl(a,ad,r,ai,fl)｜blk=div class `ablock`；`r.style.gridColumn=1; r.style.gridRow=1`；行動列放在 (1,1)｜行動塊：CSS grid 容納動作與修飾
1422｜ablockEl｜`L=layoutMods(a=(a.mods=a.mods||[],a))`；每個 o：j=`a.mods.indexOf(o.m)`；`mr=modRowEl(o.m,a.mods,j,true)`；`mr.dataset.ai=ai`；`gridColumn=o.x+1`；`gridRow=o.y+1`｜修飾列依座標放入網格（chip 樣式）
1423｜ablockEl｜`dragMod&&!ad.flow` 才產生空格：used=['0,0']＋L 座標；cols=`Math.min(MAXC+1,Math.max(2,Math.max(0,...L.map(o=>o.x))+2))`；rows=`Math.max(2,Math.max(0,...L.map(o=>o.y))+2)`｜拖曳修飾時顯示的空格範圍：欄數最多 5、至少 2；列數至少 2
1424｜ablockEl｜對 y<rows、x<cols 且未用者：div class `mcell`，`dataset.ai=ai`，fl 有值則 `dataset.fl=fl.id`，`dataset.gx=x`，`dataset.gy=y`，gridColumn=x+1，gridRow=y+1｜放下目標格
1425｜ablockEl｜回傳 blk｜

## 節點內容 buildSlots（1426–1452）
1427｜buildSlots(n,d)｜c=`content(n.id)`｜依節點種類建欄位
1428｜Energy｜n.mana 有項目時：div class `mrow`，每個 k：div class `mchip` 含 `manaIcon(k)` 與 `<b>manaName(k)</b>`｜MP 類型晶片列
1430｜Energy｜g=`box(d,'全域刻印（整個技能）')`，`dataset.exbox='1'`；c.mods 每個 `modRowEl(m,c.mods,i)`，`r.dataset.fi=i`｜全域刻印區
1431｜Define｜`box(d,'名稱').appendChild(txtC(n.name,'定義圖騰名稱（不可重複）',v=>{n.name=v;commit();}))`｜
1433｜If｜b=`box(d,'觸發 / 條件')`；加 `iconSel(IF_TRIGGER,n.trigger,v=>{n.trigger=v;commit();},'',k=>'tr:'+k)` 與 `condSlot(c,'b')`｜條件為布林型 b
1435｜Repeat｜b=`box(d,'重複')`；`iconSel(REPEAT_MODE,n.mode,v=>{ n.mode=v; c.cx=null; c.cond=''; commit(); },'',k=>'rp:'+k)`｜換模式時清空條件
1437｜Repeat Count｜div class `eng`，圖示 `iconEl('count','ic sm')`（tip='次數'），`numC(n.count,1,null,v=>{n.count=Math.floor(+v)||0;commit();})`｜次數最小 1，無上限；輸入 0 或非數會存 0
1438｜Repeat 其他｜mode==='ForEachNearby' 加圖示 `iconEl('radius','ic sm')`（tip='半徑'）；`condSlot(c, n.mode==='ForEachNearby'?'n':'b')`｜附近每個實體用數值型（半徑），其餘布林
1439｜Branch／Choice｜`box(d, n.structure==='Branch'?'分流':'玩家選一支')`；Branch 加 `iconSel(BRANCH_MODE,n.bmode,...,k=>'br:'+k)`｜
1442｜支數｜div class `eng`，圖示 `iconEl('arms','ic sm')`（tip='支數'），`numC(n.arms,MIN_ARMS,MAX_ARMS,...)`；onchange：v=`Math.floor(+v)`；若不在 MIN_ARMS～MAX_ARMS 則 `toast('支數要在 '+MIN_ARMS+'～'+MAX_ARMS)`、`refresh()` 並 return；否則 `for(i=v;i<n.arms;i++) delete n.ports['Arm'+i]`，`n.arms=v`，`commit()`｜縮減支數時刪掉多餘連線
1443｜Require｜`box(d,'使用條件').appendChild(condSlot(c,'b'))`｜
1445｜Execute｜b=`box(d,'刻印')`，`dataset.exbox='1'`，fi=0｜
1447｜Execute 前置刻印｜c.mods 每個：`modRowEl`，`dataset.fi=fi++`，class 加 `inert`，`dataset.tip='沒有作用對象（放在動作後面才有效）：不計點、不生效'`｜無動作時的修飾為灰態
1448｜Execute 動作｜c.actions 每個：ad=actDef(a.id)（無則略過）；r=`actionRowEl(a,ad,()=>{c.actions.splice(i,1);commit();},null,c.actions)`，`dataset.ai=i`｜
1449｜Execute｜blk=`ablockEl(a,ad,r,i,null)`，`blk.dataset.fi=fi`，`fi+=1+(a.mods||[]).length`；加入 b｜fi 為全域刻印序號
1450｜Execute｜`b.dataset.total=fi`｜總序號

## 右面板 MP 與狀態（1453–1485）
1453｜renderProps()｜呼叫 `renderStat()`｜
1454｜mpList()｜types=所有 Energy 節點 mana 去重；空則 []；each=`Math.round((G.baseMp||0)/types.length*10)/10`；回傳 `[t,manaName(t),each]` 依 each 降序排序｜每種 MP 平均分攤基礎 MP，取小數一位
1455｜mpSummary()｜L=mpList()，top=L[0]；ic=top?`(MICON[top[0]]||'<circle cx="12" cy="12" r="6"/>')`:`'<path d="M12 3c4 5 6 8 6 11a6 6 0 0 1-12 0c0-3 2-6 6-11z"/>'`｜最大消耗圖示；無 top 用水滴路徑
1456｜mpSummary｜回傳 `<div class="mprow mpsum"><span class="mi mptop" id="mpTop" data-tip="…">` + `<svg viewBox="0 0 24 24">`ic`</svg></span><span>MP 消耗</span><input type="number" id="baseMp" min="0" max="9999" value="G.baseMp||0" data-tip="技能的基礎 MP 消耗"></div>`；tip：有 top 為「最大消耗：名稱（點開看各 MP）」否則「還沒有指定 MP 類型」｜MP 摘要列
1457｜closeMpPop()｜取 `#mpop`；不存在或已有 `out` 則 return；移除 `pop`、加 `out`；`setTimeout(()=>m.remove(),210)`｜彈窗淡出 210ms 後移除
1458｜fillMpPop(m)｜L 有項目：每個 `<div class="mpi"><span class="mi"><svg viewBox="0 0 24 24">MICON[k]||''</svg></span><span>nm</span><b>v</b></div>`；否則 `<div class="note">還沒有指定 MP 類型</div>`｜
1459｜openMpPop(anchor)｜已存在 `#mpop` 則 `closeMpPop()` 並 return；否則建 div id `mpop` class `pop`，`fillMpPop(m)`｜開啟 MP 彈窗（再點則關閉）
1461｜openMpPop｜m 綁 mousedown stopPropagation；加進 body；r=anchor 的 rect；`left=Math.max(8,r.left-m.offsetWidth-10)+'px'`；`top=Math.max(8,r.top-6)+'px'`｜彈窗位於錨點左側 10px，上方上移 6px，最小邊距 8px
1462｜document mousedown（capture）｜點擊不在 `#mpop` 也不在 `#mpTop` 時 `closeMpPop()`｜點外面關閉
1463｜mpRows()｜types 同 mpList；空回傳 `<div class="note">（還沒有指定 MP 類型）</div>`；否則每個 t 回傳 `.mprow`（`.mi` 圖示，MICON[t] 缺則 `<circle cx="12" cy="12" r="6"/>`，名稱，`<b>each</b>`），each 同上｜備用 MP 列表 HTML（本段內未見呼叫）
1469｜lastSelPanel｜`let lastSelPanel=null`｜上次選取，用來決定是否觸發淡入
1470｜renderStat()｜I=`validate()`；ne=sev==='e' 的數量；nw=`I.length-ne`；noMana=存在 Energy 節點且 mana 為空｜
1473｜SVG(i,c)｜回傳 `<svg class="sti c" viewBox="0 0 24 24">i</svg>`｜狀態圖示
1474｜renderStat｜`#stat`.innerHTML 開頭：`<div class="apbadge" data-tip="能力點（最高解鎖 LV'+maxLevel()+'）"><i class="apring"></i><b>totalAP()</b><small>能力點</small></div><div class="aplv">最高解鎖 LV'+maxLevel()+'</div>`｜能力點徽章與最高解鎖等級
1475｜renderStat｜接 `mpSummary()`；noMana 時加 `<div class="stline" data-tip="部分能量圖騰未指定 MP 種類">`＋警告圖示（`<path d="M12 4 21 20H3z"/><path d="M12 10v4M12 17h.01"/>`，class w）＋`<span>有能量圖騰未指定 MP</span>`｜
1476｜renderStat｜`<div class="stline">`：ne>0 為錯誤圖示（`<circle cx="12" cy="12" r="9"/><path d="M8 8l8 8M16 8l-8 8"/>`，class e）＋`<b class="err">ne</b>`，否則勾圖示（`<circle cx="12" cy="12" r="9"/><path d="M8 12.500l3 3 5-6"/>`，class ok）；nw>0 再加警告圖示（class w）＋`<b class="warn">nw</b>`；`<span class="stt">` 文字：ne→「有錯誤」，nw→「有警告」，否則「沒有錯誤」｜錯誤／警告計數列
1477｜renderStat｜若 `lastSelPanel!==sel`：更新；`#right` 移除 `fadein`，`void r.offsetWidth`，再加 `fadein`｜選取改變時右面板重播淡入動畫
1478｜renderStat｜`#mpTop` 存在則 `onclick=()=>openMpPop(t)`；`#mpop` 存在且無 `out`：每個 `.mpi` 設 `style.animation='none'`，`fillMpPop(pp)`，重填後再次對 `.mpi` 設 `animation='none'`｜刷新彈窗內容時不重播動畫
1479｜#baseMp.onchange｜`G.baseMp=Math.min(9999,Math.max(0,Math.floor(+e.target.value)||0)); commit()`｜基礎 MP 夾在 0～9999
1480｜renderStat｜`popIssues(I)`｜顯示問題提示
1482｜renderStat｜`#summary`.innerHTML=`describe()`｜技能描述
1483｜renderStat｜`#crumb`.textContent=`(groups[cur].name||'（未命名）')+' › 主圖'`｜麵包屑
1484｜renderStat｜`#status`.textContent=dirty?'● 未儲存':(groups[cur].savedAt?'✓ 槽位 '+(cur+1)+' 已存':'')`｜儲存狀態

## 技能描述 describe（1486–1504）
1488｜describe()｜`push(d,t)`：加入 `<div class="sumline" style="padding-left:'+d*14+'px">t</div>`｜每層縮排 14px
1489｜modTxt(m)｜`md?md.name+(m.opt?'['+m.opt+']':'')+'+'+m.points:''`｜修飾文字：名稱[選項]+點數
1490｜walkPort(n,p,d,seen)｜`n.ports[p]!=null` 才 `walk(n.ports[p],d,seen)`｜
1491｜walk(id,d,seen)｜節點不存在或 seen 已含則 return；`seen.add(id)`｜防環
1493｜Execute｜每個動作 push(d,'• '+actLabel(a)+(有修飾?'（'+mods.map(modTxt).join('、')+'）':''))｜
1494｜If｜push(d,'如果（'+(c.cond||'？')+'）'+IF_TRIGGER 對應文字+'：'`)；`walkPort Then d+1`；若有 Else 連線：push(d,'否則：')，`walkPort Else d+1`｜
1495｜Repeat｜push(d,'重複（'+模式文字+(Count?' ×'+n.count:(c.cond?'：'+c.cond:''))+'）：')；walkPort Body d+1｜
1496｜Branch／Choice｜push(d, Branch?'分流（'+BRANCH_MODE 文字+'）':'讓玩家選一支')+'：'；i<n.arms：push(d+1,'第 '+(i+1)+' 支：')，walkPort 'Arm'+i d+2｜
1497｜walk｜最後 `walkPort(n,'After',d,seen)`｜After 與本節點同縮排
1499｜en｜Energy 節點排序：G.entry 的排最前｜
1500｜Energy｜g=Gate 連線存在則 `content(n.ports.Gate).cond||'？'`｜
1501｜Energy｜push(0,'<b>'+(mana 名稱以「、」連接，無則'？')+' 能量</b>'+(g?'（需要：'+g+'）':''))；全域刻印非空 push(1,'全域：'+modTxt 以「、」連接)；`walkPort(n,'Out',1,new Set([n.id]))`｜
1502｜Define｜push(0,'<b>定義「'+(n.name||'？')+'」</b>')；walkPort Body 縮排 1｜
1503｜describe｜無行回傳 `<div class="note">（還沒有內容）</div>`｜

## JSON 匯出入（1505–1531）
1507｜toDoc()｜`{FormatVersion:1,Graph:{FormatVersion:1,EditorFloating:G.floats||[],Form:G.form,EntryNodeId:G.entry||0,NextNodeId:G.nextId,MaxEnergyTotems:MAX_ENERGY,Nodes:[…]},Contents:{…}}`｜對應 C++ FSpellGraphDocSaveData
1508｜Nodes 欄位｜`Id,Kind,Structure,ManaTypes:n.mana||[],Name:n.name||'',IfTrigger:n.trigger||'WhileTrue',RepeatMode:n.mode||'Count',RepeatCount:n.count||1,BranchMode:n.bmode||'Random',BranchArms:n.arms||2`｜預設值
1509｜Links｜`Object.entries(n.ports)` 依 Port 名稱字典序排序，`{Port,Child}`｜
1510｜Contents｜只輸出 `node(+id)` 存在者；mm(ms)=`{Id:m.id,Option:m.opt||'',Points:m.points||0}` 並在 gx 為整數時加 `GridX,GridY`｜
1511｜Contents 項｜`NodeId:+id,CondText:c.cond||'',CondExprJson:c.cx?JSON.stringify(c.cx):''`｜
1512｜Actions｜`MergedId`（actDef 有 opts 才填 a.id，否則 ''）,`Option:a.opt||''`,`Param:a.p||''`,`DestExprJson`,`ValueExprJson`,`EntityExprJson`（各自有值才 stringify，否則 ''）,`LegacyActionId`（actDef 無 opts 才填 a.id）,`Mods:mm(a.mods)`｜
1513｜GlobalMods｜`mm(c.mods)`｜
1515｜normalize(Gx,Cx)｜`Gx.floats=Gx.floats||[]; Gx.nextFid=Gx.nextFid||1`；每個 content：有 cond 無 cx 則 `c.cx={k:'txt',v:c.cond}`；`c.mods=c.mods||[]`；每個 action `a.mods=a.mods||[]`｜補預設
1516｜fromDoc(d)｜g=d.Graph；ng=fresh()；`ng.form=g.Form||'Instant'`；`ng.floats=g.EditorFloating||[]`；`ng.nextFid=floats 的 max(id+1) 起始 1`；`ng.entry=g.EntryNodeId||null`；`ng.nextId=g.NextNodeId||1`｜
1519｜fromDoc 節點｜n={id,kind,structure:s.Structure||null,x:0,y:0,ports:{}}；Links 轉 ports；Energy 設 mana；Define 設 name；If 設 trigger；Repeat 設 mode、count；Branch／Choice 設 arms、bmode；`ng.nextId=max(ng.nextId,n.id+1)`｜
1525｜fromDoc 內容｜`cond:s.CondText||''`；cx 用 try/JSON.parse，失敗為 null；actions 的 `id:a.MergedId||a.LegacyActionId`，`opt:a.Option||null`，`p:a.Param||''`，dest／val／ent 同樣 try-parse，mods 轉 `{id,opt:Option||null,points}` 並在 GridX 為整數時加 gx、gy｜
1527｜fromDoc 全域修飾｜`mods:(s.GlobalMods||[]).map(m=>({id:m.Id,opt:m.Option||null,points:m.Points}))`（不還原 gx、gy）｜
1528｜fromDoc｜`normalize(ng,nc)`｜
1529｜fromDoc 排版｜找出不是任何節點子的根節點，依序 `x=80+i*520`，`y=60`｜根節點水平間距 520
1530｜fromDoc｜`G=ng; C=nc; groups[cur].G=G; groups[cur].C=C; sel=null`｜

## 範例、儲存、切換（1532–1561）
1533｜addRaw(kind,structure)｜n={id:G.nextId++,kind,structure:structure||null,x:0,y:0,ports:{}}；Energy 設 `mana=[]`；If 設 `trigger='WhileTrue'`；push 並回傳｜
1534｜sample()｜`G=fresh(); C={}`；`groups[cur].name='範例：血量低時的反擊'`｜載入範例
1536｜sample｜Energy e：x=80,y=60,mana=['mo_fa'],`G.entry=e.id`,`G.baseMp=20`｜
1537｜sample｜Require rq：cx=`{k:'cmp',a:{k:'attr',e:{k:'selfent'},name:'血量'},op:'>',b:{k:'const',v:100}}`；cond=exprText(cx)｜條件：自身血量>100
1538｜sample｜If iff：cx=`{k:'cmp',a:{k:'attr',e:{k:'nearest',r:10,i:0},name:'血量'},op:'<',b:{k:'const',v:50}}`｜條件：最近（半徑10、第0個）血量<50
1539｜sample｜ex1：actions=`[{id:'act_technique',opt:'sword',mods:[{id:'white_dmg',opt:null,points:3}]}]`｜
1540｜sample｜ex2：`[{id:'act_area',opt:'fan',mods:[{id:'attach_element',opt:'火',points:2}]}]`｜
1541｜sample｜ex3：`[{id:'act_dash',opt:null,mods:[]}]`｜
1542｜sample｜連線：`e.ports.Gate=rq.id; e.ports.Out=iff.id; iff.ports.Then=ex1.id; iff.ports.Else=ex2.id; iff.ports.After=ex3.id`｜
1543｜sample｜`sel=e.id`；`#name`.value=名稱；`undoS=[]; redoS=[]; resetView(); commit(); dirty=false; refresh()`｜
1545｜save()｜errs=validate() 中 sev==='e' 的 msg；名稱 trim 為空則 `errs.unshift('技能整構名稱必填')`｜
1548｜save｜有錯誤：`await dialog('⚠ 儲存失敗','<div>'+errs.map(e=>'• '+e).join('<br>')+'</div>',[['關閉',null]])`，回傳 false｜
1549｜save｜`groups[cur].savedAt=Date.now(); dirty=false`｜
1550｜save｜`localStorage.setItem('proto-groups',JSON.stringify(groups.map(g=>({name,G,C,savedAt}))))`，try/catch 忽略錯誤｜儲存鍵 proto-groups
1551｜save｜`refresh(); toast('✓ 槽位 '+(cur+1)+'「'+name+'」已存'); return true`｜
1553｜reloadFromStorage(i)｜讀 proto-groups；s[i].G 存在則還原 G、C（缺則 {}）、`normalize`、name（缺則 ''）並 return；失敗或不存在則 `G=fresh(); C={}; name=''`｜捨棄變更
1554｜switchGroup(i)｜i===cur 則 return｜
1556｜switchGroup｜dirty：`dialog('尚未儲存','目前這組有未儲存的變更。',[['儲存並切換','save'],['捨棄變更並切換','drop'],['取消',null]])`；null 則 return；'save' 且 save 失敗則 return；'drop' 則 `reloadFromStorage(cur)`｜
1557｜switchGroup｜`cur=i; G=…; C=…; sel=null; undoS=[snap()]; redoS=[]; dirty=false`；`#name`.value；`resetView()`；`silentIssues=true; refresh(); silentIssues=false`｜切換時不彈問題提示
1559｜alignName()｜`#name` width 先設 '218px'；r=rect；若 `r.left>0` 以 important 設 `width=Math.max(120,272-r.left)+'px'`｜名稱輸入框右緣對齊 x=272，最小寬 120
1560｜alignName 綁定｜window `load`、`resize`｜
1561｜renderDots()｜`#dots` 清空；每個 group 建 button class `'gdot'+(i===cur?' on':'')`，`title='技能組 '+(i+1)+(g.name?'：'+g.name:'')`，onclick→`switchGroup(i)`｜技能組點

## 綁定（1562–1592）
1563｜#undo.onclick｜undoS.length>1：`redoS.push(undoS.pop()); restore(undoS[undoS.length-1])`；否則 `toast('沒有更早的步驟')`｜
1564｜#redo.onclick｜redoS 非空：`s=redoS.pop(); undoS.push(s); restore(s)`；否則 `toast('沒有可重做的步驟')`｜
1565｜#sample.onclick｜`sample`｜
1566｜#name.oninput｜`groups[cur].name=值; dirty=true; renderStat()`｜
1567｜#save.onclick｜`save`｜
1568｜NAME_A｜`['蒼','赤','玄','霜','雷','焰','星','月','風','影','潮','曜','霧','煌','寂','翠','銀','紫電','白羽','夜','朔','炎','凜','幽','天']`｜隨機名第一段（25 項）
1569｜NAME_B｜`['月','星','牙','翼','淵','嵐','火','雪','鋒','夢','塵','輪','雨','光','灰','刃','潮','烙','鳴','環']`｜第二段（20 項）
1570｜NAME_C｜`['斬','訣','陣','咒','擊','舞','歌','劫','印','引','葬','弧','祭','域','閃','絕','式','願']`｜第三段（18 項）
1571｜randName()｜`r(NAME_A)+r(NAME_B)+r(NAME_C)`，r 為均勻隨機取一｜
1572｜#dice.onclick｜無限迴圈：names=`[...new Set(Array.from({length:12},randName))].slice(0,5)`｜抽 12 個去重後取前 5 個
1574｜dice 對話框｜`dialog('🎲 隨機名字','<div>點一個名字採用，也可以再抽一次，或自己填寫。</div>', names.map(n=>[n,n]).concat([['再抽一次','again'],['取消',null]]))`｜
1575｜dice｜'again' 則 continue；有值則 `groups[cur].name=r; #name.value=r; dirty=true; renderStat()`；之後 return｜
1577｜#back.onclick｜非 dirty：`toast('原型：沒有上一層可返回')` 並 return｜
1578｜back｜`dialog('離開編輯器','有未儲存的變更。',[['儲存並離開','save'],['捨棄變更','drop'],['取消',null]])`；'save' 則 `await save()`；'drop' 則 `reloadFromStorage(cur); G=…; C=…; dirty=false; sel=null; undoS=[snap()]; #name.value=…; refresh(); toast('已捨棄變更')`｜
1579｜#gear.onclick｜`dialog('編輯器設定', '<div class="row"><label style="min-width:0"><input type="checkbox" id="sGrid"'+(settings.grid?' checked':'')+'> 顯示格線</label></div><div class="row"><label>玩家等級</label><input type="number" id="sLv" min="1" max="100" value="'+settings.level+'"></div>', [['關閉','ok']])`｜設定對話框：格線、玩家等級 1～100
1580｜document change｜`#sGrid`：`settings.grid=checked; wrap.classList.toggle('grid',settings.grid)`；`#sLv`：`settings.level=Math.min(100,Math.max(1,Math.floor(+值)||1)); renderPalette()`｜
1581｜#jsonBtn.onclick｜o=`!#jsonbox.classList.contains('open')`；`#jsonbox` 與 `#jsonBtn` 的 `open`／`on` 依 o 切換｜
1582｜#exp.onclick｜t=`JSON.stringify(toDoc(),null,2)`；`#json`.value=t；`navigator.clipboard.writeText(t)` 成功 `toast('已複製 JSON')`，失敗 `toast('JSON 在框內')`｜縮排 2 格
1583｜#jsonApply.onclick｜`fromDoc(JSON.parse(#json.value)); commit(); toast('已匯入')`；例外 `toast('JSON 讀不了：'+e.message)`｜
1584｜keydown｜目標為 input／textarea／select 則忽略｜快捷鍵
1586｜keydown｜`ctrlKey&&key==='z'`：`preventDefault(); #undo.click()`｜Ctrl+Z 復原
1587｜keydown｜`ctrlKey&&(key==='y'||(shiftKey&&key==='Z'))`：`preventDefault(); #redo.click()`｜Ctrl+Y 或 Ctrl+Shift+Z 重做
1589｜FORMS｜`[['Instant','瞬發（立刻結算，MP ×0.8）'],['Declare','宣告（有反應窗口，MP ×1.0）'],['Passive','被動（持續生效，MP ×1.5）']]`｜形態與 MP 倍率
1590｜renderForm()｜`#formSel` 清空；e=`iconSel(FORMS,G.form,v=>{G.form=v;commit();},'form',k=>'form:'+k,()=>'')`；`e.dataset.tip='形態：'+(對應文字或 FORMS[0] 文字)+'（點擊切換）'`；加入；`alignForm()`｜
1591｜alignForm()｜f=`#formSel`,d=`#dice`,m=`#tmid` 任一缺則 return；top=`#top` rect；a=dice 右緣；b=tmid 左緣；w=f 寬 `||34`；`f.style.left=Math.round((a+b)/2-w/2-top.left)+'px'`｜形態選單置中於骰子右緣與 tmid 左緣之間
1592｜alignForm 綁定｜window `resize`、`load`｜
1593｜refresh()｜`renderForm()`；`#undo.disabled=undoS.length<=1`；`#redo.disabled=!redoS.length`；`render(); applyLayout(); renderProps(); renderDots(); renderPalette()`｜全面重繪
1597｜init()｜IIFE；讀 localStorage `proto-groups`，每個 g 有 G 且 groups[i] 存在則 `groups[i]={name:g.name||'',G:g.G,C:g.C||{},savedAt:g.savedAt}`，並 `normalize(groups[i].G,groups[i].C)`；try/catch 忽略｜啟動載入
1599｜init｜`cur=0; G=groups[0].G; C=groups[0].C; resetView()`｜
1600｜init｜`silentIssues=true`；G.nodes 為空則 `sample()`，否則 `#name`.value=groups[0].name、`undoS=[snap()]`、`dirty=false`、`refresh()`；`silentIssues=false`｜
1602｜</script>｜腳本結束｜
1603｜</body>｜
1604｜</html>｜

## 本段讀完確認
- 讀取起訖：第 1351 行至第 1604 行（最後一行 `</html>`），共 254 行。
- 讀取區段：1351–1410、1411–1470、1471–1530、1531–1604（Read 工具，每段 60～74 行）。
- 超過 1800 字元的行：用 awk 檢查 1351–1604，沒有任何一行超過 1800 字元，所以不需要 fold 分段。
- 空行：1388、1405 後註解行、1481 等空行或純註解行未列條目；1353 起的註解行（1389、1405、1486、1505、1532、1562）僅為分節標題。
- 不確定或需對照他處的條目：
  1. 1463 `mpRows()` 在本段內沒有被呼叫，可能在別段使用或是殘留。
  2. 1399 提示中修飾點數前綴 '+' 的條件（`d.restr?'':'+'`）與 1378 調色盤（`m.restr?'+':''`）相反，照原文抄錄，意義待對照資料。
  3. 1473 與 1476 中 `SVG()` 內的路徑原文為 `M8 12.500l3 3 5-6`（含 `12.500`），照抄。
  4. `iconSel`、`iconEl`、`slotEl`、`condSlot`、`dragStart`、`startMove`、`clickAdd`、`dialog`、`toast`、`validate`、`commit`、`restore`、`snap` 等函式定義在本段之外（1351 之前），行為只依呼叫處記錄。
