# spec-P2：index.html 第 301–540 行逐行規格

格式：行號｜選擇器或函式｜屬性＝值｜意義或用途
說明：本段為 CSS 後段（301–530）、`</style>`（531）、`</head><body>` 與頂部 HTML（532–540）。本段內沒有 JS、沒有 @media。數值與顏色照原文。

## 301–319 圖示、細節、提示、MP 選單

301｜.ic.sm｜width＝26px；height＝26px｜小圖示方塊
301｜.ic.sm svg｜width＝16px；height＝16px｜小圖示內 SVG
302｜.ic.sel｜cursor＝pointer｜可選圖示
302｜.ic.sel:hover｜box-shadow＝0 0 0 2px #ffe38a,0 0 14px rgba(255,227,138,.9),inset 0 0 6px rgba(0,0,0,.7)｜三層：2px 亮黃環、14px 外光暈、內陰影
303｜.ic.xs2｜width＝22px；height＝22px｜
303｜.ic.xs2 svg｜width＝14px；height＝14px｜
304｜.ic.ei｜width＝34px；height＝34px｜刻印圖示（紅）
304｜.ic.ei｜background＝radial-gradient(circle at 35% 30%,#ffb78a,#7d1620 75%)｜色標 #ffb78a 起、#7d1620 於 75%
304｜.ic.ei｜box-shadow＝0 0 0 2px #fff4dc,0 0 10px rgba(255,240,215,.7),inset 0 0 6px rgba(60,0,0,.6)｜三層
305｜.ic.ei svg｜width＝21px；height＝21px；stroke＝#fff6e6｜
306｜.eng.a.fl .ic.ei｜background＝radial-gradient(circle at 35% 30%,#6fe0c8,#0f4a58 75%)｜流程刻印青玉色；色標 75% 在 #0f4a58
306｜.eng.a.fl .ic.ei｜box-shadow＝0 0 0 2px #d8b868,0 0 8px rgba(80,220,200,.6),inset 0 0 6px rgba(0,30,40,.6)｜金邊＋青光＋內陰影
307｜.eng.a .nm｜display＝none｜動作刻印隱藏名稱
308｜.eng.a:not(.fl)::before,.eng.a.fl::before｜display＝none｜隱藏前置偽元素
309｜.eng.a:not(.fl),.eng.a.fl｜padding-left＝7px；gap＝6px；align-items＝center｜
310｜.pitem.pk-ico｜padding-left＝50px；min-height＝44px；align-items＝center｜左清單圖示項
311｜.pitem .ic.pl｜position＝absolute；left＝8px；top＝50%；transform＝translateY(-50%)；width＝30px；height＝30px｜清單項圖示絕對置中
312｜.pitem.pk-act .ic.pl｜background＝radial-gradient(circle at 35% 30%,#ffb78a,#7d1620 75%)；box-shadow＝0 0 0 2px #fff4dc,0 0 8px rgba(255,240,215,.6)｜動作類
313｜.pitem.pk-flow .ic.pl｜background＝radial-gradient(circle at 35% 30%,#6fe0c8,#0f4a58 75%)；box-shadow＝0 0 0 2px #d8b868｜流程類
314｜#tip｜position＝fixed；z-index＝200；display＝none；pointer-events＝none；max-width＝260px；padding＝4px 10px；border-radius＝8px；font-size＝12px；color＝#ffeec4；background＝rgba(10,18,50,.96)；border＝1px solid #c9a24a；box-shadow＝0 4px 14px rgba(0,0,20,.6)；white-space＝pre-wrap｜浮動提示
315｜#pmenu｜position＝fixed；z-index＝150；padding＝14px 12px 10px；display＝grid；gap＝12px 6px；border-radius＝18px；border＝2px solid #c9a24a｜修飾選單
315｜#pmenu｜background＝linear-gradient(160deg,rgba(40,66,140,.97),rgba(14,26,74,.98))｜
315｜#pmenu｜box-shadow＝0 12px 34px rgba(0,0,20,.7),0 0 22px rgba(255,214,120,.3)；transform-origin＝-8px 24px｜
316｜#pmenu.pop｜animation＝mpop .22s cubic-bezier(.2,.9,.3,1.2)｜彈出；keyframes mpop 不在本段（本段僅引用）
317｜#pmenu.out｜animation＝mout .2s ease-in forwards；pointer-events＝none｜收起；keyframes mout 不在本段
318｜#pmenu .mit small｜font-size＝10px；color＝#ffd27a；margin-top＝-2px｜
319｜#pmenu .mi｜width＝44px；height＝44px｜
319｜#pmenu .mi svg｜width＝26px；height＝26px｜

## 320–343 左側面板：圖示方塊

320｜註解｜左側面板：圖示方塊（每列兩個，名稱在下，點數／等級放浮動提示）｜
321｜#plist｜display＝grid；grid-template-columns＝1fr 1fr；gap＝10px；padding＝6px 2px 12px｜每列兩格
322｜#plist .acc｜grid-column＝1/-1｜折疊標題橫跨兩欄
323｜.pitem.tile｜flex-direction＝column；align-items＝center；justify-content＝flex-start；gap＝6px；margin＝0；padding＝12px 4px 8px；min-height＝92px；text-align＝center；min-width＝0｜
324｜.pitem.tile .tn｜font-size＝12px；line-height＝1.25；max-height＝2.5em；overflow＝hidden；display＝-webkit-box；-webkit-line-clamp＝2；-webkit-box-orient＝vertical；word-break＝break-all｜名稱最多兩行
325｜.pitem.tile small｜display＝none｜
326｜.pitem.tile::before,.pitem.tile::after｜width＝6px；height＝6px｜
327｜.pitem.tile>.ic,.pitem.tile>.emb｜position＝static；transform＝none；width＝46px；height＝46px；margin＝0；left＝auto；top＝auto；flex＝none｜覆寫 311 的絕對置中（同樣的 .pitem .ic.pl 規則被 tile 內覆寫為靜態）
328｜.pitem.tile>.ic svg,.pitem.tile>.emb svg｜width＝28px；height＝28px｜
329｜.pitem.tile.pk-tot｜padding-left＝4px｜覆寫 310 的 padding-left:50px 對圖騰類（4px）
330｜.pitem.tile.pk-act,.pk-flow,.pk-mod,.pk-calc（完整為 .pitem.tile.pk-act,.pitem.tile.pk-flow,.pitem.tile.pk-mod,.pitem.tile.pk-calc）｜padding＝12px 4px 8px；margin＝0；border-radius＝10px；font-weight＝400；clip-path＝none；font-family＝inherit；text-shadow＝none；color＝#e8eeff｜清掉舊形狀
331｜.pitem.tile.pk-act｜background＝linear-gradient(160deg,rgba(125,22,32,.6),rgba(40,16,30,.7))；border＝1px solid #fff4dc99｜
332｜.pitem.tile.pk-flow｜background＝linear-gradient(160deg,rgba(15,74,88,.65),rgba(10,30,44,.7))；border＝1px solid #d8b86899｜
333｜.pitem.tile.pk-mod｜background＝linear-gradient(160deg,color-mix(in srgb,var(--c) 40%,rgba(10,20,50,.8)),rgba(10,20,50,.7))；border＝1px solid color-mix(in srgb,var(--c) 60%,transparent)；margin-left＝0｜
334｜.pitem.tile.pk-calc｜background＝linear-gradient(160deg,rgba(20,70,100,.7),rgba(8,24,50,.75))；border＝1px solid #4de2ff88｜
335｜.pitem .ic.mic｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 70%,#fff),color-mix(in srgb,var(--c) 45%,#0b1640) 75%)；box-shadow＝0 0 0 2px var(--c),0 0 8px color-mix(in srgb,var(--c) 60%,transparent)｜被 340 同選擇器覆寫 background，再被 343 覆寫；box-shadow 保留
336｜.pitem .ic.cic｜background＝radial-gradient(circle at 35% 30%,#2f8fb5,#0a2a4a 75%)；box-shadow＝0 0 0 2px #4de2ff,0 0 8px rgba(77,226,255,.5)｜運算類
337｜.pitem.tile.pk-act .ic.ei,.pitem.tile.pk-flow .ic.ei｜position＝static；width＝46px；height＝46px｜
338｜.pitem.tile.lock｜opacity＝.5；filter＝grayscale(.5)｜鎖定
339｜.pitem.tile.pk-mod::before,.pitem.tile.pk-mod::after｜display＝none｜
340｜.pitem .ic.mic｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 55%,#25407f),color-mix(in srgb,var(--c) 35%,#0b1640) 75%)｜覆寫 335 的 background
341｜.pitem .ic.mic svg text｜fill＝#fff6d8｜
342｜.pitem.tile.pk-calc::before,::after,.pitem.tile.pk-act::before,::after｜display＝none｜
343｜.pitem .ic.mic｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 32%,#25407f),color-mix(in srgb,var(--c) 18%,#0b1640) 75%)｜最終生效，覆寫 335、340（色混比 32%/#25407f、18%/#0b1640 於 75%）

## 345–352 修飾列

346｜.eng.mod::before｜display＝none !important｜
347｜.eng.mod｜padding＝2px 24px 2px 6px；gap＝5px；flex-wrap＝nowrap；align-items＝center｜
348｜.eng.mod .ic.mic｜width＝24px；height＝24px；background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 60%,#25407f),color-mix(in srgb,var(--c) 28%,#0b1640) 78%)；box-shadow＝0 0 0 2px var(--c),0 0 7px color-mix(in srgb,var(--c) 55%,transparent),inset 0 0 5px rgba(0,0,0,.6)｜選擇器特異性高於 343，於修飾列內生效
349｜.eng.mod .ic.mic svg｜width＝15px；height＝15px；stroke＝#fff8e0｜
350｜.eng.mod .ic.sel｜width＝22px；height＝22px｜
350｜.eng.mod .ic.sel svg｜width＝14px；height＝14px｜
351｜.eng.mod input.num｜width＝42px｜
352｜.pitem .ic.mic svg｜stroke＝#fff8e0｜

## 354–360 運算插槽 ✕

355｜.xs｜position＝relative｜
355｜.xs:has(>.xbtn)｜padding-right＝20px｜
356｜.xs>.xbtn｜position＝absolute；right＝0；top＝0；bottom＝0；width＝20px；padding＝0；margin＝0；border＝0；border-radius＝0 6px 6px 0；background＝linear-gradient(90deg,transparent,rgba(20,0,10,.6))；color＝#ffd0d0；font-size＝11px；opacity＝0；transition＝opacity .15s；cursor＝pointer；clip-path＝none｜游標靠近才顯示
357｜.xs>.xbtn:hover｜opacity＝1｜
359｜.xs.m｜border＝1px solid #ffb86a；background-color＝rgba(255,170,90,.1)｜
360｜.xs.hot｜clip-path＝none !important；border-radius＝6px !important；outline＝2px solid #fff；outline-offset＝1px；box-shadow＝0 0 14px #fff,inset 0 0 8px rgba(255,255,255,.5) !important；background-color＝rgba(255,255,255,.22) !important｜拖曳命中

## 362–370 修飾二維擺放

363｜.ablock｜display＝grid；grid-auto-columns＝max-content；gap＝3px 4px；align-items＝center；justify-items＝start；position＝relative；margin＝2px 0｜
364｜.ablock>.eng.a｜width＝auto；padding-right＝28px !important｜
365｜.eng.mod.chip｜margin＝0；padding＝2px 17px 2px 4px；border-radius＝16px；gap＝3px；flex-wrap＝nowrap｜覆寫 347 的 padding
366｜.eng.mod.chip::after｜display＝none｜
367｜.eng.mod.chip>.xbtn｜width＝16px；border-radius＝0 16px 16px 0｜覆寫 356 的 width:20px、border-radius
368｜.eng.mod.chip input.num｜width＝34px｜覆寫 351 的 42px；再被 438 覆寫
369｜.mcell｜width＝34px；height＝28px；border＝2px dashed rgba(255,235,170,.55)；border-radius＝16px；background＝rgba(255,255,255,.06)｜空格位
370｜.mcell.hot｜border-style＝solid；border-color＝#fff；background＝rgba(255,255,255,.28)；box-shadow＝0 0 12px #fff｜

## 372–380 細節接孔（圖騰右側）

373｜.node .prow｜position＝absolute；left＝100%；margin＝0 0 0 4px；padding＝0；border＝0；background＝none；width＝30px；height＝30px；min-height＝0；display＝block｜
374｜.node .prow>span｜position＝absolute；inset＝0；display＝grid；place-items＝center；border-radius＝50%；background＝radial-gradient(circle at 35% 30%,#2c4d3f,#0e1f1a 75%)；color＝#bfe9cf；font-size＝10px；box-shadow＝0 0 8px rgba(95,207,143,.5)｜border 與 box-shadow 之後被 427 覆寫
375｜.node .prow.gate>span｜background＝radial-gradient(circle at 35% 30%,#5a4a1c,#201a08 75%)；box-shadow＝0 0 8px rgba(232,194,76,.55)｜門檻（被 428、427 覆寫）
376｜.node .prow svg.yn｜width＝19px；height＝19px｜
376｜.node .prow svg.yn.num｜stroke＝none；color＝#8df0b0｜
377｜.node .prow .dot｜position＝absolute；inset＝-2px；right＝auto；top＝-2px；margin＝0；width＝34px；height＝34px；border-radius＝50%；background＝transparent；border＝2px solid #5fcf8f；cursor＝crosshair；box-sizing＝border-box｜
378｜.node .prow.gate .dot｜border-color＝#e8c24c｜
379｜.node .prow .dot.used｜background＝rgba(95,207,143,.22)｜
379｜.node .prow.gate .dot.used｜background＝rgba(232,194,76,.25)｜
380｜.node .prow .dot:hover｜box-shadow＝0 0 12px #fff｜被 432 覆寫

## 382–387 折疊動畫

382｜.accb｜grid-column＝1/-1；display＝grid；grid-template-rows＝0fr；transition＝grid-template-rows .32s ease｜
383｜.accb.open｜grid-template-rows＝1fr｜
384｜.accin｜min-height＝0；overflow＝hidden；display＝grid；grid-template-columns＝1fr 1fr；gap＝10px；padding＝0 2px｜
385｜.accb.open .accin｜padding＝4px 2px 2px｜
386｜.acc .ar｜transition＝transform .25s｜
386｜.acc.open .ar｜transform＝rotate(90deg)｜
387｜.ic.grab｜cursor＝grab｜
387｜.ic.grab:active｜cursor＝grabbing｜

## 389–402 刻印分頁與切換滑動

390｜.chips｜gap＝8px；top＝14px｜top 被 476 的 68px !important 覆寫
391｜.chips .ct｜width＝34px；height＝34px；padding＝0；display＝grid；place-items＝center；border＝2px solid var(--c)；border-left＝2px solid var(--c)；border-radius＝50%；margin-left＝6px｜
391｜.chips .ct｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 28%,#1b2f66),#0b1640 78%)；box-shadow＝0 0 6px color-mix(in srgb,var(--c) 45%,transparent),inset 0 0 6px rgba(0,0,0,.6)；transition＝transform .15s,box-shadow .15s｜
392｜.chips .ct:hover｜transform＝scale(1.1)｜
393｜.chips .ct .ic｜width＝26px；height＝26px；background＝none；box-shadow＝none｜
393｜.chips .ct .ic svg｜width＝18px；height＝18px；stroke＝var(--c)｜
394｜.chips .ct.on｜background＝radial-gradient(circle at 35% 30%,color-mix(in srgb,var(--c) 70%,#fff),color-mix(in srgb,var(--c) 40%,#0b1640) 80%)；box-shadow＝0 0 14px var(--c),inset 0 0 6px rgba(0,0,0,.4)｜
395｜.chips .ct.on .ic svg｜stroke＝#fff｜
397｜#plist,#chips｜transition＝transform .2s ease,opacity .2s ease｜
398｜#plist.out-l,#chips.out-l｜transform＝translateX(-70px)；opacity＝0｜
399｜#plist.out-r,#chips.out-r｜transform＝translateX(70px)；opacity＝0｜
400｜#plist.pre-r,#chips.pre-r｜transform＝translateX(70px)；opacity＝0；transition＝none｜
401｜#plist.pre-l,#chips.pre-l｜transform＝translateX(-70px)；opacity＝0；transition＝none｜
402｜#formSel .ic｜width＝30px；height＝30px｜被 528 覆寫為 34px

## 404–425 右側面板

405｜#main｜grid-column＝1/-1｜
406｜#app>#right｜position＝absolute；right＝0；top＝0；bottom＝0；width＝340px；z-index＝25；background＝none !important；padding＝60px 18px 14px；box-sizing＝border-box；pointer-events＝none｜padding 被 485 的 padding-top:6px !important 覆寫上側
407｜#right>*｜pointer-events＝auto｜
408｜#right｜text-shadow＝0 1px 5px rgba(0,0,30,.95),0 0 10px rgba(0,0,30,.6)｜
409｜#right.fadein>*｜animation＝rfade .45s ease both｜
410｜@keyframes rfade｜from＝opacity:0;transform:translateY(8px)；to＝opacity:1;transform:none｜
411｜.apbadge｜position＝relative；width＝92px；height＝92px；margin＝4px auto 2px；display＝grid；place-items＝center；border-radius＝50%；text-align＝center｜width/height 被 453 覆寫為 96px，再被 486 覆寫為 67px；display 被 453 覆寫為 flex
411｜.apbadge｜background＝radial-gradient(circle at 35% 30%,rgba(58,90,168,.75),rgba(15,29,77,.7) 72%)；box-shadow＝0 0 0 3px #c9a24a,0 0 18px rgba(255,214,120,.55),inset 0 0 12px rgba(0,0,0,.6)｜
412｜.apbadge b｜font-size＝30px；color＝#fff1c4；line-height＝1｜font-size 被 454 覆寫為 32px，再被 487 覆寫為 23px
412｜.apbadge small｜position＝absolute；bottom＝13px；font-size＝10px；color＝#e8d29a｜position 被 455 覆寫為 static !important；font-size 被 455 覆寫 11px，再被 487 覆寫 9px
413｜.apbadge .apring｜position＝absolute；inset＝-8px；border-radius＝50%；border＝1px dashed rgba(255,225,150,.6)；animation＝aprot 24s linear infinite｜inset 被 456 覆寫 -7px，再被 488 覆寫 -5px !important
414｜@keyframes aprot｜to＝transform:rotate(360deg)｜
415｜.aplv｜text-align＝center；font-size＝12px；color＝#cfe0ff；margin-bottom＝10px｜被 457、489 覆寫 margin、font-size
416｜.rsec｜display＝flex；align-items＝center；gap＝8px；margin＝8px 0 4px｜
416｜.rsec .rl｜color＝#9fb8ee；font-size＝12px；letter-spacing＝.1em｜
417｜.rsec input｜width＝78px｜
418｜.mprow｜display＝flex；align-items＝center；gap＝8px；margin＝3px 0；font-size＝13px｜
418｜.mprow .mi｜width＝30px；height＝30px｜
418｜.mprow .mi svg｜width＝18px；height＝18px｜
418｜.mprow b｜margin-left＝auto；color＝#ffe9a8｜
419｜.stline｜display＝flex；align-items＝center；gap＝6px；margin＝8px 0；font-size＝12.5px｜
420｜.sti｜width＝22px；height＝22px；fill＝none；stroke-width＝2.2；stroke-linecap＝round；stroke-linejoin＝round｜
420｜.sti.ok｜stroke＝#6ff0a0｜
420｜.sti.e｜stroke＝#ff8a8a｜
420｜.sti.w｜stroke＝#ffd84a｜
421｜.stline b.err｜color＝#ff9a9a｜
421｜.stline b.warn｜color＝#ffe07a｜
421｜.stt｜color＝#cfe0ff；margin-left＝4px｜
422｜.jsond｜margin＝10px 0｜
422｜.jsond summary｜list-style＝none；cursor＝pointer；width＝32px；height＝32px；display＝grid；place-items＝center；border-radius＝50%；background＝radial-gradient(circle at 35% 30%,#3a5aa8,#0f1d4d 72%)；box-shadow＝0 0 0 2px #c9a24a,0 0 8px rgba(255,214,120,.4)｜width/height/background/box-shadow 被 494 的 !important 覆寫
423｜.jsond summary::-webkit-details-marker｜display＝none｜
423｜.jsond summary svg｜width＝18px；height＝18px；fill＝none；stroke＝#f9e7b0；stroke-width＝1.8；stroke-linecap＝round；stroke-linejoin＝round｜stroke 被 496 的 #fff !important 覆寫
424｜.jsond[open] summary｜box-shadow＝0 0 0 2px #ffe38a,0 0 14px rgba(255,227,138,.8)｜被 495 覆寫
425｜#trash｜right＝352px｜

## 426–440 接孔金邊、懸空刻印

427｜.node .prow>span｜border＝3px solid transparent；background＝radial-gradient(circle at 35% 30%,#2c4d3f,#0e1f1a 75%) padding-box,var(--gold) border-box；box-shadow＝0 0 8px rgba(255,214,120,.35),inset 0 0 5px rgba(0,0,0,.6)｜覆寫 374 的 background、box-shadow；--gold 變數定義不在本段
428｜.node .prow.gate>span｜background＝radial-gradient(circle at 35% 30%,#5a4a1c,#201a08 75%) padding-box,var(--gold) border-box｜覆寫 375
429｜.node .prow::before｜content＝''；position＝absolute；left＝-11px；top＝50%；width＝13px；height＝10px；margin-top＝-5px；background＝var(--gold)；clip-path＝polygon(0 0,70% 15%,100% 50%,70% 85%,0 100%)；filter＝drop-shadow(0 0 3px rgba(255,214,120,.5))｜箭頭形把手
430｜.node .prow .dot｜border-color＝transparent｜覆寫 377/378 的 border-color（含 gate 因 378 特異性較高：.node .prow.gate .dot 仍保留 #e8c24c，除非未使用時透明；此處不確定，見末段）
430｜.node .prow .dot.used｜border-color＝rgba(255,235,170,.55)；background＝none；box-shadow＝0 0 12px rgba(255,235,170,.55)｜覆寫 379
431｜.node .prow.gate .dot.used｜background＝none｜覆寫 379 的 gate 版
432｜.node .prow .dot:hover｜border-color＝#fff；box-shadow＝0 0 14px #fff｜覆寫 380
434｜.float｜position＝absolute；z-index＝3；padding＝6px 8px；border-radius＝14px；background＝rgba(16,30,72,.45)；border＝1px dashed rgba(255,235,170,.5)；box-shadow＝0 0 14px rgba(150,190,255,.35)；cursor＝grab；animation＝floatin .3s ease｜懸空刻印
435｜.float.k-mod｜padding＝4px 5px；border-radius＝20px｜
436｜.float .ablock｜margin＝0｜
437｜@keyframes floatin｜from＝transform:scale(.7);opacity:0；to＝transform:none;opacity:1｜
438｜.eng.mod.chip input.num｜flex＝none；min-width＝34px；width＝38px｜覆寫 368 的 width:34px
439｜.float .eng.a .ap,.float .eng.mod .ap｜display＝none｜
440｜.float .eng.a｜color＝#fff｜

## 442–456 其他

443｜.node .mdot｜left＝46px !important；margin-left＝-10px !important｜主流程接點靠左
445｜.pitem.tile.pk-flow .ic.ei｜background＝radial-gradient(circle at 35% 30%,#6fe0c8,#0f4a58 75%)；box-shadow＝0 0 0 2px #d8b868,0 0 8px rgba(80,220,200,.6),inset 0 0 6px rgba(0,30,40,.6)｜青玉色
447｜.msg>div,.msg.e>div,.msg.w>div｜padding＝5px 12px；border-radius＝8px；border＝1px solid #c9a24a；background＝rgba(10,18,50,.96)；color＝#ffeec4；font-size＝12.5px；box-shadow＝0 4px 14px rgba(0,0,20,.6)；white-space＝pre-wrap｜與 #tip 同風格
450｜#app>#right::before｜content＝''；position＝absolute；inset＝0；z-index＝-1；pointer-events＝none；backdrop-filter＝blur(10px) saturate(1.15)；-webkit-backdrop-filter＝blur(10px) saturate(1.15)｜霧感底
450｜#app>#right::before｜background＝linear-gradient(90deg,rgba(235,244,255,0) 0%,rgba(220,234,255,.3) 28%,rgba(210,228,255,.42) 100%)；-webkit-mask-image＝linear-gradient(90deg,transparent 0%,#000 30%)；mask-image＝linear-gradient(90deg,transparent 0%,#000 30%)｜左緣漸隱
451｜#app>#right｜isolation＝isolate｜
453｜.apbadge｜display＝flex !important；flex-direction＝column；align-items＝center；justify-content＝center；gap＝3px；width＝96px；height＝96px；margin＝16px auto 8px !important｜覆寫 411；width/height 無 !important，被 486 的 !important 再覆寫
454｜.apbadge b｜font-size＝32px；line-height＝1｜
455｜.apbadge small｜position＝static !important；font-size＝11px；line-height＝1｜
456｜.apbadge .apring｜inset＝-7px｜
457｜.aplv｜margin＝10px 0 14px !important｜

## 458–466 左面板收合

459｜#main｜transition＝grid-template-columns .32s ease｜
460｜#main.lc｜grid-template-columns＝0px 1fr｜
461｜#left｜transition＝transform .32s ease,opacity .25s；will-change＝transform｜
462｜#left.collapsed｜transform＝translateX(-100%)；opacity＝0；pointer-events＝none｜
463｜.tabs｜display＝flex；align-items＝center；gap＝6px｜
463｜.tabs .sw｜flex＝1｜
464｜.lcol｜flex＝none；width＝28px；height＝28px；display＝grid；place-items＝center；padding＝0；border-radius＝50%；cursor＝pointer；background＝radial-gradient(circle at 35% 30%,#3a5aa8,#0f1d4d 72%)；border＝0；box-shadow＝0 0 0 2px #c9a24a,0 0 8px rgba(255,214,120,.4)｜width/height/radius/background/box-shadow 被 498 的 #lcol !important 覆寫
465｜.lcol svg｜width＝16px；height＝16px；fill＝none；stroke＝#f9e7b0；stroke-width＝2.2；stroke-linecap＝round；stroke-linejoin＝round｜
466｜.lcol:hover｜box-shadow＝0 0 0 2px #ffe38a,0 0 14px rgba(255,227,138,.9)｜

## 468–482 上方列

469｜#status｜display＝none !important｜
470｜#app｜--lw＝272px｜
470｜#app.lc｜--lw＝0px｜
471｜#tmid｜position＝absolute；left＝calc(var(--lw) + (100% - var(--lw))/2)；top＝0；height＝50px；transform＝translateX(-50%)；display＝flex；align-items＝center；gap＝6px；transition＝left .32s ease｜gap 被 481 的 2px !important 覆寫
472｜#tmid .dots｜gap＝7px｜
473｜#tright｜position＝absolute；right＝14px；top＝0；height＝50px；display＝flex；align-items＝center；gap＝6px｜
474｜.iconbtn｜width＝34px；height＝30px；display＝grid；place-items＝center；padding＝0｜
475｜.iconbtn svg｜width＝18px；height＝18px；fill＝none；stroke＝currentColor；stroke-width＝2；stroke-linecap＝round；stroke-linejoin＝round｜
476｜.chips｜top＝68px !important｜覆寫 390 的 top:14px
479｜#lcol｜position＝fixed；top＝66px；left＝calc(var(--lw) + 8px)；z-index＝40；transition＝left .32s ease｜left/top 被 498 覆寫（left:var(--lw) !important；top:58px !important）
480｜#lcol svg｜transition＝transform .3s｜
480｜#lcol.flip svg｜transform＝rotate(180deg)｜
481｜#tmid｜gap＝2px !important｜覆寫 471
482｜#tmid .dots｜margin-left＝8px｜

## 484–500 右側調整

485｜#app>#right｜padding-top＝6px !important｜覆寫 406 的 padding-top:60px
486｜.apbadge｜width＝67px !important；height＝67px !important；margin＝4px auto 4px !important；gap＝2px !important｜覆寫 453
487｜.apbadge b｜font-size＝23px !important｜
487｜.apbadge small｜font-size＝9px !important｜
488｜.apbadge .apring｜inset＝-5px !important｜
489｜.aplv｜margin＝6px 0 10px !important；font-size＝11px !important｜
490｜.mpsum｜margin＝6px 0｜
490｜.mpsum .mi｜cursor＝pointer｜
490｜.mpsum .mi:hover｜box-shadow＝0 0 0 2px #ffe38a,0 0 12px rgba(255,227,138,.8)｜
491｜.mpsum input｜margin-left＝auto；width＝82px；text-align＝right｜
492｜#mpop｜position＝fixed；z-index＝200；min-width＝190px；padding＝8px 10px；border-radius＝10px；background＝rgba(10,18,50,.96)；border＝1px solid #c9a24a；box-shadow＝0 6px 18px rgba(0,0,20,.6)；color＝#ffeec4；font-size＝13px；text-shadow＝none｜box-shadow 被 506 覆寫
493｜.mpi｜display＝flex；align-items＝center；gap＝8px；margin＝4px 0｜
493｜.mpi .mi｜width＝28px；height＝28px｜
493｜.mpi .mi svg｜width＝16px；height＝16px｜
493｜.mpi b｜margin-left＝auto；color＝#ffe9a8｜
494｜.jsond summary｜width＝30px !important；height＝30px !important；background＝rgba(255,255,255,.16) !important；box-shadow＝inset 0 0 0 1px rgba(255,255,255,.35) !important；backdrop-filter＝blur(6px)；-webkit-backdrop-filter＝blur(6px)；transition＝background .15s｜覆寫 422
495｜.jsond summary:hover,.jsond[open] summary｜background＝rgba(255,255,255,.3) !important；box-shadow＝inset 0 0 0 1px rgba(255,255,255,.6) !important｜覆寫 424
496｜.jsond summary svg｜stroke＝#fff !important｜覆寫 423
498｜#lcol｜width＝20px !important；height＝48px !important；border-radius＝0 12px 12px 0 !important；background＝rgba(255,255,255,.18) !important；box-shadow＝inset 0 0 0 1px rgba(255,255,255,.35) !important；backdrop-filter＝blur(6px)；-webkit-backdrop-filter＝blur(6px)；left＝var(--lw) !important；top＝58px !important｜覆寫 464、479
499｜#lcol:hover｜background＝rgba(255,255,255,.32) !important｜
500｜#lcol svg｜width＝14px !important；height＝14px !important；stroke＝#fff !important｜

## 502–518 MP 清單與 JSON

503｜#mpop｜transform-origin＝right top｜
504｜#mpop.pop｜animation＝mpop .24s cubic-bezier(.2,.9,.3,1.2)｜
505｜#mpop.out｜animation＝mout .2s ease-in forwards；pointer-events＝none｜
506｜#mpop｜box-shadow＝0 6px 18px rgba(0,0,20,.6),0 0 16px rgba(255,214,120,.35)｜覆寫 492
507｜#mpop .mpi｜animation＝mpiin .3s ease both｜
507｜#mpop .mpi:nth-child(2)｜animation-delay＝.05s｜
507｜#mpop .mpi:nth-child(3)｜animation-delay＝.1s｜第 1 個無延遲
508｜@keyframes mpiin｜from＝opacity:0;transform:translateX(10px)；to＝opacity:1;transform:none｜
510｜.sumhd｜display＝flex；align-items＝center；justify-content＝space-between；margin-top＝10px｜
510｜.sumhd h4｜margin＝0｜
511｜.jbtn｜width＝30px；height＝30px；display＝grid；place-items＝center；padding＝0；border-radius＝50%；cursor＝pointer；background＝rgba(255,255,255,.16)；border＝0；box-shadow＝inset 0 0 0 1px rgba(255,255,255,.35)；backdrop-filter＝blur(6px)；-webkit-backdrop-filter＝blur(6px)；transition＝background .15s｜
512｜.jbtn svg｜width＝18px；height＝18px；fill＝none；stroke＝#fff；stroke-width＝1.8；stroke-linecap＝round；stroke-linejoin＝round｜
513｜.jbtn:hover,.jbtn.on｜background＝rgba(255,255,255,.3)；box-shadow＝inset 0 0 0 1px rgba(255,255,255,.6)｜
514｜#jsonbox｜display＝grid；grid-template-rows＝0fr；transition＝grid-template-rows .3s ease｜
514｜#jsonbox.open｜grid-template-rows＝1fr｜
515｜#jsonbox .jin｜min-height＝0；overflow＝hidden｜
517｜#undo:disabled,#redo:disabled｜opacity＝1｜
518｜#zoomLbl｜color＝inherit !important；opacity＝1｜

## 520–530 名稱框、技能組小珠、形態按鈕

521｜#top input#name｜width＝218px !important｜
522｜.gdot｜width＝11px !important；height＝11px !important；background＝radial-gradient(circle at 35% 30%,#fff,#a9d4ff 55%,#4f86d6) !important；opacity＝.45；transform＝scale(.85)；box-shadow＝none；transition＝opacity .2s,transform .2s,box-shadow .2s｜
523｜.gdot:hover｜opacity＝.8｜
524｜.gdot.on｜opacity＝1；transform＝scale(1.2)；box-shadow＝0 0 8px #bfe0ff,0 0 14px rgba(150,200,255,.7)｜
527｜#formSel｜position＝absolute；top＝0；height＝50px；display＝flex；align-items＝center｜left 由 JS 設定（不在本段）
528｜#formSel .ic｜width＝34px；height＝34px；background＝radial-gradient(circle at 35% 30%,rgba(210,230,255,.75),rgba(96,140,235,.7) 65%,rgba(60,90,200,.7)) !important；box-shadow＝0 0 16px rgba(150,200,255,.75),inset 0 0 8px rgba(255,255,255,.35) !important；transition＝box-shadow .2s,transform .2s｜覆寫 402 的 30px
529｜#formSel .ic:hover｜box-shadow＝0 0 22px rgba(190,225,255,.95),inset 0 0 10px rgba(255,255,255,.5) !important；transform＝scale(1.06)｜
530｜#formSel .ic svg｜stroke＝#fff；width＝20px；height＝20px｜

## 531–540 結尾與頂部 HTML

531｜</style>｜CSS 結束｜
532｜</head>｜｜
533｜<body>｜｜
534｜<div id="app">｜應用根容器｜
535｜button#lcol.lcol｜data-tip＝收合面板；內含 svg viewBox＝0 0 24 24，path d＝M12 6 6 12l6 6M19 6l-6 6 6 6｜左面板收合鈕（雙箭頭）
536｜div#top｜頂部列容器｜
537｜button#back.iconbtn｜data-tip＝返回；svg viewBox＝0 0 24 24，path d＝M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3｜返回鈕
538｜input#name｜placeholder＝輸入技能整構名稱（必填）｜名稱框
538｜button#dice｜title＝隨機抽名字；內容＝🎲｜
539｜span#formSel｜空容器｜形態按鈕由 JS 填入
540｜span#tmid｜內含 button#undo（title＝上一步（Ctrl+Z），內容＝↶）、button#redo（title＝重做（Ctrl+Y），內容＝↷）、span.dots#dots｜此行未結束 span#tmid，閉合在第 541 行之後（範圍外）

## 本段讀完確認

- 讀取起訖：第 301 行至第 540 行，總計 240 行。
- 讀取區段：301–370、371–440、441–490、491–540（共四次 Read，無跳讀）。
- 超長行：先以 awk 檢查本段每行長度，無任何行超過 1800 字元，不需 fold 分段。
- 本段沒有 @media，沒有 JS 函式。
- 不確定的條目：
  1. 430 行 `.node .prow .dot{border-color:transparent}` 與 378 行 `.node .prow.gate .dot{border-color:#e8c24c}`：後者特異性較高，gate 的 dot 未使用時是否仍顯示 #e8c24c 邊框，依 CSS 特異性應是（#e8c24c 保留），需在瀏覽器確認。
  2. 316、317、504、505 引用的 `@keyframes mpop`、`mout` 不在本段，內容需查本段之外。
  3. `--gold`、`--c` 變數的定義不在本段。
  4. 540 行的 span#tmid 在本段結束時尚未閉合。
  5. 335 與 340、343 同選擇器多次覆寫 background，最終生效為 343，box-shadow 來自 335。
