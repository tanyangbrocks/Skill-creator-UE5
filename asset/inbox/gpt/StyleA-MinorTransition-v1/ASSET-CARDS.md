# 五件素材卡

檔名與同名.layout.json一一對應；尺寸、bbox是實測，動態數值為本次設計起始值，尚未UE驗收。全部RGBA、sRGB、直通Alpha、非平鋪、非九宮格、無命中區、無文字。

## ST_03｜ST_03_ink_wake_black_v1.png

- 功能/造型：次要墨影沿長煙帶左上側成薄紗，灰黑交錯、疏密破口。保留部分灰白結構以對應重繪母圖，不是均勻黑色遮罩。
- 畫布：2048×1024；可見bbox [283, 177, 1426, 661]。
- 來源：approved_smoke_wake.png 原生區域 [45, 35, 1450, 630]，人工近似定位；完整圖提供全長關係，不將該框當精確Alpha。
- 方法：imagegen registered master + deterministic soft chroma/luminance allocation; not independent native art layers。
- 母平面偏移：[0,0]；pivot：[1024,512]。
- Alpha實測上限：0.9922；完全透明像素RGB已清0；畫布邊緣Alpha最大0。
- 圖層：z=1；建議縮放：四層同一等比縮放k；先放回共同平面，再變換，不各自拉成相同畫布。
- 遮擋與狀態：裝飾層不接管滑鼠；內容顯隱由獨立遮罩，不依賴煙完全不透明。
- 動態：見ANIMATION與layout profiles；靜態對位模式各層Alpha乘1，動畫模式有各別gain/lag，不混為一個驗證。
- 證據：proofs/ST_03_compare.png、ASSETS.png；組裝與驗證詳QA。UE待測。

## ST_04｜ST_04_ink_flywhite_v1.png

- 功能/造型：黑墨內較亮飛白及絲狀灰白，提供深底對比；不是完整白霧牆，也不是透明孔。
- 畫布：2048×1024；可見bbox [284, 199, 1413, 637]。
- 來源：approved_smoke_wake.png 原生區域 [70, 65, 1400, 590]，人工近似定位；完整圖提供全長關係，不將該框當精確Alpha。
- 方法：imagegen registered master + deterministic soft chroma/luminance allocation; not independent native art layers。
- 母平面偏移：[0,0]；pivot：[1024,512]。
- Alpha實測上限：0.9922；完全透明像素RGB已清0；畫布邊緣Alpha最大0。
- 圖層：z=2；建議縮放：四層同一等比縮放k；先放回共同平面，再變換，不各自拉成相同畫布。
- 遮擋與狀態：裝飾層不接管滑鼠；內容顯隱由獨立遮罩，不依賴煙完全不透明。
- 動態：見ANIMATION與layout profiles；靜態對位模式各層Alpha乘1，動畫模式有各別gain/lag，不混為一個驗證。
- 證據：proofs/ST_04_compare.png、ASSETS.png；組裝與驗證詳QA。UE待測。

## ST_01｜ST_01_smoke_color_v1.png

- 功能/造型：平滑透光的橘紫彩煙，主體完整，月白/橘色細脊另拆。主形由左下往右上，邊緣細絲羽化，不能當等寬繩。
- 畫布：2048×768；可見bbox [285, 115, 1410, 595]。
- 來源：approved_smoke_wake.png 原生區域 [45, 140, 1500, 620]，人工近似定位；完整圖提供全長關係，不將該框當精確Alpha。
- 方法：imagegen registered master + deterministic soft chroma/luminance allocation; not independent native art layers。
- 母平面偏移：[0,128]；pivot：[1024,384]。
- Alpha實測上限：0.9961；完全透明像素RGB已清0；畫布邊緣Alpha最大0。
- 圖層：z=3；建議縮放：四層同一等比縮放k；先放回共同平面，再變換，不各自拉成相同畫布。
- 遮擋與狀態：裝飾層不接管滑鼠；內容顯隱由獨立遮罩，不依賴煙完全不透明。
- 動態：見ANIMATION與layout profiles；靜態對位模式各層Alpha乘1，動畫模式有各別gain/lag，不混為一個驗證。
- 證據：proofs/ST_01_compare.png、ASSETS.png；組裝與驗證詳QA。UE待測。

## ST_02｜ST_02_front_ridge_v1.png

- 功能/造型：煙帶內明亮的月白與淡橘細絲；保持與主煙對位，不另加大成粗描邊。
- 畫布：2048×768；可見bbox [286, 134, 1381, 575]。
- 來源：approved_smoke_wake.png 原生區域 [45, 280, 1300, 440]，人工近似定位；完整圖提供全長關係，不將該框當精確Alpha。
- 方法：imagegen registered master + deterministic soft chroma/luminance allocation; not independent native art layers。
- 母平面偏移：[0,128]；pivot：[1024,384]。
- Alpha實測上限：0.8784；完全透明像素RGB已清0；畫布邊緣Alpha最大0。
- 圖層：z=4；建議縮放：四層同一等比縮放k；先放回共同平面，再變換，不各自拉成相同畫布。
- 遮擋與狀態：裝飾層不接管滑鼠；內容顯隱由獨立遮罩，不依賴煙完全不透明。
- 動態：見ANIMATION與layout profiles；靜態對位模式各層Alpha乘1，動畫模式有各別gain/lag，不混為一個驗證。
- 證據：proofs/ST_02_compare.png、ASSETS.png；組裝與驗證詳QA。UE待測。

## ST_05｜ST_05_geometry_atlas_v1.png

- 功能/造型：4個空心幾何線框，橘到紫漸層，無實心底；形態與其精確線寬見atlas cell資料。
- 畫布：512×512；可見bbox [40, 46, 429, 422]。
- 來源：approved_smoke_wake.png 原生區域 [620, 195, 155, 98]，人工近似定位；完整圖提供全長關係，不將該框當精確Alpha。
- 方法：precise procedural reconstruction of approved hollow geometry vocabulary。
- 母平面偏移："獨立圖集，不參與母平面對位"；pivot："每格[128,128]"。
- Alpha實測上限：1.0000；完全透明像素RGB已清0；畫布邊緣Alpha最大0。
- 圖層：z=5；建議縮放：依整格24–42畫面px繪製；保留格內透明padding。
- 遮擋與狀態：粒子在最前，內容版裁在內容區；旋轉/淡出不影響命中。
- 動態：見ANIMATION與layout profiles；靜態對位模式各層Alpha乘1，動畫模式有各別gain/lag，不混為一個驗證。
- 證據：proofs/ST_05_compare.png、ASSETS.png；組裝與驗證詳QA。UE待測。

| 格 | 名稱 | 像素裁切 | UV(x,y,w,h) |
|---|---|---|---|
| 0 | diamond | [0,0,256,256] | [0,0,0.5,0.5] |
| 1 | triangle | [256,0,256,256] | [0.5,0,0.5,0.5] |
| 2 | faceted_triangle | [0,256,256,256] | [0,0.5,0.5,0.5] |
| 3 | slender_shard | [256,256,256,256] | [0.5,0.5,0.5,0.5] |

