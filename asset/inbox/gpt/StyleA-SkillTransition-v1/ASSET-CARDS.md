# 逐件素材卡

所有PNG均為sRGB RGBA straight alpha，命中區皆無；裝飾不吃輸入。alpha_gt4的bbox為含端點[xmin,ymin,xmax,ymax]，不是draw rect。圖中沒有文字，字級／基線欄不適用。沒有hover/pressed材質狀態，只有進出場時間軸。

## assets/SK01_membrane.png｜紫色薄膜

- 來源定位：核准六幕圖02/05整片紫膜內層；參考裁區見REFERENCE-MAP。
- 畫布：[1536, 1024]；可見bbox：[67, 55, 1461, 963]。
- 工法：imagegen reference-based generation; Sharp contain resize, 16px edge feather and alpha<=3 cleanup。生成來源位於sources；沿用原檔名：本次新生成。
- 輪廓與紋理：alpha=0.9mem；半透明折紋，原圖更偏薄絲，本圖較柔霧。色調維持紫／洋紅／桃橘，光暈已含於PNG，Shader不再套強Bloom。
- 配置與裁切：UV隨曲面三角形映射；非平鋪、非九宮格。詳見DESIGN公式／ANIMATION時間軸。元件隨球或膜綁定，不隨工具列移動。
- 局部合成：SK01在網格下；SK02覆膜的上下邊；SK03在球右前方；SK04在SK05之上。整個overlay以viewport裁切。
- 尺寸適配：等比fit，球與墨捲固定比例；膜依程序mesh形變。文字與按鈕不在素材內，避讓由真實UI層處理。
- Alpha：新圖四邊0、alpha<=3清零、透明RGB0；沿用圖原樣保留，來源驗收不是本輪重新認證。
- 驗證：proofs實際組裝、QA.json尺寸與alpha；UE/DPI與母圖視覺驗收待做。

## assets/SK02_ridge.png｜前緣亮脊

- 來源定位：核准六幕圖02曲面上、下外緣；參考裁區見REFERENCE-MAP。
- 畫布：[1536, 512]；可見bbox：[35, 185, 1498, 310]。
- 工法：imagegen reference-based generation; Sharp contain resize, 16px edge feather and alpha<=3 cleanup。生成來源位於sources；沿用原檔名：本次新生成。
- 輪廓與紋理：alpha=0.9mem；桃橘核心、紫色薄暈；只有邊緣，無整頁底色。色調維持紫／洋紅／桃橘，光暈已含於PNG，Shader不再套強Bloom。
- 配置與裁切：取Y160..339；U按弧長0..1走一次；映射帶寬40。詳見DESIGN公式／ANIMATION時間軸。元件隨球或膜綁定，不隨工具列移動。
- 局部合成：SK01在網格下；SK02覆膜的上下邊；SK03在球右前方；SK04在SK05之上。整個overlay以viewport裁切。
- 尺寸適配：等比fit，球與墨捲固定比例；膜依程序mesh形變。文字與按鈕不在素材內，避讓由真實UI層處理。
- Alpha：新圖四邊0、alpha<=3清零、透明RGB0；沿用圖原樣保留，來源驗收不是本輪重新認證。
- 驗證：proofs實際組裝、QA.json尺寸與alpha；UE/DPI與母圖視覺驗收待做。

## assets/SK03_ink_finish.png｜牽引墨絲／收筆

- 來源定位：核准六幕圖05牽引及06球右側小捲；參考裁區見REFERENCE-MAP。
- 畫布：[1024, 342]；可見bbox：[38, 112, 985, 225]。
- 工法：imagegen reference-based generation; Sharp contain resize, 16px edge feather and alpha<=3 cleanup。生成來源位於sources；沿用原檔名：本次新生成。
- 輪廓與紋理：430–550ms總alpha曲線；生成筆畫偏寬，非細線捲的完全復原。色調維持紫／洋紅／桃橘，光暈已含於PNG，Shader不再套強Bloom。
- 配置與裁切：固定比例draw200×67，anchor=O+(55,−22)。詳見DESIGN公式／ANIMATION時間軸。元件隨球或膜綁定，不隨工具列移動。
- 局部合成：SK01在網格下；SK02覆膜的上下邊；SK03在球右前方；SK04在SK05之上。整個overlay以viewport裁切。
- 尺寸適配：等比fit，球與墨捲固定比例；膜依程序mesh形變。文字與按鈕不在素材內，避讓由真實UI層處理。
- Alpha：新圖四邊0、alpha<=3清零、透明RGB0；沿用圖原樣保留，來源驗收不是本輪重新認證。
- 驗證：proofs實際組裝、QA.json尺寸與alpha；UE/DPI與母圖視覺驗收待做。

