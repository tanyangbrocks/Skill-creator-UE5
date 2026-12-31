# 圖層座標表

父畫布 2048×1024；draw_rect=[左,上,寬,高]，anchor_canvas 是父畫布像素座標。原生 alpha_bbox 不可直接當父畫布座標。

|ID|Z|PNG|繪製框|中心|
|---|---:|---|---|---|
|V01_halo_outer|10|assets/V01_halo_outer.png|[840, 108, 380, 234]|[1042, 247]|
|V02_halo_inner|11|assets/V02_halo_inner.png|[878, 118, 338, 212]|[1042, 247]|
|V03_axes|12|assets/V03_axes.png|[735, 222, 617, 695]|[1042, 247]|
|G02_deity|20|assets/G02_deity.png|[481, 136, 1243, 557]|[1042, 247]|
|G03_fissure|30|assets/G03_fissure.png|[1017, 374, 62, 367]|[1054, 564]|
|G04_puncture|31|assets/G04_puncture.png|[545, 740, 149, 123]|[631, 787]|
|G01_lettering|40|assets/G01_lettering.png|[53, 305, 1887, 540]|[1024, 512.5]|
|G05_shard_1|50|assets/G05_shard_1.png|[1483, 478, 51, 34]|[1509.5, 495.75]|
|G05_shard_2|50|assets/G05_shard_2.png|[1529, 474, 37, 29]|[1547.25, 489.25]|
|G05_shard_3|50|assets/G05_shard_3.png|[1454, 628, 100, 57]|[1504, 657.75]|
|G05_shard_4|50|assets/G05_shard_4.png|[1543, 656, 80, 47]|[1583.25, 680.75]|
|G05_shard_5|50|assets/G05_shard_5.png|[1557, 613, 45, 38]|[1579.75, 631.5]|
|G05_shard_6|50|assets/G05_shard_6.png|[1605, 592, 35, 36]|[1623.75, 609.5]|
|G06_pearl|51|assets/G06_pearl.png|[706, 629, 44, 44]|[728, 651]|
|G07_fairy_1|52|assets/G07_fairy_1.png|[1927, 496, 49, 42]|[1953, 519]|
|G07_fairy_2|52|assets/G07_fairy_2.png|[1895, 567, 44, 34]|[1923, 589]|
|V04_mote_1|53|assets/V04_motes.png|[1895, 497, 8, 8]|[1899.5, 501]|
|V04_mote_2|53|assets/V04_motes.png|[1905, 516, 8, 8]|[1909.2, 520]|
|V04_mote_3|53|assets/V04_motes.png|[1897, 534, 8, 8]|[1901.5, 538.5]|
|V04_mote_4|53|assets/V04_motes.png|[1921, 542, 8, 8]|[1925.4, 546.1700000000001]|
|V04_mote_5|53|assets/V04_motes.png|[1950, 559, 8, 8]|[1954.5, 563.29]|
|V04_mote_6|53|assets/V04_motes.png|[1892, 624, 8, 8]|[1896.8, 628.5]|

六個光點的 source_crop 使用 layout.json 指定的 8×8 子區，UV 分別除以共用圖的實際寬高；不要把整張共用圖重複繪製六次。

M01_highlights.png 是灰階掃光遮罩；M01_highlights_overlay.png 是預覽用、RGB 增益不超過 1.15 的著色層；M02_glitch_bands.png 是故障限制遮罩。三者不計入 assets 的 17 張執行貼圖。

v2新增技術圖M03..M09，均為1944×809原生座標、放在父畫布(52,108)，不是新增靜態字身Widget；通道及用途見UE-INTEGRATION.md。
