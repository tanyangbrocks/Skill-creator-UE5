# spec-P3：原型 index.html 第 541–800 行規格（UI-REF-P3）

來源：C:\SkillCreatorUE5\_split\docs\網頁原型\index.html。格式：行號｜元素或函式｜屬性或行為＝值｜意義。數值與字串照原文。

## 一、HTML 結構（541–568）

541｜span#tright｜子元素依序：button#sample 文字「範例」；button#gear title="設定" 文字「⚙」｜右上工具區
542｜span#status｜空｜狀態文字
543｜span#crumb class="crumb"｜空｜麵包屑
544｜結尾 </div>｜關閉上方列（開頭在 541 之前）｜
545｜div#main｜開啟｜主區
546｜div#left > div#lscroll｜開啟，兩層｜左側欄（可捲動）
547｜div.tabs > div#sw.sw｜子元素依序：i.knob（空）；button#tabTotem class="on" 文字「圖騰」；button#tabEng 文字「刻印」｜圖騰／刻印分頁切換（滑動旋鈕）
548｜div#plist｜空；其後 </div></div> 先關 #sw 的外層 .tabs 之後的 #lscroll（結構：.tabs 已在 547 關閉；548 的兩個 </div> 關閉 #plist 與 #lscroll）｜調色盤清單容器
549｜div#chips class="chips"｜空｜晶片列（在 #lscroll 外、#left 內）
550｜</div>｜關閉 #left｜
551｜div#wrap｜開啟｜畫布外框
552｜canvas#embers｜空｜餘燼特效畫布
553｜div#view｜子元素依序：svg#links；svg#rings｜縮放平移容器；連線層與環層
554｜button#reset 文字「⌖ 重置視角」；span#zoomLbl｜空｜重置視角鈕與縮放比例標籤
555｜空白行｜｜
556｜div#trash title="把節點拖到這裡：刪除整串；長按 0.8 秒：清空全部" 文字「🗑」｜垃圾桶；拖入刪除整串，長按 0.8 秒清空全部
557｜</div>｜關閉 #wrap｜
558｜</div>｜關閉 #main｜
559｜div#right｜開啟（縮排多一格）｜右側欄
560｜空白行｜｜
561｜div#stat｜空｜狀態區
562｜div.sumhd｜子元素：h4 文字「技能整構摘要」；button#jsonBtn class="jbtn" data-tip="JSON（匯出／匯入）"，內含 svg viewBox="0 0 24 24"，path d="M8 4H5v16h3M16 4h3v16h-3M10 9l4 6M14 9l-4 6"｜摘要標題列與 JSON 按鈕；其後同行 div#summary（空）｜摘要內容
563｜div#jsonbox > div.jin > textarea#json spellcheck="false"｜textarea 空｜JSON 輸入框
564｜div.row｜子元素：button#exp 文字「匯出」；button#jsonApply 文字「套用上面的 JSON」；其後 </div></div> 關閉 .row 之外的 .jin 與 #jsonbox｜匯出與套用
565｜button#save 文字「儲存技能整構」｜儲存
566｜</div>｜關閉 #right｜
567｜</div>｜關閉外層（#main 之上層容器）｜
568｜div#msgs｜空｜訊息吐司容器
569｜<script>｜開始腳本｜

## 二、第 570 行：DATA 常數（一行；已完整讀到結尾 `]]};`）

570｜const DATA｜物件含 actions、flow、mods、mana 四個鍵｜資料表。以下逐項列出。

### 570 actions（共 20 筆，括號內為 id｜名稱｜ap｜lv｜選項）
570｜act_summon 召喚｜無頂層 ap/lv｜opts：minion 精靈 ap15 lv30；turret 砲台 ap18 lv30；guardian 護衛 ap14 lv30；weapon 武器 ap16 lv30；building 建築 ap22 lv30；vehicle 載具 ap20 lv30
570｜act_area 範圍衝擊｜opts：fan 扇形衝擊 ap6 lv1；around 周身衝擊 ap8 lv1；distant 遠距圓形衝擊 ap10 lv1；beam 射線衝擊 ap8 lv1
570｜act_projectile 投射物｜opts：energy 能量投射 ap10 lv1；physical 實物投射 ap12 lv1
570｜act_technique 戰技發動｜opts：sword 劍技（需持劍） ap8 lv1；punch 打擊（原拳擊） ap6 lv1
570｜act_technique_shield 盾防發動｜ap7 lv1
570｜act_passive_continuous 持續偵測發動｜ap3 lv1
570｜act_passive_switch 開關切換發動｜ap4 lv1
570｜act_morph_speed 加速形態發動｜ap10 lv20
570｜act_morph_flight 飛行形態發動｜ap15 lv20
570｜act_morph_invisible 隱身形態發動｜ap15 lv20
570｜act_morph_strengthen 強化形態發動｜ap12 lv20
570｜act_morph_possession 附體形態發動｜ap20 lv20
570｜act_dash 衝刺｜ap8 lv20
570｜act_teleport 瞬移｜ap15 lv20
570｜act_dodge 閃避翻滾｜ap10 lv20
570｜act_portal 傳送門建立｜ap18 lv20
570｜act_domain_barrier 結界領域發動｜ap20 lv50
570｜act_domain_terrain 地形改造發動｜ap25 lv50
570｜act_domain_weather 天候操控發動｜ap30 lv50

