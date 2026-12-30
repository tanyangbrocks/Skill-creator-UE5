# 逐件卡與原位對照

所有欄位坐標為原生px；source_rect是來源區域，draw_rect是原位使用示例。遮罩/透明資料見layout，同名JSON可直接查。

## R_body_thin_v2.png

- 需求：R2-2；尺寸2048×128；bbox [0,16,2048,96]。
- 來源A07，區域[270,888,610,98]；原位drawRect [270,888,610,98]。
- 方法：reference imagegen soft-core redraw; straightening; vertical fit; exact legacy endpoint profile。
- Alpha峰值0.9961；tile X；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[0,64]；沿用v1端面，重疊120，見INTEGRATION。
- 同原位2倍對照：proofs/R_body_thin_v2_same_position_2x.png；疊圖：proofs/R_body_thin_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。直條對照只看紋理；彎曲原位請另看A07_body_same_position_2x。

## R_body_med_v2.png

- 需求：R2-2；尺寸2048×256；bbox [0,32,2048,193]。
- 來源A07，區域[270,888,610,98]；原位drawRect [270,888,610,98]。
- 方法：reference imagegen soft-core redraw; straightening; vertical fit; exact legacy endpoint profile。
- Alpha峰值0.9961；tile X；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[0,128]；沿用v1端面，重疊120，見INTEGRATION。
- 同原位2倍對照：proofs/R_body_med_v2_same_position_2x.png；疊圖：proofs/R_body_med_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。直條對照只看紋理；彎曲原位請另看A07_body_same_position_2x。

## R_body_thick_v2.png

- 需求：R2-2；尺寸2048×384；bbox [0,47,2048,290]。
- 來源A07，區域[270,888,610,98]；原位drawRect [270,888,610,98]。
- 方法：reference imagegen soft-core redraw; straightening; vertical fit; exact legacy endpoint profile。
- Alpha峰值0.9961；tile X；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[0,192]；沿用v1端面，重疊120，見INTEGRATION。
- 同原位2倍對照：proofs/R_body_thick_v2_same_position_2x.png；疊圖：proofs/R_body_thick_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。直條對照只看紋理；彎曲原位請另看A07_body_same_position_2x。

## R_side_fog_left_v1.png

- 需求：R2-3；尺寸430×992；bbox [0,112,309,879]。
- 來源A07，區域[0,0,430,992]；原位drawRect [0,0,430,992]。
- 方法：independent reference redraw; violet palette cap and inner-edge alpha fade。
- Alpha峰值0.6510；tile 無；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[0,0,430,992]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_side_fog_left_v1_same_position_2x.png；疊圖：proofs/R_side_fog_left_v1_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_side_fog_right_v1.png

- 需求：R2-3；尺寸430×992；bbox [176,86,254,900]。
- 來源A07，區域[1156,0,430,992]；原位drawRect [1156,0,430,992]。
- 方法：independent reference redraw; violet palette cap and inner-edge alpha fade。
- Alpha峰值0.6510；tile 無；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[1156,0,430,992]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_side_fog_right_v1_same_position_2x.png；疊圖：proofs/R_side_fog_right_v1_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_btn_primary_wisp_left_v2.png

- 需求：R2-4；尺寸250×192；bbox [11,9,163,165]。
- 來源A07，區域[1225,859,125,96]；原位drawRect [1225,859,125,96]。
- 方法：reference high-resolution redraw; warm-ridge alpha isolation; antialiased downsample to 2x source-size。
- Alpha峰值1.0000；tile 無；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[48,136]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_btn_primary_wisp_left_v2_same_position_2x.png；疊圖：proofs/R_btn_primary_wisp_left_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_btn_primary_wisp_right_v2.png

- 需求：R2-4；尺寸236×192；bbox [5,90,199,60]。
- 來源A07，區域[1448,859,118,96]；原位drawRect [1448,859,118,96]。
- 方法：reference high-resolution redraw; warm-ridge alpha isolation; antialiased downsample to 2x source-size。
- Alpha峰值1.0000；tile 無；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[188,152]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_btn_primary_wisp_right_v2_same_position_2x.png；疊圖：proofs/R_btn_primary_wisp_right_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_btn_primary_flame_edge_v2.png

- 需求：R2-5；尺寸512×48；bbox [0,9,512,31]。
- 來源A07，區域[1340,928,170,22]；原位drawRect [1340,928,170,22]。
- 方法：reference continuous edge redraw; centered fit; canonical tile seam。
- Alpha峰值0.9922；tile X；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[0,24]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_btn_primary_flame_edge_v2_same_position_2x.png；疊圖：proofs/R_btn_primary_flame_edge_v2_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_tab_stroke_A14_v1.png

- 需求：R2-6；尺寸512×64；bbox [8,8,446,46]。
- 來源A14，區域[35,59,205,29]；原位drawRect [35,59,205,29]。
- 方法：source whole-stroke alpha recovery, text exclusion and uniform resample; original curl preserved; no old small-curl assembly。生成候選未採用：sources/tab14_raw.png。
- Alpha峰值1.0000；tile 無；九宮格否，專用拉伸規則{"mode":"horizontal-only","tail":[0,307.2],"fixed_right":[307.2,512],"instruction":"left 60% can stretch in X; right 40% retains uniform scale; do not stretch Y"}。
- 接點/尺度：[35,59,205,29]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_tab_stroke_A14_v1_same_position_2x.png；疊圖：proofs/R_tab_stroke_A14_v1_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_tab_capsule_A15_v1.png

- 需求：R2-6；尺寸640×96；bbox [8,8,623,79]。
- 來源A15，區域[397,14,232,72]；原位drawRect [397,14,232,72]。
- 方法：source complete selected-tab alpha recovery; text/center removed; fixed-cap horizontal middle extension。生成候選未採用：sources/tab15_raw.png。
- Alpha峰值1.0000；tile 無；九宮格否，專用拉伸規則{"mode":"three-column horizontal","left_fixed":96,"right_fixed":144,"center":[96,496],"instruction":"scale caps uniformly at target height, stretch only middle in X; transparent center"}。
- 接點/尺度：[397,14,232,72]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_tab_capsule_A15_v1_same_position_2x.png；疊圖：proofs/R_tab_capsule_A15_v1_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

## R_orb_inner_waves_v1.png

- 需求：R2-7；尺寸600×600；bbox [8,58,583,536]。
- 來源A15，區域[30,360,280,290]；原位drawRect [42.49,378.49,251.02,251.02]。
- 方法：source pixels recovered through two reference-traced soft band masks; estimated-background alpha recovery; circle containment。生成候選未採用：sources/orb_raw.png。
- Alpha峰值0.9922；tile 無；九宮格否，專用拉伸規則"無"。
- 接點/尺度：[300,300]；見INTEGRATION相應段落。
- 同原位2倍對照：proofs/R_orb_inner_waves_v1_same_position_2x.png；疊圖：proofs/R_orb_inner_waves_v1_overlay_2x.png。
- 技術檢查通過；視覺與UE待驗收。