## assets/SK04_orb_ring.png｜沿用圓球環

- 來源定位：核准六幕圖01/06球外細環；參考裁區見REFERENCE-MAP。
- 畫布：[600, 600]；可見bbox：沿用來源圓形，透明padding保留。
- 工法：existing delivered asset copied byte-identical。生成來源位於sources；沿用原檔名：A09_orb_ring_600_v2.png。
- 輪廓與紋理：透明中央，原有橘紫外暈；沿用v2，非本次新生成。色調維持紫／洋紅／桃橘，光暈已含於PNG，Shader不再套強Bloom。
- 配置與裁切：固定170×170，以O為中心；無九宮格。詳見DESIGN公式／ANIMATION時間軸。元件隨球或膜綁定，不隨工具列移動。
- 局部合成：SK01在網格下；SK02覆膜的上下邊；SK03在球右前方；SK04在SK05之上。整個overlay以viewport裁切。
- 尺寸適配：等比fit，球與墨捲固定比例；膜依程序mesh形變。文字與按鈕不在素材內，避讓由真實UI層處理。
- Alpha：新圖四邊0、alpha<=3清零、透明RGB0；沿用圖原樣保留，來源驗收不是本輪重新認證。
- 驗證：proofs實際組裝、QA.json尺寸與alpha；UE/DPI與母圖視覺驗收待做。

## assets/SK05_orb_interior.png｜沿用球內紫紋

- 來源定位：核准六幕圖01/06圓球內層；參考裁區見REFERENCE-MAP。
- 畫布：[600, 600]；可見bbox：沿用來源圓形，透明padding保留。
- 工法：existing delivered asset copied byte-identical。生成來源位於sources；沿用原檔名：A10_orb_interior_circle_600_v2.png。
- 輪廓與紋理：自身透明邊，原圖內紋不完全相同；本次短過場不旋轉。色調維持紫／洋紅／桃橘，光暈已含於PNG，Shader不再套強Bloom。
- 配置與裁切：固定136×136，以O為中心，位於環下。詳見DESIGN公式／ANIMATION時間軸。元件隨球或膜綁定，不隨工具列移動。
- 局部合成：SK01在網格下；SK02覆膜的上下邊；SK03在球右前方；SK04在SK05之上。整個overlay以viewport裁切。
- 尺寸適配：等比fit，球與墨捲固定比例；膜依程序mesh形變。文字與按鈕不在素材內，避讓由真實UI層處理。
- Alpha：新圖四邊0、alpha<=3清零、透明RGB0；沿用圖原樣保留，來源驗收不是本輪重新認證。
- 驗證：proofs實際組裝、QA.json尺寸與alpha；UE/DPI與母圖視覺驗收待做。

## 程序元件對照

|ID|輪廓／色光|配置及動態|證據／狀態|
|--|--|--|--|
|P01曲面|左尖、右展的寬橢球膜；退出起伏折回薄盤|DESIGN point(u,v)，32×16三角網|runtime與proofs已離線畫；UE待做|
|P02網格|15條橫向、16條縱向曲線，0.9px紫細線|同point，alpha0.45mem，不閃爍|runtime已畫|
|P03幾何|6片3三角3菱形，細線不填色|DESIGN逐項種子、尺寸、轉向及alpha|runtime已畫|
|P04光核|月白中心、紫色柔暈|ANIMATION半徑20與漸層stop|runtime已畫|
|P05回流亮點|最多6顆暖亮點，半徑3、暈9|70–300ms，正式應沿真實圖路徑|demo直線fallback，UE圖路徑待接|
|P06目標內容|既有技能節點、連線、工具與摘要|內容／工具分開alpha，先準備後淡入|demoScene佔位，正式UI不在此包|

牽引墨絲在收膜期間可沿上／下邊各少量採用SK02本身細絲；SK03只作歸球末尾捲頭，避免將寬捲頭鋪滿兩邊。這是拆件後的實作分工。