### 570 flow（共 10 筆；全部 flow:true）
570｜flow_setvar 設定變數｜ph「變數名稱」｜ap0 lv1
570｜flow_setprop 設定實體屬性｜無 ph｜opts：hp 血量 ap0 lv1；x 座標 X ap0 lv1；y 座標 Y ap0 lv1；z 座標 Z ap0 lv1｜頂層 ap0 lv1
570｜flow_wait 等待｜ph「秒數」｜ap0 lv1
570｜flow_broadcast 廣播｜ph「訊號名稱」｜ap0 lv1
570｜flow_anchor 設錨點｜ph「錨點名稱」｜ap0 lv1
570｜flow_rewind 回溯｜ph「錨點名稱」｜ap0 lv1
570｜flow_end 終止技能整構｜無 ph｜ap0 lv1
570｜flow_loopctl 跳出／繼續｜opts：break 跳出 ap0 lv1；continue 繼續 ap0 lv1｜頂層 ap0 lv1
570｜flow_call 呼叫定義圖騰｜無 ph｜ap0 lv1
570｜flow_cast 施放其他技能整構｜ph「技能名稱」｜ap0 lv1

### 570 mods（欄位：id｜名稱｜group｜ap｜restr）
白（傷害）restr=false：white_dmg 傷害增幅 ap2；white_pen 穿透 ap2；white_fixed 固定傷害 ap2；white_crit 暴擊機率 ap3；white_multi_hit 連續傷害 ap4；white_ignore_def 無視防禦 ap5；white_ignore_res 無視抗性 ap5
橙（控制）restr=false：orange_push 擊退 ap3；orange_slow 減速 ap3；orange_pull 牽引 ap3；orange_levitate 浮力 ap4；orange_pos_swap 位置交換 ap6；orange_rand_tp 隨機傳送 ap5；orange_reflect_atk 反射攻擊 ap6；orange_charm 操控 ap8
藍（改造）restr=false：blue_multi 多段發動 ap5；blue_chargeable 可儲存式 ap5；blue_no_interrupt 不可打斷 ap4；blue_quick_cancel 快速取消 ap2；blue_track_trail 軌跡記錄 ap4；blue_track_replay 軌跡回播 ap6
紅（侵略）restr=false：red_combo_break 斷招 ap4；red_sense_deprive 感官剝奪 ap5；red_stack_amplify 狀態疊加強化 ap3；red_effect_steal 效果劫奪 ap6；red_target_replace 目標替代 ap7；red_dot 持續傷害 ap3；red_ability_seal 能力封印 ap7；red_ability_copy 能力複製 ap8；red_ability_steal 能力奪取 ap10
綠（輔助）restr=false：green_shield 護盾值 ap3；green_heal 回復效果 ap2；green_death_replace 死亡替代 ap8；green_dmg_to_heal 傷害轉治療 ap6；green_observe 觀測強化 ap2；green_evasion 閃避強化 ap4；green_lifesteal 吸血 ap5；green_reflect 反彈 ap6；green_tracking 追蹤 ap5；green_mark 附加標記 ap3
紫（額外操作）restr=false：purple_rhythm 節奏輸入加強 ap4；purple_puzzle 謎題挑戰 ap6；purple_bullet_ctrl 子彈操控 ap7；purple_fps 第一人稱射擊 ap8
黃（限制）restr=true：yellow_cd 冷卻限制 ap5；yellow_mp MP消耗限制 ap5；yellow_range 射程限制 ap4；yellow_hp_cost HP代價 ap8；yellow_negative_cost 負面代價 ap7
紅（侵略）有選項，頂層 ap0 restr=false：
- attach_status 附加狀態 opts（v=name，lv 皆 1）：暈眩 ap4；燒傷 ap3；流血 ap3；石化 ap6；恐懼 ap5；麻痺 ap5；結凍 ap4；即死 ap8；霸體 ap7；無敵 ap10
- attach_element 附加元素 opts（lv 皆 1）：金 ap4；木 ap4；水 ap4；火 ap4；土 ap4；冰 ap5；風 ap5；光 ap6；暗 ap6；雷 ap6；毒 ap5
- attach_law 附加法則 opts：時間 ap15 lv50；空間 ap15 lv50；造化 ap15 lv50；因果 ap15 lv50；輪迴 ap20 lv65；生死 ap20 lv65；靈魂 ap20 lv65；陰陽 ap20 lv65；極點 ap25 lv80；無量 ap25 lv80；創造 ap25 lv80；次元 ap25 lv80；世界 ap30 lv100；混沌 ap30 lv100

### 570 mana（18 筆，[key, 名稱]）
wu_dao 武道；xian_dao 仙道；fa_dao 法道；yi_dao 意道；hun_dao 魂道；gui_dao 詭道；mo_fa 魔法；yao_li 妖力；ao_shu 奧術；shen_sheng 神聖力；yuan_neng 源能；xing_neng 星能；ji_neng 技能；zhi_ye 職業；chao_neng 超能；shen_li 神力；gai_nian 概念；xun_neng 尋能

