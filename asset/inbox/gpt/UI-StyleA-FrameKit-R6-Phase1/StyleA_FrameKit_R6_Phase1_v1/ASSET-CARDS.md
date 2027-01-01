# 逐件造型與配置卡

D/O/P/T分層見SPEC；此表從同份kit生成，不另訂數字。

## K1_edge_guard
- 檔案：`assets/K1_edge_guard.png`；canvas [288, 88]；可見bbox [16, 40, 272, 48]，四周16透明邊。
- 角色／家族：edge／rect；層級相對內容：over。
- 造型／色光：帶狀框線，內側與外側均留光暈空間。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_guard_glow
- 檔案：`assets/K1_edge_guard_glow.png`；canvas [288, 88]；可見bbox [16, 21, 272, 67]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v1
- 檔案：`assets/K1_edge_v1.png`；canvas [288, 88]；可見bbox [16, 40, 272, 48]，四周16透明邊。
- 角色／家族：edge／rect；層級相對內容：over。
- 造型／色光：帶狀框線，內側與外側均留光暈空間。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v1_glow
- 檔案：`assets/K1_edge_v1_glow.png`；canvas [288, 88]；可見bbox [16, 21, 272, 67]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v2
- 檔案：`assets/K1_edge_v2.png`；canvas [288, 88]；可見bbox [16, 40, 272, 48]，四周16透明邊。
- 角色／家族：edge／rect；層級相對內容：over。
- 造型／色光：帶狀框線，內側與外側均留光暈空間。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v2_glow
- 檔案：`assets/K1_edge_v2_glow.png`；canvas [288, 88]；可見bbox [16, 21, 272, 67]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v3
- 檔案：`assets/K1_edge_v3.png`；canvas [288, 88]；可見bbox [16, 40, 272, 48]，四周16透明邊。
- 角色／家族：edge／rect；層級相對內容：over。
- 造型／色光：帶狀框線，內側與外側均留光暈空間。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_edge_v3_glow
- 檔案：`assets/K1_edge_v3_glow.png`；canvas [288, 88]；可見bbox [16, 21, 272, 67]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 40]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "line", "start": [16, 48], "end": [272, 48]}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=x、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：parameterized native 2x geometry; exact8px joining profile；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r12
- 檔案：`assets/K1_corner_r12.png`；canvas [112, 112]；可見bbox [40, 40, 72, 72]，四周16透明邊。
- 角色／家族：corner／rect；層級相對內容：over。
- 造型／色光：外圓角半徑12邏輯、內弧少8貼圖px，兩端接8px直線stub。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [64, 64], "radius": 16, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r12_glow
- 檔案：`assets/K1_corner_r12_glow.png`；canvas [112, 112]；可見bbox [21, 21, 96, 96]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [64, 64], "radius": 16, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r24
- 檔案：`assets/K1_corner_r24.png`；canvas [136, 136]；可見bbox [40, 40, 96, 96]，四周16透明邊。
- 角色／家族：corner／rect；層級相對內容：over。
- 造型／色光：外圓角半徑24邏輯、內弧少8貼圖px，兩端接8px直線stub。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [88, 88], "radius": 40, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：56邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r24_glow
- 檔案：`assets/K1_corner_r24_glow.png`；canvas [136, 136]；可見bbox [21, 21, 120, 120]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [88, 88], "radius": 40, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：56邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r48
- 檔案：`assets/K1_corner_r48.png`；canvas [184, 184]；可見bbox [40, 40, 144, 144]，四周16透明邊。
- 角色／家族：corner／rect；層級相對內容：over。
- 造型／色光：外圓角半徑48邏輯、內弧少8貼圖px，兩端接8px直線stub。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [136, 136], "radius": 88, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：104邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_corner_r48_glow
- 檔案：`assets/K1_corner_r48_glow.png`；canvas [184, 184]；可見bbox [21, 21, 168, 168]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [40, 40], "semantic": "outer top-left corner"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "quarterArcAndTangents", "center": [136, 136], "radius": 88, "anglesDeg": [180, 270], "tangentStub": 8}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：104邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic quarter ring +8px tangent stubs, not a stretched screenshot；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_title_plate
- 檔案：`assets/K1_title_plate.png`；canvas [480, 160]；可見bbox [40, 40, 440, 120]，四周16透明邊。
- 角色／家族：edge／rect；層級相對內容：over。
- 造型／色光：帶狀框線，內側與外側均留光暈空間。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [240, 80]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "roundedRect", "rect": [48, 48, 384, 64], "radius": 16}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：80邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：工程提案；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_title_plate_glow
- 檔案：`assets/K1_title_plate_glow.png`；canvas [480, 160]；可見bbox [21, 21, 459, 139]，四周16透明邊。
- 角色／家族：glow／rect；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [240, 80]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "roundedRect", "rect": [48, 48, 384, 64], "radius": 16}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：80邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：工程提案；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_fill_tile
- 檔案：`assets/K1_fill_tile.png`；canvas [288, 288]；可見bbox [16, 16, 272, 272]，四周16透明邊。
- 角色／家族：fill／rect；層級相對內容：under。
- 造型／色光：深紫細紋或內緣暗角，與框分離；在內邊界遮罩內繪製。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 16]}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "fill clipped by panel inner rounded-rectangle mask"}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=256。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：deterministic periodic low-contrast field; no panel frame or letters；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_fill_inner_shade
- 檔案：`assets/K1_fill_inner_shade.png`；canvas [288, 288]；可見bbox [16, 16, 272, 272]，四周16透明邊。
- 角色／家族：fill／rect；層級相對內容：under。
- 造型／色光：深紫細紋或內緣暗角，與框分離；在內邊界遮罩內繪製。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [16, 16]}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "none", "reason": "shade goes inside panel content boundary, clipped by inner rounded mask"}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：32邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：inner edge shadow, geometry independent；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K1_mid_diamond
- 檔案：`assets/K1_mid_diamond.png`；canvas [52, 64]；可見bbox [16, 16, 36, 48]，四周16透明邊。
- 角色／家族：deco／rect；層級相對內容：over。
- 造型／色光：纖細暖色菱形幾何；底尖為掛點，主體置於框外；工程幾何提案。
- 線寬：2貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [26, 48], "semantic": "bottom tip attachment; rest lies outward"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "decoration has no content region"}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：96邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：precise geometric diamond in existing Style A line vocabulary; engineering P, not source crop；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K3_ring_thin
- 檔案：`assets/K3_ring_thin.png`；canvas [1056, 1056]；可見bbox [80, 80, 976, 976]，四周16透明邊。
- 角色／家族：ring／ring；層級相對內容：over。
- 造型／色光：正圓閉環，線寬8貼圖px，中心透明；不含光暈。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [528, 528], "semantic": "circle center"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "circle", "center": [528, 528], "radius": 440}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：48邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic1024 content; independent16px transparent border；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K3_ring_thick
- 檔案：`assets/K3_ring_thick.png`；canvas [1056, 1056]；可見bbox [80, 80, 976, 976]，四周16透明邊。
- 角色／家族：ring／ring；層級相對內容：over。
- 造型／色光：正圓閉環，線寬16貼圖px，中心透明；不含光暈。
- 線寬：16貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [528, 528], "semantic": "circle center"}`。
- 內容內縮：`{"left": 16, "top": 16, "right": 16, "bottom": 16}`；內緣線：`{"type": "circle", "center": [528, 528], "radius": 432}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：48邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic1024 content; independent16px transparent border；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K3_ring_glow
- 檔案：`assets/K3_ring_glow.png`；canvas [1056, 1056]；可見bbox [61, 61, 995, 995]，四周16透明邊。
- 角色／家族：glow／ring；層級相對內容：under。
- 造型／色光：低亮紫粉柔光，最遠24貼圖px淡至0；須Max合併後一次Over。
- 線寬：8貼圖px；光暈邊距 24；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [528, 528], "semantic": "circle center"}`。
- 內容內縮：`{"left": 8, "top": 8, "right": 8, "bottom": 8}`；內緣線：`{"type": "circle", "center": [528, 528], "radius": 440}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：48邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：native analytic1024 content; independent16px transparent border；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K3_mount_diamond
- 檔案：`assets/K3_mount_diamond.png`；canvas [52, 64]；可見bbox [16, 16, 36, 48]，四周16透明邊。
- 角色／家族：deco／ring；層級相對內容：over。
- 造型／色光：纖細暖色菱形幾何；底尖為掛點，主體置於框外；工程幾何提案。
- 線寬：2貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [26, 48], "semantic": "bottom tip attachment; rest lies outward"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "decoration has no content region"}`。
- 翻轉：{'x': True, 'y': True}；90度旋轉許可：True；tileAxis=none、seam=0。
- 最小父面板短邊：96邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：precise geometric diamond in existing Style A line vocabulary; engineering P, not source crop；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K6_ruyi_small
- 檔案：`assets/K6_ruyi_small.png`；canvas [224, 89]；可見bbox [18, 16, 208, 73]，四周16透明邊。
- 角色／家族：deco／decor；層級相對內容：over。
- 造型／色光：既有橘桃至洋紅飛白筆勢，原RGBA縮小重用，兩檔如意或三檔可見尾段。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [196.48, 73], "semantic": "top-right outward attachment; artwork above"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "outward decoration only"}`。
- 翻轉：{'x': True, 'y': False}；90度旋轉許可：False；tileAxis=none、seam=0。
- 最小父面板短邊：180邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：existing artwork reused, no new generation；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K6_ruyi_large
- 檔案：`assets/K6_ruyi_large.png`；canvas [352, 128]；可見bbox [20, 16, 334, 110]，四周16透明邊。
- 角色／家族：deco／decor；層級相對內容：over。
- 造型／色光：既有橘桃至洋紅飛白筆勢，原RGBA縮小重用，兩檔如意或三檔可見尾段。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [316.79999999999995, 112], "semantic": "top-right outward attachment; artwork above"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "outward decoration only"}`。
- 翻轉：{'x': True, 'y': False}；90度旋轉許可：False；tileAxis=none、seam=0。
- 最小父面板短邊：180邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：existing artwork reused, no new generation；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K6_flame_tail_fine
- 檔案：`assets/K6_flame_tail_fine.png`；canvas [224, 76]；可見bbox [21, 17, 207, 60]，四周16透明邊。
- 角色／家族：deco／decor；層級相對內容：over。
- 造型／色光：既有橘桃至洋紅飛白筆勢，原RGBA縮小重用，兩檔如意或三檔可見尾段。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [208, 37.09906926794344], "semantic": "right root attachment; artwork extends left"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "outward decoration only"}`。
- 翻轉：{'x': True, 'y': False}；90度旋轉許可：False；tileAxis=none、seam=0。
- 最小父面板短邊：160邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：existing artwork reused, no new generation；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K6_flame_tail_medium
- 檔案：`assets/K6_flame_tail_medium.png`；canvas [288, 90]；可見bbox [23, 17, 271, 74]，四周16透明邊。
- 角色／家族：deco／decor；層級相對內容：over。
- 造型／色光：既有橘桃至洋紅飛白筆勢，原RGBA縮小重用，兩檔如意或三檔可見尾段。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [272, 43.801386458473544], "semantic": "right root attachment; artwork extends left"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "outward decoration only"}`。
- 翻轉：{'x': True, 'y': False}；90度旋轉許可：False；tileAxis=none、seam=0。
- 最小父面板短邊：160邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：existing artwork reused, no new generation；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。

## K6_flame_tail_bold
- 檔案：`assets/K6_flame_tail_bold.png`；canvas [416, 119]；可見bbox [25, 18, 399, 102]，四周16透明邊。
- 角色／家族：deco／decor；層級相對內容：over。
- 造型／色光：既有橘桃至洋紅飛白筆勢，原RGBA縮小重用，兩檔如意或三檔可見尾段。
- 線寬：0貼圖px；光暈邊距 0；填充／裝飾不據此充當承重框。
- 錨點：`{"units": "texturePx", "point": [400, 57.6762011674899], "semantic": "right root attachment; artwork extends left"}`。
- 內容內縮：`{"left": 0, "top": 0, "right": 0, "bottom": 0}`；內緣線：`{"type": "none", "reason": "outward decoration only"}`。
- 翻轉：{'x': True, 'y': False}；90度旋轉許可：False；tileAxis=none、seam=0。
- 最小父面板短邊：160邏輯；maxScale=1（改面板尺寸不拉伸此件法線或角）。
- 位置／構圖：按同份kit規則掛角、沿邊或同心，示例位置見proofs/assembly_layout.json。
- 文字／命中區：無文字、不含按鈕、不命中；保留目前控制項HitRect。
- 狀態／動態：本批靜態，未製作K2/K5互動狀態，沒有自訂動畫。
- 來源／限制：existing artwork reused, no new generation；詳細source／repeatRect／nineSlice等機器欄位見同名JSON。
- 證據／驗收：已進行離線PNG／拼接檢查，藝術核准與UE仍待。
