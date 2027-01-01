# 重用判斷與實例

|用途|使用素材|怎麼放|
|---|---|---|
|節點魔法|R5_totem_energy|依node_instances的可見框居中，不含左欄卡框與文字|
|節點使用條件|R5_totem_conditions|只放三滑桿，外環沿用現有節點圓章|
|節點如果|R5_totem_if|菱形四角小節點保留，外圓章與網格沿用|
|兩個執行節點|R5_totem_execute|同一PNG重用兩次，按各可見框等比縮放|
|衝刺節點|R5_node_dash|來源本身是風流，不能用火焰替代|
|儲存鈕主框與左火焰|reuse/R3_confirm_flame_ring_v1.png|主框沿用，只另疊R5_save_arrow；舊框偏粉且輪廓不是完全一致，不回報全部美術通過|
|未選中頁籤完整細框|目前A_tab_bar_v1|關閉選中底色與暖光；R5_tab_idle只是原圖細線補件，不能單獨當完整閉框|

node_instances的target_visible_rect是人工標定的可見區，不是Widget／命中框。用alpha_bbox求等比fit：k=min(targetW/bboxW,targetH/bboxH)，整張PNG drawW=canvasW*k、drawH=canvasH*k，再扣bbox左上偏移。建議節點圖示亮度1.12為P，需在真背景與曝光下調整，不直接套整張Additive。

目前A_background_v1只是漸層、R3霧偏白紫，不能替代這張basis的橘火雲筆勢，故分離4張背景裝飾。既有267圖示及能量batch10的用途和造型不同，沒有把它們假當這8個結構圖騰。R5-6舊128小圖不足以代表原圖大型線面，本包保留來源形態，但沒有憑空製造高解析細節。