## 三、JS 常數與型別系統（571–620）

571｜註解｜「常數（與 C++ SpellGraph.h 一致）」｜
572｜NW, MAINX｜NW=260, MAINX=46｜節點寬度預設 260；主流程 X 46
573｜wOf(n)｜取 '#view .node[data-id="'+n.id+'"]'，找不到再取 '.node[data-id="'+n.id+'"]'；有元素回 offsetWidth，否則 NW｜節點實際寬度
574｜MAX_ENERGY=3, MAX_MANA_PER_ENERGY=3, MANA_TYPE_LIMIT=3, MIN_ARMS=2, MAX_ARMS=8｜上限常數
575｜STRUCT_NAME｜If 如果；Repeat 重複；Branch 分流；Execute 執行；Choice 選擇；Require 使用條件｜結構名稱
576｜PORT_LABEL｜Out 輸出；Gate 門檻；Body 每次；Then 成立；Else 不成立；After 之後｜埠標籤
577｜IF_TRIGGER｜WhileTrue 條件成立時；RisingEdge 條件剛成立；FallingEdge 條件剛結束；FirstTrue 條件首次成立｜如果的觸發方式
578｜REPEAT_MODE｜Count 次數；While 條件成立時；Until 直到條件；ForEachNearby 對每個附近敵人｜重複模式
579｜BRANCH_MODE｜Random 隨機；Sequential 依序輪流；OddEven 奇偶輪流｜分流模式
580–583｜TOTEM_ITEMS｜Energy 能量圖騰「入口；選 MP 類型」；Define 定義圖騰「可重用片段」；If 如果「成立／不成立」；Repeat 重複「次數、條件、對附近每個」；Branch 分流「隨機、輪流、單雙」；Execute 執行「放動作刻印」；Choice 選擇「玩家選一支」；Require 使用條件「接在門檻埠」｜圖騰調色盤項（[key,名稱,說明]）
584｜manaName(k)｜在 DATA.mana 找 m[0]===k，找不到用 [k,k]，回 [1]｜MP 顯示名
585｜actDef(id)｜先找 DATA.actions，再找 DATA.flow｜取動作定義
586｜ATTRS｜['血量','最大血量','魔力','攻擊力','防禦力','移動速度','位置','面向']；VEC_ATTRS=['位置','面向']；CMP_OPS=['<','≤','=','≥','>','≠']；MATH_OPS=['＋','－','×','÷']｜屬性與運算符
587–592｜CALC（運算刻印清單，[id,名稱,型別,建立函式]）｜cmp 比較 b ()=>({k:'cmp',a:null,op:'<',b:null})；logic 邏輯運算 b ()=>({k:'and',a:null,b:null})；hurt 本幀受到傷害 b ({k:'hurt'})；st 狀態剛施加／解除 b ({k:'st',on:'施加',name:''})；eattr 實體屬性 n ({k:'attr',e:{k:'selfent'},name:'血量'})；bin 四則運算 m ({k:'bin',op:'＋',a:null,b:null})；dist 距離 n ({k:'dist',a:null,b:null})；comp 座標分量 n ({k:'comp',c:'x',s:null})；var 取變數 n ({k:'var',name:''})；nen 附近敵人數量 n ({k:'near',what:'敵人',r:5})；npr 附近投射物數量 n ({k:'near',what:'投射物',r:5})｜註解：型別 b 條件／n 數值
593｜CALC_TODO｜['列表取值']｜待做項
594–595｜CALC.push｜coord 座標 v ({k:'coord',x:null,y:null,z:null})；epos 實體位置 v ({k:'epos',e:null})；ent 實體對象 e ({k:'selfent'})｜追加
596｜TYN｜b 條件；n 數值；v 座標；e 實體；m 數值／座標｜型別名
597｜註解｜型別系統：運算式結果型別、插槽可接受型別（含自動轉換：實體→座標、數值→條件、條件→數值）｜
598｜ACC｜b:['b','n','m']；n:['n','b','m']；v:['v','e','m']；e:['e']；m:['n','b','v','e','m']｜插槽型別可接受的結果型別
599｜accepts(slot,t)｜t==null 或 (ACC[slot]||[]).includes(t) 為真｜是否接受
600｜asVal(t)｜t==='b'→'n'；t==='e'→'v'；其他原樣｜當運算元的型別（註解：當運算元用時的型別）
601–608｜typeOf(x)｜x 空回 null；先 fixAttr(x)；k==='attr'：名稱屬於 VEC_ATTRS 回 'v' 否則 'n'。switch：cmp/and/or/xor/not/hurt/st/txt→'b'；const/var/near/dist/comp→'n'；coord/epos/vop→'v'；selfent/nearest→'e'；bin：a=asVal(typeOf(x.a))、b=asVal(typeOf(x.b))、o=x.op。a、b 皆有：n&n→'n'；v&v→（o 為＋或－）'v' 否則 'x'；v&n→（o 為×或÷）'v' 否則 'x'；n&v→（o 為×）'v' 否則 'x'。否則若 a 或 b 為 v：((a==='v'&&b==null&&o 為＋或－)||(b==='v'&&a==null&&o 為＋或－))→'v'；否則（o==='×'&&(a==='v'||b==='v')）→'v' 否則 null。否則 a==='n'&&b==null→（＋或－）'n' 否則 null；b==='n'&&a==null→同；其餘 null。預設 null｜'x' 表示不合理組合
609｜SLOTKEYS｜cmp:[['a','m'],['b','m']]；and/or/xor:[['a','b'],['b','b']]；not:[['a','b']]；bin:[['a','m'],['b','m']]；coord:[['x','n'],['y','n'],['z','n']]；epos:[['e','e']]；vop:[['a','v'],['b','v']]；dist:[['a','v'],['b','v']]；comp:[['s','v']]；attr:[['e','e']]｜各運算式的子插槽與型別
610–614｜typeProblems(x,slot,out)｜out 預設 []；x 空回 out；t=typeOf(x)；t==='x' 時推入「四則運算 」+exprText(x)+「 的組合不合理（座標只能加減座標、乘除數值）」；否則 t 有值且不被 slot 接受時推入「「」+exprText(x)+「」算出的是」+TYN[t]+「，這格要放」+TYN[slot]；x.k==='cmp'：a、b=asVal(typeOf)；a&&b&&a!==b&&a!=='m'&&b!=='m' 推入「比較的兩邊型別不同：」+exprText(x)；否則 a==='v' 且 '<≤≥>' 含 x.op 推入「座標只能比「＝」「≠」：」+exprText(x)；再遞迴 SLOTKEYS[x.k] 各子插槽｜型別檢查訊息
615｜fixAttr(x)｜x.k==='attr' 且無 x.e：x.e = (x.who==='敵人') ? {k:'nearest',r:10,i:0} : {k:'selfent'}；delete x.who｜舊資料升級
616–620｜exprText(x)｜fixAttr；空回 '？'。cmp: a+' '+op+' '+b；and:'（a 且 b）'；or:'（a 或 b）'；xor:'（a 互斥或 b）'；not:'非（a）'；hurt:'本幀受到傷害'；st:'狀態「'+(name||'？')+'」剛'+on；const:String(v)；attr:e+'的'+name；coord:'座標（x, y, z）'；epos:e+'的位置'；vop:'（a op b）'；dist:'距離（a, b）'；comp:s+' 的 '+c+' 分量'；selfent:'自己'；nearest:'第 '+(i+1)+' 近的敵人（半徑 '+r+'）'；var:'變數「'+(name||'？')+'」'；near:'附近'+what+'數量（半徑 '+r+'）'；bin:'（a op b）'；txt:v||'？'；預設 '？'｜運算式轉文字
621｜hasHole(x)｜x 空回 true；否則 ['a','b','x','y','z','e','s'] 中任一 k 若 k in x 且 hasHole(x[k]) 則 true｜是否有空插槽

