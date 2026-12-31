# 逐件素材卡

## 共用使用規則

位置基準：1254×1254，左上原點，事件中心O=(600,650)。rect均是「透明畫布的draw rect」，不是內容bbox；下表bbox是實際PNG Alpha>0的量測結果。所有外觀PNG使用正常Straight Alpha、Clamp、無平鋪、無九宮格、hit=false。尺寸變化跟整組前景等比，只有C12以徑向程序使用；不自動增粗小線。無文字／字體適用項。各層前後與遮擋見UE-INTEGRATION，所有動態及三變化見ANIMATION。

繪製位置=click+(rect.xy−O)×S；尺寸=rect.wh×S，S=80/1050或64/1050。筆絲pivotUV=(O−rect.xy)/rect.wh，其餘(.5,.5)。pivot可以超出PNG邊界，不能強行夾到[0,1]；例如C04原點接近左下角。每件本輪已組裝；UE未驗，非互動按鈕，沒有hover/selected/disabled狀態。全域低動態／取消見ANIMATION。

## C01_core

月白實心小核＋暖橙粉柔暈。128畫布中心(64,64)，亮核r9、暈r53；SVG stop為#FFF5D9／#FFE8B8／#FFC18F／#F29ABD，末端透明。不是文字或額外標誌。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C01_core.png |
| PNG畫布 | 128×128px |
| 實際可見bbox | 11, 11, 106, 106（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 548, 598, 104, 104 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C02_flash

四臂尖星，中央收窄後連結四向長尖。256中心(128,128)，尖端約20／236；#FFF9E9主形，#FFAE80的3px模糊底光Alpha .65。臂形是尖芒，不是四個獨立粒子。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C02_flash.png |
| PNG畫布 | 256×256px |
| 實際可見bbox | 16, 16, 225, 224（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 472, 522, 256, 256 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C03_tech_ring

700中心(350,350)，主r278線寬8px，副r270線寬1.5px且Alpha .55；三段角[-81,25]、[37,145]、[157,268]度。各段起點+12/+17/+22度各一刻度，r289→306，2px寬。三枚填色貼環斜片一體在PNG，非額外漂散菱晶。SVG能量色由#FF9A31→#F673BD→#A72EDF沿左上至右下，斜片有1.5px淡亮線。正角順時針。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C03_tech_ring.png |
| PNG畫布 | 700×700px |
| 實際可見bbox | 44, 64, 588, 568（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 250, 300, 700, 700 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C04_color_ink

從左下細根向右上彎起，寬窄交替，末端小如意捲與旁瓣；橘桃亮脊、洋紅轉層、深紫底尾及飛白。不是均勻霓虹繩。原圖近圖引導的透明生成件，16px安全邊與原生crop記在config；顯露由獨立progress控制。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C04_color_ink.png |
| PNG畫布 | 768×640px |
| 實際可見bbox | 16, 27, 736, 586（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 583, 205, 552, 460 |
| pivot UV | 0.030797, 0.967391 |
| 來源方法 | reference-guided imagegen isolation + largest connected alpha component cleanup + uniform fit |
| 進度遮罩 | masks/C04_color_ink_progress.png |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

進度折線（本貼圖px，沿程累積長度；最近線段投影換R）：(25,620) → (220,500) → (390,370) → (470,220) → (560,150) → (700,90)。Alpha0區valid0；不拿mask亮度當顏色。

## C05_ink_left

核向左伸的黑墨乾刷，有弧度及末端飛白空隙。原圖中性暗像素＋人工多邊形去背景；底RGB20，貼圖內2px邊緣局部提升至165灰，Alpha不擴張；恢復不了白底中的完整白筆。並非新的彩色煙霧。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C05_ink_left.png |
| PNG畫布 | 545×145px |
| 實際可見bbox | 89, 24, 396, 91（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 70, 548, 545, 145 |
| pivot UV | 0.972477, 0.703448 |
| 來源方法 | approved original dark-ink pixels recovered by neutral-luma alpha and hand polygon + technical gray inner-edge treatment (2 texture px, RGB20–165; alpha silhouette unchanged) |
| 進度遮罩 | masks/C05_ink_left_progress.png |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

進度折線（本貼圖px，沿程累積長度；最近線段投影換R）：(530,104) → (400,96) → (290,70) → (180,55) → (80,65) → (5,90)。Alpha0區valid0；不拿mask亮度當顏色。

## C06_ink_down

