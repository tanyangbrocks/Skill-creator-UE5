# 來源與原圖核對

本輪附件「給GPT_第三輪素材需求.zip」SHA256：15bb2856981459fcd00e3192a6109a35bac50485126782a0bc1eabf284bde743。實際讀取本輪需求、12張R3附件、完整A01/A07/A14/A15及規範快照。沒有把Claude文字描述當看圖。

## 完整圖

- `sources/reference/A_01_title.png`：4159b0305738c2ca2500c9461c2d792960d8fde9c2abfed3c5e87265daa98adf
- `sources/reference/A_07_world-create.png`：cccbc6592fb33405b555de16eb61c50c322b44ca31430e279bc69f0ac9cbfdfd
- `sources/reference/A_14_personal-panel.png`：60bd587b704980ecc07057c2e23c12ee629901db1360f8f185ad58a1634ace56
- `sources/reference/A_15_skill-space.png`：09fe81782ce6ee724eb3a42983aee19d5ff77da4e606c32e3cf4cbb05c95fe5a

R3附件A14/A15完整圖的檔案hash與v9副本不同，但轉sRGB並解碼RGBA後逐通道完全相同（最大差0）；本輪引用的輪廓未混入另一版圖。兩個檔案版本均保留，原附件在sources/reference/claude。

## 近圖實際配準

| Claude近圖 | 母圖 | 配準native crop [x,y,w,h] | RGB平均絕對通道差（0–255） |
| --- | --- | --- | --- |
| R3-1_A07_confirm_ref_x3.png | A_07_world-create.png | [1170, 830, 440, 150] | 1.174 |
| R3-2_A15_title_frame_ref_x3.png | A_15_skill-space.png | [0, 60, 380, 130] | 1.478 |
| R3-4_A01_enter_ref_x3.png | A_01_title.png | [620, 480, 340, 220] | 0.743 |
| R3-5_A07_inputs_ref_x3.png | A_07_world-create.png | [150, 110, 480, 190] | 1.022 |

上表差值是0–255通道尺度的絕對差，非本輪素材的相似度分數。裁圖以3倍重採樣，少量插值差異保留；R3-1右端原母圖外側以黑填。配準程式結果見sources/crop-registration.json。控制項2倍並排使用相同native裁區；三件霧另用layout記錄的來源rect。

## 生成與技術分離

7件均先以實際參考送入imagegen，完整prompt及檔名記錄在sources/generation-log.json。候選原檔保留sources/generated，非正式assets。

| 候選 | 退回/採用範圍 |
| --- | --- |
| 整圈確認鈕 | 候選光暈與筆厚不同；正式用原圖筆勢分離，並技術處理重複邊 |
| 第二列框 | 候選下邊過厚、輪廓不同；正式用原圖暖筆＋薄紫接線補接 |
| 上緣、左下、左緣霧 | 候選偏厚紗/霧牆，分布不符；正式按來源曲勢分離並重定Alpha |
| 進入遊戲 | 候選只用於文字/雲遮擋區的細節補紋，整體仍依原輪廓與可見脈紋 |
| 輸入細網 | 候選實心膜過多；正式分離原圖細絲，不使用候選填色 |

## 分離界線

原圖只有合併RGB，不能唯一反推前景Alpha與被字遮擋的底紋。用估計背景、選區、色彩/高頻分離和局部修補取得新層；所有完全透明RGB已清零。原圖1倍細節經重採樣交到指定canvas，不宣稱新造出原生2倍細節。

離線組裝先清除指定舊目標：控制項用局部估計cleanplate，霧用另存scope mask，之後真正畫新PNG。文字、既有雲、星點和非目標背景只作上下文；中間cleanplate另存proofs/cleanplates供查，不是原圖未改冒充成果。背景估算本身可能產生色差，不能由全圖差分推導素材已通過。

## 仍需保留的差異

- 確認鈕：中段Repeat剖面處理與原圖局部光/筆絲有差。
- 第二列：上接線、上左弧為技術補接；完整畫布放置高度85native，不是舊區域72.4或一律75。
- 霧：只做要求的三件共用，主要追蹤A15曲勢。A14分布不同，未達原圖逐像素一致；不把改opacity當形態相同。
- 進入遊戲：被文字和雲遮擋的脈紋屬補紋；細框為技術重建。
- 輸入細網：名稱欄為主，種子欄重用同圖，有原圖差異。

本包完成參考定位、正式素材、配置與離線對照；「同位2倍看不出差別」與UE驗收仍未通過，不把它們寫成已達成。