## 四、運算插槽 UI（622–653）

622–626｜slotEl(holder,key,type,after)｜x=holder[key]；set=v=>{holder[key]=v; after();}。rt=(type==='m'&&x)?asVal(typeOf(x)):null。w=h('span','xs '+(rt==='n'||rt==='v'?rt:type)+(x?'':' empty'))；w._fill=set；w._type=type。li(key,tip)=iconEl(key,'ic xs2') 並 dataset.tip=tip｜建立插槽元素
626｜x 為空時｜e=iconEl('plus','ic sel xs2')，dataset.tip='＋ '+TYN[type]+'…'；click：stopPropagation；若 pickEl 存在則 closePick() 並返回；否則 openPick(e, CALC 篩選 accepts(type,d[2]) 且非（type==='m'&&d[2]==='b'），排序：(q[2]===type||q[2]==='m')-(p[2]===type||p[2]==='m')，映射 {v:d[0], label:d[1].replace(/（.*/,''), sub:(d[2]===type||d[2]==='m')?'':'自動轉換', icon:iconEl('calc:'+d[0],'mi')}, '', v=>{ d=CALC.find(z=>z[0]===v); if(d) set(d[3]()); })。type 為 'n' 或 'm' 時另建 numC('','',null,v=>{ if(v!=='') set({k:'const',v:+v||0}); })，placeholder='數字'，dataset.tip='直接填數字，或把運算刻印拖進來'，加入 w；否則 w.appendChild(e)。回 ctl(w)｜空插槽：加號選單與數字輸入
627｜sub(k,tp)｜slotEl(x,k,tp,after)；ed=fn=>v=>{fn(v); after();}｜
628｜nm(val,ph,fn)｜txtC(val,ph,ed(fn))，加 class 'xin'｜文字輸入
629｜ops(list,names,pre)｜list.map(o=>[o,names[o]+'（'+o+'）'])｜選項標籤
630｜CN｜'<'小於；'≤'小於等於；'='等於；'≥'大於等於；'>'大於；'≠'不等於。MN：'＋'加；'－'減；'×'乘；'÷'除｜
631–651｜switch(x.k)｜
632｜case cmp｜w.append(sub('a','m'), iconSel(ops(CMP_OPS,CN),x.op,ed(v=>x.op=v),'xs2',k=>'cmp:'+k), sub('b','m'))｜
633–635｜case and/or/xor/not｜LG=[['and','且（兩個都成立）'],['or','或（任一個成立）'],['xor','互斥或（只有一個成立）'],['not','非（反過來）']]；op=iconSel(LG,x.k,ed(v=>{ 若 v==='not' 則 delete x.b；否則若無 'b' 則 x.b=null；x.k=v }),'xs2',k=>'calc:'+k)；op.dataset.tip='邏輯運算：'+(LG.find(z=>z[0]===x.k)||[0,''])[1].replace(/（.*/,'')；x.k==='not'：w.append(op,sub('a','b'))；否則 v=h('span','xv')，v.append(sub('a','b'),op,sub('b','b'))，w.appendChild(v)｜
636｜case hurt｜w.appendChild(li('calc:hurt','本幀受到傷害'))｜
637｜case st｜w.append(li('calc:st','狀態剛施加／解除'), nm(x.name,'狀態名稱',v=>x.name=v), iconSel([['施加','剛施加'],['解除','剛解除']],x.on,ed(v=>x.on=v),'xs2',k=>'st:'+k))｜
638｜case const｜e=numC(x.v,'',null,ed(v=>x.v=+v||0))｜
639｜case attr｜fixAttr(x)；w.append(sub('e','e'), iconSel(ATTRS.map(a=>[a,a]),x.name,ed(v=>x.name=v),'xs2',k=>'attr:'+k))｜
640｜case var｜w.append(li('calc:var','變數'), nm(x.name,'變數名稱',v=>x.name=v))｜
641｜case near｜w.append(li(x.what==='敵人'?'calc:nen':'calc:npr','附近'+x.what+'數量'), li('radius','半徑'), numC(x.r,0,null,ed(v=>x.r=+v||0)))｜
642｜case coord｜v=h('span','xv')；v.append(li('calc:coord','座標（x、y、z）'),sub('x','n'),sub('y','n'),sub('z','n'))｜
643｜case epos｜w.append(li('calc:epos','實體位置'),sub('e','e'))｜
644｜case vop｜w.append(sub('a','v'), iconSel(ops(['＋','－'],MN),x.op,ed(v=>x.op=v),'xs2',k=>'op:'+k), sub('b','v'))｜
645–647｜case selfent/nearest｜EN=[['selfent','自己'],['nearest','最近敵人（第幾近、半徑）']]；iconSel 切換：選 nearest 則 x.k='nearest', x.r=10, x.i=0；否則 x.k='selfent'，delete x.r, x.i；圖示 k=>'calc:'+(k==='selfent'?'selfent':'nearest')。x.k==='nearest' 時另加 numC(x.i+1,1,null,ed(v=>x.i=Math.max(0,(+v||1)-1))), li('radius','半徑'), numC(x.r,0,null,ed(v=>x.r=+v||0))｜
648｜case bin｜w.append(sub('a','m'), iconSel(ops(MATH_OPS,MN),x.op,ed(v=>x.op=v),'xs2',k=>'op:'+k), sub('b','m'))｜
649｜case dist｜w.append(sub('a','v'), li('calc:dist','距離'), sub('b','v'))｜
650｜case comp｜w.append(li('calc:comp','座標分量'), iconSel([['x','x 分量'],['y','y 分量'],['z','z 分量']],x.c,ed(v=>x.c=v),'xs2',k=>'comp:'+k), sub('s','v'))｜
651｜case txt｜w.appendChild(nm(x.v,'條件文字',v=>x.v=v))｜
652｜結尾｜w.appendChild(btnC('✕',()=>set(null)))；回 ctl(w)｜每個已填插槽尾端的清除鈕
653｜condSlot(c,type)｜slotEl(c,'cx',type,()=>{ c.cond=c.cx?exprText(c.cx):''; commit(); })｜條件插槽，改動後同步文字並 commit

