# spec-P1：index.html 第 1–300 行規格摘要

格式：行號｜選擇器或函式｜屬性＝值｜意義或用途。數字與顏色照原文。本段無 JS（第 1–300 行全為 head、meta、CSS）。

## 第 1–7 行 文件頭
1｜文件｜`<!DOCTYPE html>`｜HTML5 宣告
2｜html｜lang＝zh-Hant｜繁中
4｜meta｜charset＝utf-8｜編碼
5｜meta viewport｜width＝device-width, initial-scale＝1｜行動視窗
6｜title｜技能節點編輯器・網頁操作原型｜分頁標題
7｜style｜開始樣式區｜以下為 CSS

## 第 8–42 行 全域、版面、頂列、左右欄
8｜:root｜--bg＝#1c1c24｜背景色變數
8｜:root｜--panel＝#1d2029｜面板色
8｜:root｜--line＝#323746｜線色
8｜:root｜--text＝#e6e8ee｜文字色
8｜:root｜--dim＝#8d93a6｜次要文字
8｜:root｜--acc＝#66d9ff｜強調色
8｜:root｜--ok＝#5fcf8f｜成功
8｜:root｜--warn＝#e8c24c｜警告
8｜:root｜--err＝#ef6a6a｜錯誤
9｜*｜box-sizing＝border-box｜全域盒模型
10｜html,body｜margin＝0；height＝100%；background＝#071436；color＝var(--text)｜整頁底色深藍
10｜html,body｜font＝13px/1.5 "Noto Sans TC","Microsoft JhengHei",system-ui,sans-serif；overflow＝hidden｜字型與不捲動
11｜#app｜display＝grid；grid-template-columns＝minmax(0,1fr) 340px；grid-template-rows＝50px 1fr｜主版面：左主區＋右 340px 欄，上列 50px
11｜#app｜height＝100vh；position＝relative｜滿版
11–12｜#app｜background 第 1 層＝radial-gradient(ellipse at 50% 95%,#2a63c8 0%,transparent 55%)｜底部中央亮藍光
12｜#app｜background 第 2 層＝radial-gradient(ellipse at 15% 25%,#1a3f94 0%,transparent 50%)｜左上藍光
12｜#app｜background 第 3 層＝radial-gradient(ellipse at 85% 45%,#143486 0%,transparent 55%)｜右側藍光
12｜#app｜background 第 4 層＝linear-gradient(#061230,#0b2763 60%,#07194a)｜夜空縱向底漸層（#0b2763 在 60%）
13｜#app::before｜content＝""；position＝absolute；inset＝0；pointer-events＝none｜星點覆蓋層
13–14｜#app::before｜background-image 5 層：radial-gradient(1.6px 1.6px at 40px 60px,#fffc,transparent)；radial-gradient(1.2px 1.2px at 130px 150px,#bfd8ffcc,transparent)；radial-gradient(2px 2px at 210px 40px,#ffffffaa,transparent)；radial-gradient(1px 1px at 90px 210px,#fff9,transparent)；radial-gradient(1.4px 1.4px at 260px 190px,#9cc4ffcc,transparent)｜五種星點
15｜#app::before｜background-size＝300px 260px,220px 240px,340px 280px,170px 200px,310px 230px｜五層各自平鋪尺寸
16｜#app>*｜position＝relative｜子元素在星點層之上
17｜#top｜display＝flex；gap＝8px；align-items＝center；padding＝0 12px｜頂列
17｜#top｜background＝rgba(4,10,30,.72)；border-bottom＝1px solid rgba(150,190,255,.18)｜半透明底與下框
17｜#top｜overflow-x＝auto；white-space＝nowrap；scrollbar-width＝none｜橫向可捲但隱藏捲軸
18｜#top::-webkit-scrollbar｜display＝none｜隱藏捲軸（WebKit）
19｜@media(max-width:1700px)｜.crumb{display:none}；#top input#name{width:150px}｜窄螢幕隱藏麵包屑、名稱輸入縮為 150px
20｜#top input#name｜width＝210px｜名稱輸入寬
21｜#status｜color＝var(--warn)；min-width＝100px｜狀態文字
22｜.dots｜display＝flex；gap＝6px；align-items＝center｜圓點列
23｜.gdot｜width＝14px；height＝14px；border-radius＝50%；background＝#444a5c；border＝0；padding＝0；cursor＝pointer｜圓點
24｜.gdot.on｜background＝var(--acc)｜啟用圓點
25｜.crumb｜color＝var(--dim)｜麵包屑
26｜#main｜display＝grid；grid-template-columns＝272px 1fr；grid-template-rows＝minmax(0,1fr)；min-height＝0；grid-column＝1｜左清單 272px＋畫布
27｜#top｜grid-column＝1｜頂列在第 1 欄
28｜#right｜grid-column＝2；grid-row＝1 / 3｜右欄跨兩列
29｜#right｜overflow＝auto；padding＝10px｜右欄捲動
30｜#left｜position＝relative；z-index＝6；padding＝0；min-height＝0｜左欄
31｜#lscroll｜height＝100%；max-height＝100%；box-sizing＝border-box；overflow＝auto；padding＝10px；scrollbar-width＝none｜左清單捲動區
31｜#lscroll::-webkit-scrollbar｜display＝none｜隱藏捲軸
32｜#left｜background＝linear-gradient(180deg,rgba(70,112,205,.62) 0%,rgba(36,68,158,.62) 45%,rgba(18,40,110,.7) 100%)｜左欄藍漸層
32｜#left｜border-right＝1px solid rgba(170,205,255,.3)；box-shadow＝inset -1px 0 0 rgba(255,255,255,.08)｜右邊線
33｜#right｜display＝flex；flex-direction＝column；color＝#fff；text-shadow＝0 1px 4px rgba(0,0,30,.85)｜右欄白字陰影
33｜#right｜background＝linear-gradient(90deg,transparent,rgba(4,12,38,.45) 30%)｜右欄左透明到右深
34｜#right .note,#right .row label｜color＝#b9c8ec｜右欄說明色
34｜#right h4｜color＝#9fb8ee｜右欄標題色
35｜#right .card｜background＝rgba(255,255,255,.06)；border-color＝rgba(255,255,255,.18)｜右欄卡片
36｜#save｜position＝sticky；bottom＝0；margin-top＝auto；border-radius＝20px!important｜儲存鈕貼底圓角
36｜#save｜background＝#ece5d8!important；color＝#4a4a58!important；border＝0!important；font-weight＝700；padding＝7px；text-shadow＝none｜米白底
37｜button,select,input,textarea｜font＝inherit；color＝var(--text)；background＝rgba(255,255,255,.08)；border＝1px solid rgba(190,215,255,.3)；border-radius＝5px；padding＝3px 8px｜表單元件基底
38｜option,optgroup｜background＝#12224f；color＝#fff｜下拉選項
39｜button｜cursor＝pointer｜
39｜button:hover:not(:disabled)｜border-color＝var(--acc)｜
39｜button:disabled｜opacity＝.4；cursor＝default｜
40｜input[type=number]｜width＝80px｜
41｜h4｜margin＝12px 0 6px；font-size＝12px；color＝var(--dim)；font-weight＝600；letter-spacing＝.05em｜
42｜.tabs｜margin-bottom＝8px｜

