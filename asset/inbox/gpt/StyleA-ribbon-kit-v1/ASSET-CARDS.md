# 逐件素材卡

所有顏色直接採PNG，不再任意Tint；可見範圍見 layout.json 的 alpha_bbox。字體、圖示、幾何與互動由程式另做。

## R_body_thin_v1.png

- 尺寸：2048×128；來源：reference/A_07_world-create.png 的 [270, 888, 610, 98]。
- 方法：imagegen reference redraw; centroid straightening; source-derived canonical 128px ports; Y-resample variation。
- 平鋪：X。Alpha上限：0.9922；上下全透明列：20/22。
- 可見包圍框：[0,20,2048,86]（原生像素，不能代替layout尺寸）。
- 亮芯錨點：[0,64]；量測FWHM 48px。
- 對照：proofs/R_body_thin_v1_compare.png；三連排：proofs/R_body_thin_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_body_med_v1.png

- 尺寸：2048×256；來源：reference/A_07_world-create.png 的 [270, 888, 610, 98]。
- 方法：imagegen reference redraw; centroid straightening; source-derived canonical 128px ports; Y-resample variation。
- 平鋪：X。Alpha上限：0.9922；上下全透明列：40/45。
- 可見包圍框：[0,40,2048,171]（原生像素，不能代替layout尺寸）。
- 亮芯錨點：[0,128]；量測FWHM 95px。
- 對照：proofs/R_body_med_v1_compare.png；三連排：proofs/R_body_med_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_body_thick_v1.png

- 尺寸：2048×384；來源：reference/A_07_world-create.png 的 [270, 888, 610, 98]。
- 方法：imagegen reference redraw; centroid straightening; source-derived canonical 128px ports; Y-resample variation。
- 平鋪：X。Alpha上限：0.9922；上下全透明列：59/67。
- 可見包圍框：[0,59,2048,258]（原生像素，不能代替layout尺寸）。
- 亮芯錨點：[0,192]；量測FWHM 144px。
- 對照：proofs/R_body_thick_v1_compare.png；三連排：proofs/R_body_thick_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_head_single_v1.png

- 尺寸：1600×640；來源：reference/A_07_world-create.png 的 [810, 805, 330, 175]。
- 方法：imagegen reference redraw; aspect-preserving fit; tail bend alignment; med profile graft。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：76/95。
- 可見包圍框：[14,76,1394,469]（原生像素，不能代替layout尺寸）。
- 入口：[0,474]，接合滿量點：[120,474]，切線+X，重疊120px；量測亮芯95px。
- 對照：proofs/R_head_single_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_head_double_v1.png

- 尺寸：1800×700；來源：reference/A_01_title.png 的 [1000, 730, 450, 240]。
- 方法：imagegen reference redraw; aspect-preserving fit; tail bend alignment; med profile graft。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：64/39。
- 可見包圍框：[14,64,1615,597]（原生像素，不能代替layout尺寸）。
- 入口：[0,590]，接合滿量點：[120,590]，切線+X，重疊120px；量測亮芯95px。
- 對照：proofs/R_head_double_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_head_rise_v1.png

- 尺寸：1400×900；來源：reference/A_08_world-generating.png 的 [1065, 500, 521, 345]。
- 方法：imagegen reference redraw; aspect-preserving fit; tail bend alignment; med profile graft。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：38/55。
- 可見包圍框：[14,38,1306,807]（原生像素，不能代替layout尺寸）。
- 入口：[0,774]，接合滿量點：[120,774]，切線+X，重疊120px；量測亮芯95px。
- 對照：proofs/R_head_rise_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_veil_light_v1.png

- 尺寸：2048×512；來源：reference/A_07_world-create.png 的 [0, 760, 380, 232]。
- 方法：imagegen reference redraw; filament-weighted alpha attenuation; canonical64px seam bands。
- 平鋪：X。Alpha上限：0.4510；上下全透明列：217/8。
- 可見包圍框：[0,217,2048,287]（原生像素，不能代替layout尺寸）。
- 置於流帶下方；位置由每頁版面決定，未指定的頁面不要猜。
- 對照：proofs/R_veil_light_v1_compare.png；三連排：proofs/R_veil_light_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_veil_dense_v1.png

- 尺寸：2048×512；來源：reference/A_05_character-review.png 的 [300, 865, 700, 127]。
- 方法：imagegen reference redraw; filament-weighted alpha attenuation; canonical64px seam bands。
- 平鋪：X。Alpha上限：0.6627；上下全透明列：144/111。
- 可見包圍框：[0,144,2048,257]（原生像素，不能代替layout尺寸）。
- 置於流帶下方；位置由每頁版面決定，未指定的頁面不要猜。
- 對照：proofs/R_veil_dense_v1_compare.png；三連排：proofs/R_veil_dense_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_btn_primary_wisp_left_v1.png

- 尺寸：125×96；來源：reference/A_07_world-create.png 的 [1225, 859, 125, 96]。
- 方法：source native pixels; polygon+warm-chroma approximate alpha recovery。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：2/14。
- 可見包圍框：[13,2,55,80]（原生像素，不能代替layout尺寸）。
- 貼合點：[24,68]；align inner flame root to left capsule bend, tangent down/right。
- 對照：proofs/R_btn_primary_wisp_left_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_btn_primary_wisp_right_v1.png

- 尺寸：118×96；來源：reference/A_07_world-create.png 的 [1448, 859, 118, 96]。
- 方法：source native pixels; polygon+warm-chroma approximate alpha recovery。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：53/15。
- 可見包圍框：[0,53,101,28]（原生像素，不能代替layout尺寸）。
- 貼合點：[94,76]；align curl foot to lower-right capsule tangent, tangent left/right。
- 對照：proofs/R_btn_primary_wisp_right_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_btn_primary_flame_edge_v1.png

- 尺寸：512×48；來源：reference/A_07_world-create.png 的 [1340, 928, 170, 22]。
- 方法：source native pixels; polygon+warm-chroma approximate alpha recovery; 1:1 repeat, seam blend。
- 平鋪：X。Alpha上限：1.0000；上下全透明列：13/24。
- 可見包圍框：[0,13,512,11]（原生像素，不能代替layout尺寸）。
- 貼合點：[0,24]；align centerline to border, tangent +X。
- 對照：proofs/R_btn_primary_flame_edge_v1_compare.png；三連排：proofs/R_btn_primary_flame_edge_v1_tile3.png。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

## R_tab_selected_wisp_v1.png

- 尺寸：128×72；來源：reference/A_15_skill-space.png 的 [570, 10, 66, 30]。
- 方法：byte-identical reuse of A18_ruyi_tab_upper_v3.png, no regeneration。
- 平鋪：無；保留等比。Alpha上限：1.0000；上下全透明列：16/23。
- 可見包圍框：[6,16,96,33]（原生像素，不能代替layout尺寸）。
- 貼合點：[58,36]；upper-right selected tab finishing curl。
- 對照：proofs/R_tab_selected_wisp_v1_compare.png；接合圖/整體圖見 PREVIEW。
- 測試：尺寸/RGBA通過；視覺相似度待人工；UE待測。