## 五、狀態、undo、訊息（655–683）

655｜lastActIdx(c,from)｜i=from==null?c.actions.length-1:from；當 i>=0 且 actDef(c.actions[i].id).flow 為真則 i--；回 i｜找最後一個非流程動作
656｜modDef(id)｜DATA.mods.find(m=>m.id===id)｜
657｜minLv(d)｜有 d.opts 且非空：Math.min(...d.opts.map(o=>o.lv||1))；否則 d.lv||1｜
659｜註解｜狀態（5 個技能組，各自一份圖）｜
660｜fresh()｜({form:'Instant',nodes:[],entry:null,nextId:1,baseMp:0,floats:[],nextFid:1})｜新圖初值
661｜groups, cur, G, C, sel, undoS, redoS, dirty｜groups=[0,1,2,3,4].map(()=>({name:'',G:fresh(),C:{}}))；cur=0；G、C、sel=null；undoS=[]；redoS=[]；dirty=false｜5 個技能組
662｜settings, dragInfo｜settings={grid:false, level:30}；dragInfo=null｜
663｜G=groups[0].G; C=groups[0].C｜｜
664｜snap()｜JSON.stringify({G,C})｜
665｜commit()｜undoS.push(snap())；undoS.length>100 則 shift；redoS=[]；dirty=true；refresh()｜undo 上限 100
666｜restore(s)｜o=JSON.parse(s)；G=o.G；C=o.C；groups[cur].G=G；groups[cur].C=C；sel!=null 且 !node(sel) 則 sel=null；dirty=true；refresh()｜
667｜node(id)｜G.nodes.find(n=>n.id===id)｜
668｜content(id)｜C[id]=C[id]||{cond:'',actions:[],mods:[]}｜節點內容預設
669｜toast(t)｜pushMsg(t,'info')｜
670｜lastIssues, silentIssues｜new Set(); false｜
671–675｜pushMsg(text,kind)｜box=#msgs；m=div，className='msg '+(kind||'info')；內含 div textContent=text；m.style.height=m.scrollHeight+'px'；兩層 requestAnimationFrame 後加 class 'show'；setTimeout 2000 毫秒後加 class 'out'，再 setTimeout 400 毫秒後 m.remove()｜吐司：2000ms 顯示、400ms 退出
676–680｜popIssues(I)｜cur=new Set(I.map(i=>i.sev+i.msg))；非 silentIssues 時，對每個不在 lastIssues 的 issue pushMsg((i.sev==='e'?'錯誤：':'警告：')+i.msg, i.sev)；lastIssues=cur｜只彈新出現的問題
682–683｜dialog(title,html,buttons)｜回 Promise；建 div.modal，innerHTML='<div class="box"><h3></h3><div class="body"></div><div class="btns"></div></div>'；h3.textContent=title；.body.innerHTML=html；buttons 每項 [t,v,css]：button textContent=t，有 css 則 style.cssText=css；onclick：m.remove(); res(v)；加進 .btns；document.body.appendChild(m)｜對話框