## 第 43–51 行 .sw 切換開關（雜訊紋 SVG data URI）
43｜.sw｜position＝relative；display＝grid；grid-template-columns＝1fr 1fr；height＝40px；border-radius＝9px｜兩段式開關
43｜.sw｜background 第 1 層＝url(SVG 140x140，filter id n：feTurbulence type＝fractalNoise baseFrequency＝.85 numOctaves＝3 seed＝4；feColorMatrix values＝'0 0 0 0 .1  0 0 0 0 .1  0 0 0 0 .15  0 0 0 .55 0'；rect 140x140 filter＝url(%23n))｜金屬雜訊紋（同一 SVG 重複用於第 48、58 行）
43｜.sw｜background 第 2 層＝linear-gradient(180deg,#232a3c,#394259)｜
43｜.sw｜box-shadow＝inset 0 3px 8px rgba(0,0,0,.75),inset 0 -1px 0 rgba(255,255,255,.12),0 0 0 2px #1d2332,0 0 0 3px rgba(216,184,104,.55),0 3px 8px rgba(0,0,0,.5)｜5 層：內凹陰影、內下亮線、深外框 2px、金外框 3px、落影
44｜.sw::before,.sw::after｜content＝'◆'；position＝absolute；top＝50%；transform＝translateY(-50%)；font-size＝8px；color＝#d8b868；text-shadow＝0 0 6px #ffd98a；z-index＝3；pointer-events＝none｜兩端金色菱形
45｜.sw::before｜left＝-7px｜
45｜.sw::after｜right＝-7px｜
46｜.sw button｜position＝relative；z-index＝2；background＝none；border＝0；color＝#8b95ad；font-size＝15px；font-weight＝700；letter-spacing＝3px；cursor＝pointer；border-radius＝8px；text-shadow＝0 1px 0 rgba(0,0,0,.7)｜按鈕文字
47｜.sw button.on｜color＝#fff1c9；text-shadow＝0 0 8px #ffcf6a,0 1px 0 rgba(0,0,0,.6)｜選中發光
48｜.sw .knob｜position＝absolute；z-index＝1；top＝4px；left＝4px；width＝calc(50% - 4px)；height＝32px；border-radius＝6px｜滑塊
48｜.sw .knob｜background＝同雜訊 SVG ＋ linear-gradient(145deg,#8e98ae 0%,#5f6a84 50%,#454e66 100%)｜
48｜.sw .knob｜border＝1px solid #2a3042｜
48｜.sw .knob｜box-shadow＝inset 1px 1px 0 rgba(255,255,255,.4),inset -1px -2px 0 rgba(0,0,0,.45),0 3px 6px rgba(0,0,0,.6),0 0 12px rgba(255,200,110,.28)｜
48｜.sw .knob｜transition＝left .24s cubic-bezier(.4,1.3,.5,1)｜彈性滑動
49｜.sw .knob::before,::after｜content＝''；position＝absolute；top＝50%；width＝5px；height＝5px；transform＝translateY(-50%) rotate(45deg)；background＝#d8b868；box-shadow＝0 0 5px #ffd98a｜滑塊兩端小菱形
50｜.sw .knob::before｜left＝6px｜
50｜.sw .knob::after｜right＝6px｜
51｜.sw.pg2 .knob｜left＝50%｜第二頁時滑塊右移

## 第 52–65 行 清單、章節籤、手風琴、清單項
52｜#pwrap｜display＝flex；gap＝0；align-items＝flex-start｜
53｜#plist｜flex＝1；min-width＝0｜
54｜.chips｜position＝absolute；left＝100%；top＝58px；display＝flex；flex-direction＝column；gap＝3px｜左欄右側的垂直籤列（後被第 221 行 top 覆寫為 12px）
55｜.chips .ct｜flex＝none；cursor＝pointer；width＝26px；text-align＝center；word-break＝break-all；line-height＝1.25；font-size＝12px；padding＝8px 2px｜籤
55｜.chips .ct｜border＝1px solid var(--c)；border-left＝0；border-radius＝0 9px 9px 0；color＝var(--c)；background＝rgba(0,0,0,.25)｜顏色由 --c 變數決定
56｜.acc｜display＝flex；align-items＝center；gap＝8px；margin＝8px 0 3px；padding＝7px 12px｜手風琴標題
56｜.acc｜border＝1px solid color-mix(in srgb,var(--c) 55%,transparent)｜
56｜.acc｜background＝linear-gradient(180deg,color-mix(in srgb,var(--c) 34%,rgba(30,55,130,.5)),color-mix(in srgb,var(--c) 18%,rgba(18,36,100,.6)))｜
56｜.acc｜border-radius＝14px；cursor＝pointer；user-select＝none；color＝#fff；font-weight＝700；text-shadow＝0 1px 2px #0007｜
56｜.acc .ar｜display＝inline-block；transition＝transform .15s；color＝color-mix(in srgb,var(--c) 70%,#fff)｜箭頭
56｜.acc.open .ar｜transform＝rotate(90deg)｜展開箭頭轉 90 度
57｜.chips .ct.on｜background＝color-mix(in srgb,var(--c) 32%,transparent)；color＝#fff；box-shadow＝0 0 10px var(--c)｜選中籤
58｜.pitem｜position＝relative；display＝flex；justify-content＝space-between；gap＝6px；margin＝7px 0；padding＝8px 24px｜清單項（金屬牌）
58｜.pitem｜border＝1px solid #232a3b；border-radius＝6px｜
58｜.pitem｜background＝雜訊 SVG ＋ linear-gradient(150deg,#8c96ac 0%,#667189 42%,#465069 100%)｜
58｜.pitem｜box-shadow＝inset 1px 1px 0 rgba(255,255,255,.4),inset -1px -2px 0 rgba(0,0,0,.5),0 0 0 1px rgba(216,184,104,.35),0 4px 6px rgba(0,0,0,.5)｜
58｜.pitem｜color＝#f4ecd6；text-shadow＝0 -1px 0 rgba(0,0,0,.7),0 1px 0 rgba(255,255,255,.12)；cursor＝grab；user-select＝none｜
59｜.pitem::before,::after｜content＝''；position＝absolute；top＝50%；width＝6px；height＝6px；transform＝translateY(-50%) rotate(45deg)；background＝#d8b868；box-shadow＝0 0 6px #ffd98a,inset 0 0 1px #fff｜兩端金菱形
60｜.pitem::before｜left＝8px｜
60｜.pitem::after｜right＝8px｜
61｜.pitem:hover｜filter＝brightness(1.18)；border-color＝#d8b868｜
62｜.pitem:active｜box-shadow＝inset 0 3px 6px rgba(0,0,0,.6),0 0 0 1px rgba(216,184,104,.35)；transform＝translateY(1px)｜按下凹陷
63｜.pitem.lock｜opacity＝.45；cursor＝not-allowed；filter＝grayscale(.7)｜鎖定
63｜.pitem.lock::before,::after｜display＝none｜鎖定時隱藏菱形
64｜.pitem small｜color＝#d9cfae；white-space＝nowrap｜
65｜.note｜color＝var(--dim)；font-size＝12px｜

## 第 66–75 行 畫布與節點
66｜#wrap｜position＝relative；overflow＝hidden｜畫布外框
67｜#wrap.grid｜background-image＝radial-gradient(circle,#ffffff22 1px,transparent 1px)；background-size＝24px 24px｜點陣格線
68｜#view｜position＝absolute；left＝0；top＝0；transform-origin＝0 0｜縮放平移層
69｜svg#links｜position＝absolute；left＝0；top＝0；width＝1px；height＝1px；overflow＝visible；pointer-events＝none；z-index＝1｜連線層
70｜.node｜--g＝150,190,255（RGB 三元組，預設光色）｜
70｜.node｜position＝absolute；width＝max-content；min-width＝200px；max-width＝600px｜
70｜.node｜background＝rgba(16,30,72,.82)；border＝2px solid rgba(var(--g),.55)；border-radius＝14px；user-select＝none；z-index＝2；padding-bottom＝12px｜
70｜.node｜box-shadow＝0 0 22px rgba(var(--g),.38),0 8px 26px rgba(0,0,20,.55)｜
70｜.node｜animation＝glow 4.5s ease-in-out infinite｜呼吸光
71｜@keyframes glow｜50%{box-shadow:0 0 34px rgba(var(--g),.6),0 10px 30px rgba(0,0,20,.55)}｜只有中間格
72｜.node.sel｜border-color＝#fff；box-shadow＝0 0 0 3px rgba(var(--g),.35),0 0 36px rgba(var(--g),.7)｜選取
73｜.node.bad｜border-color＝var(--err)；--g＝239,106,106｜錯誤
74｜.node.orphan｜opacity＝.6；border-style＝dashed｜孤兒
75｜.ghost｜position＝absolute；width＝260px；border＝2px solid rgba(255,255,255,.55)；border-radius＝14px；background＝rgba(255,255,255,.16)；color＝#fff；z-index＝2；pointer-events＝none；padding＝8px 12px；font-weight＝700；box-shadow＝0 0 24px #fff6｜拖曳殘影

## 第 76–137 行 垃圾桶、浮動籤、編輯區、運算塊、刻印列、訊息、通用元件
76｜#trash.holding｜animation＝hold .8s linear forwards｜長按刪除
77｜@keyframes hold｜from{background:#241a1a} to{background:#b33}｜
78｜.floatchip｜position＝fixed；z-index＝200；pointer-events＝none；padding＝5px 10px；border＝1px solid #fff；border-radius＝8px；background＝rgba(20,44,100,.92)；box-shadow＝0 0 14px #8cf；color＝#fff｜拖曳浮籤
79｜.node.dragging｜pointer-events＝none；z-index＝50｜
80｜.edit｜margin＝6px 12px 0；padding＝4px 6px；border＝1px solid rgba(var(--g),.35)；border-radius＝8px；background＝rgba(5,12,34,.55)；font-size＝12px｜節點內編輯區
81｜.edit .cap｜color＝#9fb0d6；font-size＝11px；margin-bottom＝2px｜
82｜.node select,.node input｜font-size＝11px；padding＝1px 4px；max-width＝100%｜
83｜.node input.num｜width＝46px｜
83｜.node input.txt｜width＝100%；margin-top＝2px｜
84｜.node select.add｜width＝100%；margin-top＝3px；border-style＝dashed；opacity＝.85｜
85｜#gapline｜position＝fixed；height＝3px；background＝#fff；border-radius＝2px；box-shadow＝0 0 8px #fff,0 0 2px #fff；z-index＝60；pointer-events＝none；display＝none｜插入指示線
86｜.xs｜display＝inline-flex；align-items＝center；gap＝4px；flex-wrap＝wrap；border-radius＝8px；padding＝2px 5px；margin＝2px 0；max-width＝100%｜運算塊
86｜.xs.b｜border＝1px solid #66e08a99；background＝rgba(80,200,120,.1)｜布林
86｜.xs.n｜border＝1px solid #e8c25a99；background＝rgba(230,190,80,.1)｜數字
86｜.xs.v｜border＝1px solid #b58cff99；background＝rgba(160,120,255,.12)｜向量
86｜.xs.e｜border＝1px solid #ff8cc499；background＝rgba(255,120,190,.12)｜實體
86｜.xs.empty｜border-style＝dashed；padding＝0｜
86｜.xs.hot｜box-shadow＝0 0 10px #fff；background＝rgba(255,255,255,.2)｜
86｜.xv｜display＝inline-flex；flex-direction＝column；align-items＝flex-start；gap＝2px｜
86｜.xl｜font-size＝11px；color＝#cfe0ff｜
86｜.node select.xsel｜width＝auto；max-width＝150px｜
86｜.node input.xin｜width＝72px；margin＝0｜
86｜.xs input.num｜width＝52px｜
87｜.eng｜display＝flex；flex-wrap＝wrap；gap＝4px；align-items＝center；margin＝3px 0｜刻印列
88｜.eng.act｜border＝1px solid #5a86c4；border-radius＝7px；padding＝4px；background＝rgba(40,70,130,.28)；flex-direction＝column；align-items＝stretch；gap＝2px｜
89｜.eng .line｜display＝flex；gap＝4px；align-items＝center；flex-wrap＝wrap｜
90｜.eng.mod｜border-left＝3px solid #ffd84a99；padding-left＝5px｜
91｜.eng.mod.inert｜opacity＝.38；filter＝grayscale(1)｜
91｜.eng.a｜border-left＝3px solid #5a86c4；padding-left＝5px｜
92｜.eng .nm｜font-weight＝700｜
92｜.eng .ap｜color＝#9fb0d6；margin-left＝auto；font-size＝11px｜
92｜.eng .lb｜color＝#9fb0d6；font-size＝11px｜
93｜.xbtn｜padding＝0 6px；font-size＝11px；border-radius＝5px｜
94｜.pill｜display＝inline-flex；gap＝3px；align-items＝center；padding＝0 6px；margin＝1px 2px 1px 0；border-radius＝10px；background＝rgba(90,168,255,.28)；font-size＝11px｜
95｜.pill b｜cursor＝pointer；opacity＝.7｜
96｜#msgs｜position＝fixed；top＝62px；right＝352px；z-index＝150；display＝flex；flex-direction＝column；align-items＝flex-end；pointer-events＝none；width＝340px｜訊息堆疊
97｜.msg｜overflow＝hidden；opacity＝0；transform＝translateX(70px)；transition＝opacity .35s,transform .35s,height .3s,margin .3s；margin-bottom＝8px｜
98｜.msg.show｜opacity＝1；transform＝none｜
98｜.msg.out｜opacity＝0；height＝0!important；margin＝0｜
99｜.msg>div｜padding＝7px 12px；border-radius＝8px；border-left＝4px solid #8cf；background＝rgba(10,24,64,.94)；color＝#fff；font-size＝13px；box-shadow＝0 4px 16px #0008｜
100｜.msg.e>div｜border-color＝var(--err)；background＝rgba(60,18,24,.95)｜
100｜.msg.w>div｜border-color＝var(--warn)；background＝rgba(58,46,12,.95)｜
101｜svg#links .glow｜filter＝blur(3px)｜連線光暈
102｜#embers｜position＝absolute；left＝0；top＝0；width＝100%；height＝100%；pointer-events＝none；z-index＝0｜火星層
103｜.hd｜padding＝6px 12px；font-weight＝700；display＝flex；justify-content＝space-between；gap＝6px；cursor＝grab；border-radius＝12px 12px 0 0；background＝rgba(var(--g),.22)｜節點標題列
104｜.k-Energy｜--g＝90,168,255｜
104｜.k-Define｜--g＝176,122,255｜
104｜.k-Structure｜--g＝170,200,255｜
104｜.k-Require｜--g＝255,190,80｜
105｜.entry｜color＝var(--warn)；font-size＝11px；font-weight＝400｜
106｜.slot｜margin＝6px 12px 0；padding＝3px 8px；border＝1px solid #4a5068；border-radius＝6px；font-size＝12px；min-height＝26px；background＝rgba(5,12,34,.6)；white-space＝nowrap；overflow＝hidden；text-overflow＝ellipsis｜
107｜.slot.empty｜border-style＝dashed；color＝var(--dim)｜
108｜.slot.act｜border-color＝#5a86c4｜
109｜.prow｜position＝relative；margin＝6px 12px 0；padding＝3px 22px 3px 8px；border＝1px solid #3d7a58；border-radius＝6px；font-size＝12px；min-height＝26px；background＝#1b2a22；color＝#bfe9cf｜條件行（綠）
110｜.prow.gate｜background＝#2b2616；border-color＝#8a6d25；color＝#f0dca0｜閘門（黃）
111｜.prow .dot｜position＝absolute；right＝-8px；top＝50%；margin-top＝-7px；width＝14px；height＝14px；border-radius＝50%；background＝#2b2f3c；border＝2px solid #5fcf8f；cursor＝crosshair｜連接點
112｜.prow.gate .dot｜border-color＝#e8c24c｜
113｜.prow .dot.used｜background＝#5fcf8f｜
113｜.prow.gate .dot.used｜background＝#e8c24c｜
114｜.hot｜outline＝2px solid var(--warn)｜
115｜.mdot｜position＝absolute；left＝50%；bottom＝-10px；margin-left＝-34px；width＝68px；height＝20px；border-radius＝10px；background＝#2b2f3c；border＝2px solid #6aa9ff；font-size＝11px；text-align＝center；line-height＝16px；cursor＝crosshair；color＝#bcd6ff｜底部能量接點
116｜.mdot.used｜background＝#35507a｜
117｜.row｜display＝flex；gap＝6px；align-items＝center；margin＝5px 0；flex-wrap＝wrap｜
118｜.row label｜color＝var(--dim)；min-width＝64px｜
119｜.card｜border＝1px solid var(--line)；border-radius＝6px；padding＝6px 8px；margin＝6px 0；background＝#232733｜
120｜.sumline｜text-shadow＝none｜
121｜.tag｜display＝inline-block；padding＝0 6px；border-radius＝9px；background＝#2d3342；margin＝2px 2px 2px 0；font-size＝12px｜
122｜.issue｜padding＝4px 8px；margin＝4px 0；border-left＝3px solid var(--warn)；background＝#2a2720；font-size＝12px；cursor＝pointer｜
123｜.issue.e｜border-color＝var(--err)；background＝#2d2121｜
124｜.ok｜color＝var(--ok)；.err｜color＝var(--err)；.warn｜color＝var(--warn)｜
125｜#toast｜position＝fixed；left＝50%；bottom＝18px；transform＝translateX(-50%)；background＝#000c；border＝1px solid var(--line)；padding＝6px 14px；border-radius＝6px；opacity＝0；transition＝opacity .2s；pointer-events＝none；z-index＝99｜
126｜#toast.on｜opacity＝1｜
127｜#reset｜position＝absolute；left＝10px；bottom＝10px；z-index＝5｜
128｜#trash｜position＝absolute；right＝12px；bottom＝12px；z-index＝5；width＝64px；height＝64px；border＝2px dashed #7a4040；border-radius＝12px；display＝flex；align-items＝center；justify-content＝center；font-size＝26px；color＝#c77；background＝#241a1a｜
129｜#trash.hot｜background＝#4a2020；border-color＝var(--err)；outline＝none｜
130｜#zoomLbl｜position＝absolute；left＝108px；bottom＝14px；z-index＝5；color＝var(--dim)｜
131｜.sumline｜font-size＝12px；color＝#cfd3e0；margin＝1px 0｜
132｜textarea｜width＝100%；height＝110px；font-family＝ui-monospace,monospace；font-size＝11px｜
133｜details summary｜cursor＝pointer；color＝var(--dim)｜
134｜.modal｜position＝fixed；inset＝0；background＝#000a；z-index＝100；display＝flex；align-items＝center；justify-content＝center｜
135｜.modal .box｜background＝rgba(12,28,70,.97)；border＝1px solid var(--line)；border-radius＝10px；padding＝16px 18px；min-width＝320px；max-width＝480px｜
136｜.modal h3｜margin＝0 0 8px｜
136｜.modal .btns｜display＝flex；flex-wrap＝wrap；gap＝8px；justify-content＝flex-end；margin-top＝14px｜
137｜@media(max-width:1000px)｜#app{grid-template-columns:1fr}；#right{display:none}｜窄螢幕單欄、隱藏右欄

## 第 139–186 行 圖騰金邊、行動／流程／修飾／運算質感
139｜註解｜風格：圖騰金邊、行動／流程／修飾／運算各自的質感（2026-12-23）｜
140｜.node｜--gold＝linear-gradient(135deg,#6e5220 0%,#e9cf86 22%,#a8812f 48%,#f4e2a6 74%,#7a5c24 100%)｜金屬金漸層變數
140｜.node｜border＝3px solid transparent；background＝linear-gradient(rgba(16,30,72,.9),rgba(16,30,72,.9)) padding-box,var(--gold) border-box｜漸層金邊技巧
140｜.node｜box-shadow＝inset 0 0 0 1px rgba(255,236,170,.22),0 0 22px rgba(var(--g),.38),0 8px 26px rgba(0,0,20,.55)｜
141–146｜.node::before｜content＝''；position＝absolute；inset＝4px；border-radius＝10px；pointer-events＝none；z-index＝3｜四角裝飾
142–146｜.node::before background｜8 層 linear-gradient(#f0d78d,#f0d78d)，位置/尺寸依序：0 0/16px 2px；0 0/2px 16px；100% 0/16px 2px；100% 0/2px 16px；0 100%/16px 2px；0 100%/2px 16px；100% 100%/16px 2px；100% 100%/2px 16px；皆 no-repeat｜四角 L 形金線（被第 182–186 行改為 10px）
147｜.node::after｜content＝''；position＝absolute；left＝50%；top＝-11px；width＝34px；height＝11px；transform＝translateX(-50%)；background＝var(--gold)｜頂部皇冠
147｜.node::after｜clip-path＝polygon(0 100%,18% 30%,38% 30%,50% 0,62% 30%,82% 30%,100% 100%)；pointer-events＝none；z-index＝4；filter＝drop-shadow(0 0 4px rgba(255,214,120,.7))｜
148｜.node.sel｜border-color＝transparent；box-shadow＝0 0 0 3px rgba(255,214,110,.45),0 0 38px rgba(255,214,110,.6),0 0 30px rgba(var(--g),.6)｜
149｜.node.orphan｜border-style＝solid；opacity＝.55；filter＝saturate(.5)｜
150｜.node .hd｜background＝linear-gradient(180deg,rgba(255,226,150,.2),rgba(var(--g),.2))；text-shadow＝0 1px 2px #000a,0 0 8px rgba(255,214,120,.35)；color＝#fff1c9；letter-spacing＝.5px｜
151｜#gapline｜background＝#ffd76a；box-shadow＝0 0 10px #ffc94a,0 0 3px #fff3c4｜
152｜註解｜行動：主角——朱紅到琥珀、象牙白細邊、微微呼吸｜
153｜.eng.a:not(.fl)｜position＝relative；padding＝7px 8px 7px 28px；border＝1px solid #fff4dc；border-radius＝8px；font-size＝13px｜行動刻印
153｜.eng.a:not(.fl)｜background＝linear-gradient(135deg,#7d1620 0%,#c2432b 55%,#e08a2c 100%)｜
153｜.eng.a:not(.fl)｜box-shadow＝inset 0 1px 0 rgba(255,255,255,.35),inset 0 -2px 4px rgba(60,0,0,.45),0 0 10px rgba(255,240,215,.45)｜
153｜.eng.a:not(.fl)｜animation＝breathe 3.2s ease-in-out infinite；text-shadow＝0 1px 2px #300a｜
154｜.eng.a:not(.fl)::before｜content＝'❖'；position＝absolute；left＝8px；top＝50%；transform＝translateY(-50%)；color＝#fff4dc；font-size＝14px；text-shadow＝0 0 6px #fff｜
155｜@keyframes breathe｜50%{box-shadow:inset 0 1px 0 rgba(255,255,255,.35),inset 0 -2px 4px rgba(60,0,0,.45),0 0 18px rgba(255,240,215,.75)}｜
156｜.eng.a:not(.fl) .nm｜font-size＝13.5px｜
157｜註解｜流程：次要主角——青玉色、細金線｜
158｜.eng.a.fl｜position＝relative；padding＝6px 8px 6px 28px；border＝1px solid #d8b868；border-radius＝6px；font-size＝12.5px｜
158｜.eng.a.fl｜background＝linear-gradient(135deg,#0f4a58 0%,#1b7b83 60%,#2a9a8c 100%)｜
158｜.eng.a.fl｜box-shadow＝inset 0 1px 0 rgba(255,255,255,.25),inset 0 -2px 4px rgba(0,30,40,.5),0 0 8px rgba(80,220,200,.3)｜
159｜.eng.a.fl::before｜content＝'▸▸'；position＝absolute；left＝7px；top＝50%；transform＝translateY(-50%)；color＝#ffe9a8；font-size＝11px；letter-spacing＝-2px；text-shadow＝0 0 5px #ffd76a｜
160｜註解｜修飾：配角——縮排、依類別染色、小圖案｜
161｜.eng.mod｜position＝relative；margin-left＝14px；padding＝3px 8px 3px 22px；border＝1px solid color-mix(in srgb,var(--c) 55%,transparent)；border-left＝1px solid color-mix(in srgb,var(--c) 55%,transparent)；border-radius＝5px；font-size＝11.5px｜
161｜.eng.mod｜background＝linear-gradient(90deg,color-mix(in srgb,var(--c) 30%,rgba(10,20,50,.7)),color-mix(in srgb,var(--c) 10%,rgba(10,20,50,.6)))｜
162｜.eng.mod::before｜content＝'◆'；position＝absolute；left＝7px；top＝50%；transform＝translateY(-50%)；color＝var(--c)；font-size＝10px｜
163｜.eng.mod::after｜content＝''；position＝absolute；left＝-10px；top＝50%；width＝10px；height＝1px；background＝color-mix(in srgb,var(--c) 70%,transparent)｜連到主線的短橫線
164｜[data-cat="傷害"]::before｜content＝'⚔\FE0E' !important｜
164｜[data-cat="控制"]::before｜content＝'⛓\FE0E' !important｜
164｜[data-cat="改造"]::before｜content＝'⚙\FE0E' !important｜
164｜[data-cat="侵略"]::before｜content＝'☠\FE0E' !important｜
164｜[data-cat="輔助"]::before｜content＝'❦' !important｜
164｜[data-cat="額外操作"]::before｜content＝'✦' !important｜
164｜[data-cat="限制"]::before｜content＝'⚠\FE0E' !important｜依類別換圖案（\FE0E 為文字樣式變體選擇符）
165｜註解｜運算：高科技——斜切角、等寬字、霓虹細框｜
166｜.xs｜font-family＝ui-monospace,Consolas,monospace；clip-path＝polygon(6px 0,100% 0,100% calc(100% - 6px),calc(100% - 6px) 100%,0 100%,0 6px)；border-radius＝0｜左上與右下斜切 6px
166｜.xs｜background-image＝repeating-linear-gradient(0deg,rgba(255,255,255,.05) 0 1px,transparent 1px 3px)｜掃描線
167｜.xs.b｜border＝1px solid #4dffa0；background-color＝rgba(40,255,150,.08)｜
167｜.xs.n｜border＝1px solid #ffe14d；background-color＝rgba(255,225,70,.08)｜
167｜.xs.v｜border＝1px solid #b58cff；background-color＝rgba(160,120,255,.1)｜
167｜.xs.e｜border＝1px solid #ff7ac8；background-color＝rgba(255,100,190,.1)｜
168｜註解｜左側清單的塊：跟節點裡的樣子一致｜
169｜.pitem.pk-act｜background＝linear-gradient(135deg,#7d1620 0%,#c2432b 55%,#e08a2c 100%)；border＝1px solid #fff4dc；border-radius＝8px；font-weight＝700｜
169｜.pitem.pk-act｜box-shadow＝inset 0 1px 0 rgba(255,255,255,.35),inset 0 -2px 4px rgba(60,0,0,.45),0 0 10px rgba(255,240,215,.4)｜
170｜.pitem.pk-act::before,::after,.pitem.pk-flow::before,::after｜display＝none｜隱藏菱形
171｜.pitem.pk-flow｜background＝linear-gradient(135deg,#0f4a58,#1b7b83 60%,#2a9a8c)；border＝1px solid #d8b868；border-radius＝6px；box-shadow＝inset 0 1px 0 rgba(255,255,255,.25),0 0 8px rgba(80,220,200,.3)｜
172｜.pitem.pk-mod｜margin-left＝8px；padding＝5px 10px 5px 26px；border＝1px solid color-mix(in srgb,var(--c) 55%,transparent)；border-radius＝5px｜
172｜.pitem.pk-mod｜background＝linear-gradient(90deg,color-mix(in srgb,var(--c) 30%,rgba(10,20,50,.7)),color-mix(in srgb,var(--c) 10%,rgba(10,20,50,.6)))；box-shadow＝none；font-size＝12.5px；text-shadow＝none｜
173｜.pitem.pk-mod::before｜left＝9px；width＝auto；height＝auto；transform＝translateY(-50%)；background＝none；box-shadow＝none；color＝var(--c)；font-size＝11px；content＝'◆'｜
174｜.pitem.pk-mod::after｜display＝none｜
175｜.pitem.pk-calc｜padding＝6px 12px；font-family＝ui-monospace,Consolas,monospace；border＝1px solid #4de2ff；border-radius＝0｜
175｜.pitem.pk-calc｜clip-path＝polygon(8px 0,100% 0,100% calc(100% - 8px),calc(100% - 8px) 100%,0 100%,0 8px)｜
175｜.pitem.pk-calc｜background＝linear-gradient(90deg,rgba(20,60,90,.75),rgba(10,30,60,.75)),repeating-linear-gradient(0deg,rgba(255,255,255,.06) 0 1px,transparent 1px 3px)｜
175｜.pitem.pk-calc｜box-shadow＝none；color＝#bff6ff；text-shadow＝0 0 6px #4de2ff88｜
176｜.pitem.pk-calc::before,::after｜display＝none｜
177｜註解｜微調：行與清單更緊湊、修飾色調加深、角飾縮短｜
178｜.eng.a select｜max-width＝118px｜
178｜.eng.a:not(.fl)｜padding＝5px 6px 5px 26px｜
178｜.eng.a.fl｜padding＝4px 6px 4px 26px｜
179｜.eng.mod｜margin-left＝10px；padding＝2px 6px 2px 20px；gap＝3px；flex-wrap＝nowrap｜
179｜.eng.mod input.num｜width＝38px｜
179｜.eng.mod .lb｜font-size＝10px｜
179｜.eng.mod .ap｜margin-left＝auto｜
180｜.eng.mod｜background＝linear-gradient(90deg,color-mix(in srgb,var(--c) 46%,rgba(10,20,50,.7)),color-mix(in srgb,var(--c) 16%,rgba(10,20,50,.6)))｜
181｜.pitem.pk-mod｜background＝同第 180 行（46%／16%）｜
182–186｜.node::before｜background 8 層，同第 142–146 行但尺寸改為 10px 2px 與 2px 10px（位置順序相同，皆 no-repeat）｜角飾縮短為 10px

## 第 187–214 行 徽記、光環、拖入特效
187｜註解｜結構圖騰徽記、連上後的光環、拖入／連接特效｜
188｜@property --ang｜syntax＝'<angle>'；initial-value＝0deg；inherits＝false｜可動畫角度變數
189｜@keyframes haloSpin｜to{--ang:360deg}｜
190｜.halo｜position＝absolute；inset＝-7px；border-radius＝21px；padding＝3px；pointer-events＝none；z-index＝0｜光環
190｜.halo｜background＝conic-gradient(from var(--ang),transparent 0 58%,rgba(var(--g),.35) 74%,rgba(255,244,205,.95) 92%,transparent 100%)｜彗尾錐形漸層
190｜.halo｜-webkit-mask＝linear-gradient(#000 0 0) content-box,linear-gradient(#000 0 0)；-webkit-mask-composite＝xor；mask＝linear-gradient(#000 0 0) content-box exclude,linear-gradient(#000 0 0)｜挖空成環
190｜.halo｜animation＝haloSpin 3.6s linear infinite；filter＝drop-shadow(0 0 5px rgba(255,230,160,.8))｜
191｜svg#rings｜position＝absolute；left＝0；top＝0；width＝1px；height＝1px；overflow＝visible；pointer-events＝none；z-index＝1｜
192｜@keyframes ringSpin｜to{transform:rotate(360deg)}｜
193｜svg#rings .orb｜fill＝none；stroke-width＝2.6；stroke-dasharray＝16 53；stroke-linecap＝round；transform-box＝fill-box；transform-origin＝center；animation＝ringSpin 2.2s linear infinite；filter＝drop-shadow(0 0 4px #fff8)｜
194｜svg#rings .orb2｜fill＝none；stroke-width＝1；stroke-opacity＝.35；transform＝scale(1.35)｜
195｜.node.st-If｜--g＝120,190,255｜
195｜.node.st-Repeat｜--g＝110,230,160｜
195｜.node.st-Branch｜--g＝255,165,100｜
195｜.node.st-Execute｜--g＝255,110,80｜
195｜.node.st-Choice｜--g＝215,150,255｜
195｜.node.st-Require｜--g＝255,205,90｜
196｜.hd.st｜padding＝6px 12px 6px 40px；justify-content＝flex-end；align-items＝center；min-height＝24px；background＝linear-gradient(90deg,rgba(var(--g),.42),rgba(var(--g),.1))｜結構節點標題（左側讓出徽記）
197｜.hd.st .idn｜color＝#ffe9b0；opacity＝.8；font-size＝11px；font-weight＝600｜
198｜.emb｜position＝absolute；left＝-15px；top＝-15px；width＝46px；height＝46px；border-radius＝50%；z-index＝6；display＝grid；place-items＝center｜徽記圓章
198｜.emb｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,rgb(var(--g)) 45%,#1b2f6e),#0b1640 72%)｜
198｜.emb｜box-shadow＝0 0 0 3px #c9a24a,0 0 0 4px #4a3512,0 0 16px rgba(var(--g),.8),inset 0 0 9px rgba(0,0,0,.75)｜金環、暗環、光暈、內陰影
199｜.emb svg｜width＝27px；height＝27px；stroke＝#f9e7b0；fill＝none；stroke-width＝1.8；stroke-linecap＝round；stroke-linejoin＝round；filter＝drop-shadow(0 0 4px rgba(255,214,120,.9))｜
200｜.st-Execute .emb svg,.st-Choice .emb svg｜fill＝rgba(255,214,120,.35)｜
201｜.ring｜position＝absolute；pointer-events＝none；border-radius＝50%；border＝2px solid rgba(255,220,130,.95)；box-shadow＝0 0 18px rgba(255,200,100,.85),inset 0 0 14px rgba(255,200,100,.5)；transform＝scale(.2)；opacity＝0；animation＝ringx .9s ease-out forwards；z-index＝1｜擴散環
202｜@keyframes ringx｜0%{transform:scale(.2);opacity:1} 100%{transform:scale(1.35);opacity:0}｜
203｜.node[class*="spawn-"]｜animation-duration＝.85s,4.5s；animation-timing-function＝cubic-bezier(.2,.9,.3,1.15),ease-in-out；animation-iteration-count＝1,infinite｜出場動畫（第 1 個）＋呼吸光（第 2 個）
204｜.node.spawn-If｜animation-name＝spIf,glow｜
204｜.node.spawn-Repeat｜animation-name＝spRepeat,glow｜
204｜.node.spawn-Branch｜animation-name＝spBranch,glow｜
204｜.node.spawn-Execute｜animation-name＝spExecute,glow｜
204｜.node.spawn-Choice｜animation-name＝spChoice,glow｜
204｜.node.spawn-Require｜animation-name＝spRequire,glow｜
204｜.node.spawn-Energy,.node.spawn-Define｜animation-name＝spRise,glow｜
205｜@keyframes spIf｜0%{clip-path:inset(-30px 50% -30px 50%);opacity:0} 55%{opacity:1} 100%{clip-path:inset(-30px -30px -30px -30px)}｜由中線向兩側展開
206｜@keyframes spRepeat｜0%{transform:rotate(-200deg) scale(.15);opacity:0} 70%{transform:rotate(10deg) scale(1.05);opacity:1} 100%{transform:none}｜旋轉放大
207｜@keyframes spBranch｜0%{transform-origin:50% 100%;transform:rotate(-45deg) scaleY(.25);opacity:0} 100%{transform-origin:50% 100%;transform:none;opacity:1}｜
208｜@keyframes spExecute｜0%{transform:translateY(-70px) scale(1.12);opacity:0} 50%{transform:translateY(8px);opacity:1} 68%{box-shadow:0 0 70px rgba(255,120,60,.95),0 0 120px rgba(255,170,80,.5)} 100%{transform:none}｜墜落撞擊
209｜@keyframes spChoice｜0%{transform:scale(0);opacity:0} 60%{transform:scale(1.14);opacity:1} 100%{transform:scale(1)}｜
210｜@keyframes spRequire｜0%{clip-path:inset(-30px -30px 100% -30px);transform:translateY(-14px)} 100%{clip-path:inset(-30px);transform:none}｜由上往下揭開
211｜@keyframes spRise｜0%{transform:translateY(34px) scale(.92);opacity:0} 100%{transform:none;opacity:1}｜
212｜#wrap.quake｜animation＝quake .42s linear｜震動
213｜@keyframes quake｜0%,100%{transform:translate(0,0)} 15%{transform:translate(-2.5px,1.5px) rotate(-.12deg)} 30%{transform:translate(2.5px,-1.5px) rotate(.1deg)} 45%{transform:translate(-1.8px,-1px)} 60%{transform:translate(1.8px,1.2px)} 80%{transform:translate(-.8px,.5px)}｜
214｜.pebble｜position＝absolute；z-index＝40；pointer-events＝none；background＝linear-gradient(135deg,#9a968c,#5d5a54)｜碎石粒子

## 第 215–239 行 頂列懸浮、天空光、徽記清單
215｜註解｜頂列：不要底，文字與按鈕直接懸浮在畫面上｜
216｜#app｜grid-template-rows＝minmax(0,1fr)｜單列
217｜#top｜position＝absolute；left＝0；top＝0；width＝calc(100% - 340px)；height＝50px；z-index＝30；background＝none；border＝0；pointer-events＝none；text-shadow＝0 1px 5px rgba(0,0,30,.9)｜
218｜#top>*｜pointer-events＝auto｜
219｜#right｜grid-row＝1｜
220｜#left｜margin-top＝50px｜
220｜#lscroll｜padding-top＝10px｜
221｜.chips｜top＝12px｜
222｜#app::after｜content＝''；position＝absolute；left＝0；top＝0；right＝0；height＝150px；z-index＝20；pointer-events＝none｜頂部天光
222｜#app::after｜background＝linear-gradient(180deg,rgba(150,200,255,.78) 0%,rgba(95,150,245,.5) 32%,rgba(60,110,225,.2) 68%,transparent 100%)｜
223｜@media(max-width:1000px)｜#top{width:100%}｜
224｜.eng .nm｜white-space＝nowrap｜
224｜.eng.mod｜flex-wrap＝wrap｜
224｜.eng.mod select｜max-width＝80px｜
225｜.pitem.pk-tot｜padding-left＝50px｜
226｜.pitem.pk-tot::before｜display＝none｜
227｜.pitem.pk-tot .emb｜left＝5px；top＝50%；transform＝translateY(-50%)；width＝34px；height＝34px｜
227｜.pitem.pk-tot .emb｜box-shadow＝0 0 0 2px #c9a24a,0 0 0 3px #4a3512,0 0 10px rgba(var(--g),.7),inset 0 0 7px rgba(0,0,0,.75)｜
228｜.pitem.pk-tot .emb svg｜width＝20px；height＝20px｜
229｜.pitem.pk-tot｜--g＝150,190,255｜
229｜.tt-If｜--g＝120,190,255｜
229｜.tt-Repeat｜--g＝110,230,160｜
229｜.tt-Branch｜--g＝255,165,100｜
229｜.tt-Execute｜--g＝255,110,80｜
229｜.tt-Choice｜--g＝215,150,255｜
229｜.tt-Require｜--g＝255,205,90｜
229｜.tt-Energy｜--g＝255,225,110｜
229｜.tt-Define｜--g＝180,140,255｜
230｜.pitem.pk-tot span:not(.emb)｜position＝relative｜
231｜註解｜最精簡：圖騰只留徽記與必要的操作｜
232｜.node .edit>.cap,.node .eng .ap,.node .lb:empty｜display＝none｜
233｜.node .eng.a .ap,.node .eng.mod .ap｜display＝none｜
234｜.hd.st｜min-height＝14px；padding＝3px 10px 3px 40px｜
235｜.node .entry｜color＝#ffe38a；font-size＝12px；text-shadow＝0 0 8px #ffc94a｜
236｜.mdot｜width＝20px；height＝20px；margin-left＝-10px；bottom＝-10px；border-radius＝50%；font-size＝0；line-height＝0｜改為圓點
236｜.mdot｜background＝radial-gradient(circle at 35% 30%,#bcd6ff,#3c6ec8 65%)；box-shadow＝0 0 10px rgba(110,170,255,.9)｜
237｜.mdot.used｜background＝radial-gradient(circle at 35% 30%,#fff3c4,#d9a93a 65%)；box-shadow＝0 0 12px rgba(255,210,100,.9)｜
238｜.node.orphan .emb｜filter＝grayscale(.8) brightness(.7)｜
239｜.node .edit｜margin-top＝6px｜

## 第 240–259 行 能量圖騰：MP 選單、脈搏漣漪
240｜註解｜能量圖騰：MP 選單、脈搏漣漪｜
241｜.mi｜display＝inline-grid；place-items＝center；width＝34px；height＝34px；border-radius＝50%；background＝radial-gradient(circle at 35% 30%,#3a5aa8,#0f1d4d 72%)；box-shadow＝0 0 0 2px #c9a24a,0 0 8px rgba(255,214,120,.45),inset 0 0 6px rgba(0,0,0,.7)｜
242｜.mi svg｜width＝20px；height＝20px；stroke＝#f9e7b0；fill＝none；stroke-width＝1.7；stroke-linecap＝round；stroke-linejoin＝round｜
243｜.mrow｜display＝flex；gap＝10px；justify-content＝center；padding＝8px 6px 2px｜
244｜.mchip｜display＝flex；flex-direction＝column；align-items＝center；gap＝2px；font-size＝10px；color＝#ffe9b0｜
244｜.mchip b｜font-weight＝400｜
245｜#mmenu｜position＝absolute；z-index＝60；width＝262px；padding＝14px 12px 10px；display＝grid；grid-template-columns＝repeat(3,1fr)；gap＝12px 6px；border-radius＝18px；border＝2px solid #c9a24a｜MP 選單
245｜#mmenu｜background＝linear-gradient(160deg,rgba(40,66,140,.96),rgba(14,26,74,.97))｜
245｜#mmenu｜box-shadow＝0 12px 34px rgba(0,0,20,.7),0 0 22px rgba(255,214,120,.3),inset 0 0 0 1px rgba(255,236,170,.2)；transform-origin＝-8px 24px｜
246｜#mmenu::before｜content＝''；position＝absolute；left＝-9px；top＝14px；width＝14px；height＝14px；transform＝rotate(45deg)；background＝#2c4796；border-left＝2px solid #c9a24a；border-bottom＝2px solid #c9a24a｜指向左側的小箭頭
247｜#mmenu.pop｜animation＝mpop .22s cubic-bezier(.2,.9,.3,1.2)｜
248｜@keyframes mpop｜0%{transform:scale(.35);opacity:0} 100%{transform:scale(1);opacity:1}｜
249｜.mit｜display＝flex；flex-direction＝column；align-items＝center；gap＝3px；cursor＝pointer；font-size＝11.5px；color＝#e8eeff；padding＝4px 0；border-radius＝10px；transition＝transform .12s｜
250｜.mit:hover｜transform＝translateY(-2px)；background＝rgba(255,255,255,.08)｜
251｜.mit .mi｜width＝44px；height＝44px｜
251｜.mit .mi svg｜width＝26px；height＝26px｜
252｜.mit.on .mi｜box-shadow＝0 0 0 3px #ffe38a,0 0 16px rgba(255,227,138,.9),inset 0 0 6px rgba(0,0,0,.7)｜
252｜.mit.on b｜color＝#ffe38a｜
253｜.mit.dim｜opacity＝.35；cursor＝not-allowed｜
254｜.mentry｜grid-column＝1/-1；text-align＝center；padding＝5px；border-top＝1px solid rgba(255,214,120,.25)；color＝#ffe38a；font-size＝12px；cursor＝pointer｜
255｜.node.need-mp .emb｜animation＝heart 1.5s ease-in-out infinite｜
256｜.node.need-mp .emb::before,::after｜content＝''；position＝absolute；inset＝-2px；border-radius＝50%；border＝2px solid rgba(255,255,255,.9)；pointer-events＝none；animation＝ripple 2.4s ease-out infinite｜
257｜.node.need-mp .emb::after｜animation-delay＝1.2s｜
258｜@keyframes ripple｜0%{transform:scale(1);opacity:.9} 100%{transform:scale(2.5);opacity:0}｜
259｜@keyframes heart｜0%,100%{transform:scale(1)} 14%{transform:scale(1.16)} 28%{transform:scale(1)} 42%{transform:scale(1.1)} 56%{transform:scale(1)}｜心跳雙拍

## 第 260–297 行 刻印移除鈕、是否圖示、能量色光暈
260｜註解｜刻印的移除鈕：游標靠近右側才出現；是／否改用圖示；能量色光暈｜
261｜.eng｜position＝relative｜
261｜.eng.a,.eng.mod｜padding-right＝24px｜
262｜.eng>.xbtn｜position＝absolute；right＝0；top＝0；bottom＝0；width＝24px；padding＝0；margin＝0；border＝0；border-radius＝0 8px 8px 0；background＝linear-gradient(90deg,transparent,rgba(20,0,10,.55))；color＝#ffd0d0；font-size＝11px；opacity＝0；transition＝opacity .15s；cursor＝pointer｜
263｜.eng>.xbtn:hover｜opacity＝1｜
264｜svg.yn｜width＝18px；height＝18px；vertical-align＝middle；fill＝none；stroke-width＝2.6；stroke-linecap＝round｜是／否圖示
265｜.prow svg.yn｜stroke＝#8df0b0；filter＝drop-shadow(0 0 4px #8df0b0aa)｜
266｜.prow:has(svg.yn path[d^="M6"]) svg.yn｜stroke＝#ff9a9a；filter＝drop-shadow(0 0 4px #ff8080aa)｜path d 以 "M6" 開頭者視為「否」（叉）
266｜.prow.gate svg.yn｜stroke＝#ffd84a；filter＝drop-shadow(0 0 4px #ffd84aaa)；stroke-width＝2.4｜
267｜.node.has-mp｜box-shadow＝0 0 0 3px rgba(var(--g),.35),0 0 40px rgba(var(--g),.7),0 0 80px rgba(var(--g),.35)｜（被第 278 行覆寫）
268｜.node.mglow:not(.has-mp)｜box-shadow＝inset 0 0 0 1px rgba(255,236,170,.22),0 0 34px rgba(var(--mc),.55),0 0 70px rgba(var(--mc),.25),0 8px 26px rgba(0,0,20,.55)｜（被第 276、278 行覆寫）
269｜.node.mglow.sel｜box-shadow＝0 0 0 3px rgba(255,214,110,.45),0 0 44px rgba(var(--mc),.8)｜
270｜.node.mglow .hd.st｜background＝linear-gradient(90deg,rgba(var(--mc),.4),rgba(var(--mc),.08))｜
271｜.emb.spin｜animation＝embspin 1.1s cubic-bezier(.3,.9,.3,1)｜
272｜@keyframes embspin｜0%{transform:rotate(0) scale(1)} 45%{transform:rotate(360deg) scale(1.35)} 100%{transform:rotate(720deg) scale(1)}｜
273｜.node.mburst::after｜display＝block｜
274｜.node.mburst｜animation＝mburst 1.3s ease-out｜（第 281 行改為 none）
275｜@keyframes mburst｜0%{filter:brightness(1)} 30%{filter:brightness(1.5) drop-shadow(0 0 40px rgba(var(--mc,var(--g)),.95))} 100%{filter:brightness(1)}｜
276｜.node.mglow:not(.has-mp)｜box-shadow＝inset 0 0 0 1px rgba(255,236,170,.22),0 0 0 3px rgba(var(--mc),.3),0 0 46px rgba(var(--mc),.8),0 0 100px rgba(var(--mc),.4),0 8px 26px rgba(0,0,20,.55)｜（被第 278 行覆寫）
277｜註解｜漸層混色光暈、火星、選單收縮、清單加高｜
278｜.node.has-mp,.node.mglow:not(.has-mp)｜box-shadow＝inset 0 0 0 1px rgba(255,236,170,.22),0 0 0 2px rgba(var(--mc,var(--g)),.5),0 8px 26px rgba(0,0,20,.55)｜最終生效：光暈改由 .gl 負責
279｜.gl｜position＝absolute；inset＝-20px；border-radius＝34px；filter＝blur(30px)；opacity＝.72；z-index＝-1；pointer-events＝none；animation＝glp 3.6s ease-in-out infinite｜（多數被第 289–295 行覆寫）
280｜@keyframes glp｜50%{opacity:.95;transform:scale(1.04)}｜
281｜.node.mburst｜animation＝none｜
281｜.node.mburst .gl｜animation＝glburst 1.3s ease-out｜
282｜@keyframes glburst（第一版）｜0%{opacity:.72} 25%{opacity:1;transform:scale(1.25)} 100%{opacity:.72;transform:none}｜後被第 292、297 行重定義，以最後一個為準
283｜.spark｜position＝absolute；z-index＝45；pointer-events＝none；border-radius＝2px；transform-origin＝0 50%｜火星粒子
284｜#mmenu.out｜animation＝mout .2s ease-in forwards；pointer-events＝none｜
285｜@keyframes mout｜0%{transform:scale(1);opacity:1} 100%{transform:scale(.3);opacity:0}｜
286｜.pitem.pk-tot｜min-height＝48px；margin＝11px 0；align-items＝center｜
287｜.pitem.pk-tot .emb｜width＝38px；height＝38px｜
288｜#plist｜padding＝6px 0 10px｜
289｜.gl｜-webkit-mask＝linear-gradient(#000 0 0),linear-gradient(#000 0 0)；-webkit-mask-size＝100% 100%,calc(100% - 46px) calc(100% - 46px)；-webkit-mask-position＝0 0,23px 23px；-webkit-mask-repeat＝no-repeat；-webkit-mask-composite＝xor；mask＝同兩層；mask-size＝100% 100%,calc(100% - 46px) calc(100% - 46px)；mask-position＝0 0,23px 23px；mask-repeat＝no-repeat；mask-composite＝exclude｜挖空中心（被第 294 行 mask:none 覆寫）
290｜.gl｜animation＝none!important；opacity＝.85；transform＝none｜
291｜.node.mburst .gl｜animation＝glburst 1.3s ease-out!important｜
292｜@keyframes glburst（第二版）｜0%{opacity:.85} 25%{opacity:1;transform:scale(1.2)} 100%{opacity:.85;transform:none}｜
293｜註解｜光暈改用外擴陰影：邊緣柔和，且只在節點外側｜
294｜.gl｜inset＝0!important；border-radius＝14px!important；background＝none!important；filter＝none!important；-webkit-mask＝none!important；mask＝none!important；opacity＝1!important；z-index＝-1｜最終生效的 .gl
295｜.gl｜box-shadow＝0 0 22px 4px rgba(var(--gc),.85),0 0 60px 22px rgba(var(--gc),.6),0 0 130px 50px rgba(var(--gc),.38)｜三層外擴陰影，顏色由 --gc 提供
296｜.node.mburst .gl｜animation＝glburst 1.3s ease-out!important｜
297｜@keyframes glburst（第三版，最終生效）｜0%{opacity:1} 30%{box-shadow:0 0 34px 12px rgba(var(--gc),1),0 0 90px 34px rgba(var(--gc),.75),0 0 170px 70px rgba(var(--gc),.4)} 100%{opacity:1}｜

## 第 298–300 行 圖示化
298｜註解｜圖示化：圖案徽記、圖示選單、浮動提示｜
299｜.ic,.ico｜display＝inline-grid；place-items＝center；width＝30px；height＝30px；border-radius＝50%；flex＝none；vertical-align＝middle｜
299｜.ic,.ico｜background＝radial-gradient(circle at 35% 30%,#3a5aa8,#0f1d4d 72%)；box-shadow＝0 0 0 2px #c9a24a,0 0 8px rgba(255,214,120,.4),inset 0 0 6px rgba(0,0,0,.7)｜
300｜.ic svg｜fill＝none；stroke＝#f9e7b0；stroke-width＝1.7；stroke-linecap＝round；stroke-linejoin＝round；width＝19px；height＝19px｜

## 本段讀完確認
- 讀取範圍：第 1–300 行，總行數 300（檔案共 1604 行，本段只負責前 300）。
- 讀取區段（Read 工具）：1–75、76–145、146–215、216–300。
- 先檢查過第 1–300 行，沒有超過 2000 字元的行，因此沒用 sed/fold 分段。
- 空行（138、第 142 行起多行規則的續行等）與純括號行不另列。
- 本段沒有 JS，也沒有 @media 以外的條件式；@media 共 3 處（第 19、137、223 行）。
- 不確定或需注意的條目：
  1. （已更正）第 169 行 box-shadow 的轉錄筆誤已修正為與原文一致。
  2. 第 164 行的 `\FE0E` 是 CSS 跳脫（U+FE0E），我照原文保留未轉成字元。
  3. .node.has-mp、.node.mglow、.gl、@keyframes glburst 在多行被重複定義，我標了被哪一行覆寫，實際生效以後出現者為準，但未在瀏覽器驗證（本段之後的行也可能再覆寫）。
  4. .chips 的 top 由 58px 改為 12px（第 221 行），.hd.st 的 min-height／padding 於第 234 行再改，同樣只標註、未實測。