核向右下的細長斜墨，粗根轉尖尾、分叉乾刷；同C05的中性去底與內邊處理，但輪廓不同，不是同張鏡射。原圖裁切未覆蓋所有白飛白。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C06_ink_down.png |
| PNG畫布 | 330×250px |
| 實際可見bbox | 33, 49, 203, 153（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 598, 650, 330, 250 |
| pivot UV | 0.006061, 0.000000 |
| 來源方法 | approved original dark-ink pixels recovered by neutral-luma alpha and hand polygon + technical gray inner-edge treatment (2 texture px, RGB20–165; alpha silhouette unchanged) |
| 進度遮罩 | masks/C06_ink_down_progress.png |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

進度折線（本貼圖px，沿程累積長度；最近線段投影換R）：(8,8) → (70,80) → (140,140) → (230,190) → (320,240)。Alpha0區valid0；不拿mask亮度當顏色。

## C07_triangle

空心不規則三角，頂點(26,16),(112,66),(20,111)，4貼圖px線，內部透明。斜向橘粉紫漸層。共兩實例，第二枚旋轉70°後再加變化角，不增加第三枚。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C07_triangle.png |
| PNG畫布 | 128×128px |
| 實際可見bbox | 17, 12, 100, 103（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 718, 277, 68, 68 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C08_diamond

斜菱晶，四頂點(91,15),(113,116),(36,178),(15,67)，內刻面中心約(51,91)。色面Alpha .45，3貼圖px刻面線；兩實例的rect及角不同。不是一顆寫實寶石模型。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C08_diamond.png |
| PNG畫布 | 128×192px |
| 實際可見bbox | 13, 12, 102, 169（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 940, 571, 51, 77 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C09_fairy_upper

朝右的青綠小身體，藍到紫的薄翼；獨立生成透明件，無自帶長尾。最小8px級只能保留色點與翼形，不應宣稱可看清每條翼脈。短光尾由程序以身體附近offset接上。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C09_fairy_upper.png |
| PNG畫布 | 384×384px |
| 實際可見bbox | 28, 16, 327, 352（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 232, 228, 110, 110 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | reference-guided imagegen isolation + largest connected alpha component cleanup + uniform fit |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C10_fairy_lower

朝左的第二隻精靈，配色與C09同族但獨立形態；不要求翅膀逐像素相同。無自帶長尾。384×416畫布映射120×130原圖rect，等比縮放；原正方拆件上下各補16px透明邊，避免把翅膀拉長。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C10_fairy_lower.png |
| PNG畫布 | 384×416px |
| 實際可見bbox | 19, 32, 346, 352（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 915, 810, 120, 130 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | reference-guided imagegen isolation + largest connected alpha component cleanup + uniform fit + transparent vertical padding16px each end to preserve 120:130 draw aspect |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C11_ink_fleck

一個弧尖小墨片，#242128主形、1px #E3DDE5局部內線；96畫布保留空白。五次實例用不同大小／位置／角度，根尖不變色。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C11_ink_fleck.png |
| PNG畫布 | 96×96px |
| 實際可見bbox | 20, 20, 48, 56（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 440, 505, 60, 60 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation guided by approved geometry; SVG source supplied, not a pixel-identical extraction |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C12_water_profile

256×8一維波線Alpha剖面，RGB固定白。每列相同，左右端Alpha0；z=(x−127.5)/127.5，Alpha=round(255×exp(−9z²)×max(0,1−z²)²)。用於徑向距離採樣，不是矩形霧條。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C12_water_profile.png |
| PNG畫布 | 256×8px |
| 實際可見bbox | 35, 0, 186, 8（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 不適用；程序徑向採樣 |
| pivot UV | 不適用 |
| 來源方法 | exact1D radial profile; all8rows equal |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | C12取Alpha，u由距半徑差換算，v=.5 |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

## C13_white_orbits

512畫布中心(256,256)，雙細橢圓rx/ry=170/30及164/25，旋轉−48°，線寬3及1.5貼圖px；#FFF6E9，Alpha .70及.45。中心全透明，是亮核周邊的斜軌，不是包住全部前景的大水波。

| 欄位 | 本件配置 |
|---|---|
| 檔案 | assets/C13_white_orbits.png |
| PNG畫布 | 512×512px |
| 實際可見bbox | 138, 126, 236, 260（貼圖左上座標，Alpha>0） |
| 原圖draw rect | 344, 394, 512, 512 |
| pivot UV | 0.500000, 0.500000 |
| 來源方法 | procedural approximation of two inclined ivory orbital strokes visible in approved reference; not exact pixel tracing |
| 進度遮罩 | 不需；C12自身是資料剖面 |
| 比例／裁切 | 整組前景縮放；UV0–1完整PNG，不裁掉透明padding |
| 狀態與證據 | 動態見ANIMATION；proofs實際渲染；UE待驗 |