## 六、節點與埠（685–735）

686–696｜portsOf(n)｜Energy→['Out','Gate']；Define→['Body','Gate']；structure：If→['Then','Else','After']；Repeat→['Body','After']；Branch/Choice→[...Array(n.arms).keys()].map(i=>'Arm'+i).concat('After')；Execute→['After']；其他→[]｜各節點的埠
697｜註解｜主流程埠（往下）：能量的輸出、定義的內容、結構的「之後」；其餘是細節埠（往右）｜
698｜isMain(n,p)｜p==='Out'||p==='After'||(n.kind==='Define'&&p==='Body')｜
699｜portLabel(p)｜p 以 'Arm' 開頭：'第'+(+p.slice(3)+1)+'支'；否則 PORT_LABEL[p]｜
700｜spawnPos()｜r=wrap.getBoundingClientRect()；[x,y]=toCanvas(r.left+r.width/2-NW/2, r.top+r.height/3)；k=G.nodes.length%6；回 [x+k*24, y+k*24]｜新節點出生位置，每次錯開 24，6 個一輪
701–711｜addNode(kind,structure,px,py)｜kind==='Energy' 且現有 Energy 數 >= MAX_ENERGY：toast('能量圖騰最多 '+MAX_ENERGY+' 個') 回 null。px==null 則 [px,py]=spawnPos()。n={id:G.nextId++, kind, structure:structure||null, x:px, y:py, ports:{}}。Energy：n.mana=[]；G.entry==null 則 G.entry=n.id。Define：n.name=''。If：n.trigger='WhileTrue'。Repeat：n.mode='Count'; n.count=1。Branch 或 Choice：n.arms=2; n.bmode='Random'。G.nodes.push(n)；sel=n.id；回 n｜新增節點預設值
712｜parentOf(id)｜遍歷節點與 ports，找到值===id 回 [n,p]，否則 null｜
713–724｜linkErr(p,port,c,ign)｜依序判斷：!p||!c→'找不到節點'；p===c→'不能連到自己'；!portsOf(p).includes(port)→'這個節點沒有這個埠'；p.ports[port]!=null 且 !==c.id→'這個埠已經接了一條線（先斷開再接）'；c.kind!=='Structure'→'能量／定義圖騰不能被連入'；req=c.structure==='Require'；(port==='Gate')!==req→ port==='Gate' ? '門檻埠只能接「使用條件」' : '「使用條件」只能接在門檻埠'；!ign&&c.id>0&&parentOf(c.id)→'這個節點已經有上游了'；p.id>0&&c.id>0 時由 cur=p.id 往上追，g<=G.nodes.length，cur===c.id→'會形成環'；否則 null｜連線驗證
725｜connect(pid,port,cid)｜linkErr 有錯回錯；否則 p.ports[port]=cid，回 null｜
726｜activeSet()｜G.nodes 中 kind!=='Structure' 者，各自 chainOf 展開後合成 Set｜從能量／定義出發可到達的節點
727｜chainOf(id)｜堆疊 DFS：st=[id]；pop；已見或節點不存在則略；out.push；portsOf(n).slice().reverse() 的每個埠若有接線則 st.push｜
728–735｜removeNodes(ids)｜G.nodes 濾掉 ids；其他節點 ports 中指向被刪者 delete；ids 逐一 delete C[i]；G.entry 在被刪集合中則改為第一個 kind==='Energy' 節點的 id，無則 null；sel 在被刪集合中則 sel=null｜

## 七、驗證（737–762）

738–739｜validate()｜I=[]；add(sev,id,msg)；act=activeSet()｜sev 'e'=錯誤、'w'=警告
740–743｜Energy 檢查｜en=Energy 節點。en 為空：e「沒有能量圖騰：技能要有至少一個能量圖騰當入口」；否則 G.entry==null 或 node(G.entry) 不存在或其 kind!=='Energy'：e「沒有入口，或入口不是能量圖騰」。G.floats 有長度：w（G.floats.length）+' 個刻印懸在空中，沒有放進圖騰，不會生效'｜
744–746｜MP 檢查｜每個 Energy：mana 為空：e '能量圖騰 #'+n.id+' 尚未指定 MP 類型'；all 集合累加。all.size>MANA_TYPE_LIMIT：e '整個技能用了 '+all.size+' 種 MP，上限 '+MANA_TYPE_LIMIT｜
747–749｜Define 名稱｜name.trim() 空：e '定義圖騰 #'+n.id+' 沒有名稱'；否則計數；count>1：e '定義圖騰名稱「'+nm+'」重複'｜
750–760｜各節點檢查｜
751｜條件節點｜act.has(n.id) 且（If 或 Require 或（Repeat 且 mode!=='Count')）：c=content(n.id)；c.cx&&hasHole(c.cx)：w '節點 #'+n.id+' 的條件還有空的插槽'；typeProblems(c.cx, (Repeat 且 mode==='ForEachNearby')?'n':'b') 每則 w '節點 #'+n.id+'：'+m｜
752–756｜Execute 動作｜act.has 且 structure==='Execute'：對每個 action：a.dest&&hasHole(a.dest)：w '節點 #'+n.id+' 的瞬移目的地還有空的插槽'；typeProblems(a.dest,'v') 每則 w '節點 #'+n.id+' 瞬移目的地：'+m。a.id 為 flow_setvar 或 flow_setprop：nm = flow_setvar?'設定變數':'設定實體屬性'；flow_setvar 且 !a.p：w '節點 #'+n.id+' 的「設定變數」還沒填變數名稱'；flow_setprop：!a.ent：w '節點 #'+n.id+' 的「設定實體屬性」還沒放實體'；否則 hasHole(a.ent)：w '…「設定實體屬性」實體還有空的插槽'，typeProblems(a.ent,'e') 每則 w '節點 #'+n.id+' '+nm+'的實體：'+m。!a.val：w '節點 #'+n.id+' 的「'+nm+'」還沒放值'；否則 hasHole(a.val)：w '節點 #'+n.id+' 的「'+nm+'」值還有空的插槽'；typeProblems(a.val,'n') 每則 w '節點 #'+n.id+' '+nm+'的值：'+m｜
757｜Repeat 次數｜act.has 且 Repeat 且 mode==='Count' 且 !(n.count>=1)：e '重複次數要 ≥ 1（節點 #'+n.id+'）'｜
758｜分流支數｜act.has 且（Branch 或 Choice）且（arms<MIN_ARMS 或 arms>MAX_ARMS）：e '分流支數要在 '+MIN_ARMS+'～'+MAX_ARMS+'（節點 #'+n.id+'）'｜
759｜孤立結構｜n.kind==='Structure' 且 !parentOf(n.id)：w '結構圖騰 #'+n.id+'（'+STRUCT_NAME[n.structure]+'）沒有接到任何圖騰，不會執行'｜
761｜回傳 I｜｜

## 八、能力點（763–770）

763｜註解｜能力點（估算；公式＝C++ ActionPoints／TotalAbilityPointCost）｜
764｜optOf(d,v)｜d.opts ? (d.opts.find(o=>o.v===v)||{}) : d｜
765｜modAP(m)｜d=modDef(m.id)；無則 0；v=(optOf(d,m.opt).ap||0)+(+m.points||0)；d.restr 則 -v 否則 v｜限制類（黃）為負值
766｜actionAP(a)｜d=actDef(a.id)；t=d?(optOf(d,a.opt).ap||0):0；加上 (a.mods||[]) 的 modAP 總和｜
767｜註解｜執行節點：刻印排成一條清單，修飾作用在它上面最近的動作；最前面（沒有動作可掛）的修飾放在 c.mods｜
768｜nodeAP(n,c)｜Energy：c.mods 的 modAP 總和；Execute：c.actions 的 actionAP 總和；其他 0。註解：執行節點最前面的修飾沒有作用對象：灰顯、不計點、不判定（使用者決定 2026-12-24）｜
769｜totalAP()｜t=0；act=activeSet()；對每個節點，在 act 中且 C[n.id] 存在則 t+=nodeAP｜只計入有效節點
770｜maxLevel()｜lv=1；對 C 的每個 [id,c]：節點不存在或不在 act 則略；c.actions 每個 a：d=actDef(a.id)，d 存在則 lv=Math.max(lv, optOf(d,a.opt).lv||1)｜所需等級

## 九、視角（772–789）

773｜wrap, view, svg｜getElementById 'wrap'、'view'、'links'｜
774｜Z=1, PX=0, PY=0｜縮放與平移初值｜
775｜applyView()｜view.style.transform='translate('+PX+'px,'+PY+'px) scale('+Z+')'；#zoomLbl.textContent=Math.round(Z*100)+'%'｜
776｜resetView()｜Z=1；PX=20；PY=20；applyView()｜
777｜toCanvas(cx,cy)｜r=wrap.getBoundingClientRect()；回 [(cx-r.left-PX)/Z, (cy-r.top-PY)/Z]｜螢幕座標轉畫布
778–779｜wheel（wrap，passive:false）｜preventDefault；mx=e.clientX-r.left；my=e.clientY-r.top；nz=Math.min(3,Math.max(0.2,Math.round((Z+(e.deltaY<0?0.12:-0.12))*100)/100))；k=nz/Z；PX=mx-(mx-PX)*k；PY=my-(my-PY)*k；Z=nz；applyView()｜縮放範圍 0.2～3，步進 0.12，以游標為中心
780–784｜mousedown（wrap）｜onBg=e.target 為 wrap、view 或 svg。e.button===1 或（e.button===0 且 e.ctrlKey）：preventDefault；startPan(e)。否則 e.button===0 且 onBg：select(null)；startPan(e)｜中鍵或 Ctrl+左鍵平移；點背景取消選取並平移
785–788｜startPan(e)｜記 sx、sy、ox=PX、oy=PY；mousemove：PX=ox+ev.clientX-sx，PY=oy+ev.clientY-sy，applyView()；mouseup：移除兩個 document 監聽｜
789｜#reset.onclick｜resetView｜

## 十、圖騰圖示 EMB（791–800）

791｜註解｜繪製｜
792｜const EMB｜物件，值為 SVG 內部標記字串｜各圖騰圖示
793｜If｜'<path d="M12 21v-8M12 13 6 6.5M12 13l6-6.5M6 6.5h4M6 6.5v4M18 6.5h-4M18 6.5v4"/>'｜
794｜Repeat｜'<path d="M19.5 12a7.5 7.5 0 1 1-2.6-5.7M19.5 4v4.2h-4.2"/>'｜
795｜Branch｜'<path d="M12 20 4.5 7M12 20V4M12 20l7.5-13"/><circle cx="4.5" cy="7" r="1.4"/><circle cx="12" cy="4" r="1.4"/><circle cx="19.5" cy="7" r="1.4"/>'｜
796｜Execute｜'<path d="M12 3c.8 4 5.5 5.3 5.5 10.2a5.5 5.5 0 0 1-11 0c0-2.2 1-3.4 2.2-4.6.1 2 .9 3 2 3.4.4-3.2-.2-5.4 1.3-9z"/>'｜
797｜Choice｜'<path d="M7 3.5l11 7.5-5.3 1.3 3 5.7-2.4 1.2-3-5.7-3.3 3.8z"/>'｜
798｜Energy｜'<path d="M13.5 2.5 5.5 13.5h5.5l-1 8 8.500-11.500H13z"/>'（原文即為 8.500-11.500）｜
799｜Define｜'<path d="M5 4.5h11a3 3 0 0 1 3 3V20H8a3 3 0 0 1-3-3zM8 20a3 3 0 0 1-3-3M9 9h6M9 12.500h6"/>'（原文 12.500）｜
800｜Require｜'<path d="M7.5 11V8a4.5 4.5 0 0 1 9 0v3M5 11h14v10H5zM12 15v3.2"/>'};｜EMB 物件在此行結束（於 `};`）

## 本段讀完確認

- 起訖行號：541–800，共 260 行。
- 讀取區段：541–570（第一次，30 行，其中 570 為單行完整資料表，Read 輸出到 `]]};` 結尾，未截斷，未用 sed/fold 另讀）；571–640；641–710；711–755；756–800。
- 空行（555、560、654、658、674 之後等）與純括號行僅略述。
- 不確定項目：
  1. 第 548 行的 </div> 閉合層級（#plist、#lscroll）與 549 的 .chips 實際父層，僅依縮排與標籤順序推定；以瀏覽器渲染結果為準。
  2. 第 567 行 </div> 對應的外層容器開頭在 541 之前，本段看不到。
  3. 第 573 之後的 h、iconEl、iconSel、numC、txtC、btnC、ctl、openPick、closePick、pickEl、select、refresh 等函式定義在 800 行之後，本段只記呼叫方式。
  4. 第 798、799 的 SVG 數字「8.500」「12.500」是原文如此，照抄。
  5. 第 570 行未依任務指示用 sed/fold 分段，改由 Read 一次讀完；內容含 20 個 actions、10 個 flow、mods 與 18 個 mana，已逐項列出，但未與 sed 輸出交叉比對字元數。
