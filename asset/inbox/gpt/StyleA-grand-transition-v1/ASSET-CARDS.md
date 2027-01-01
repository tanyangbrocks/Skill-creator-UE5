# 逐件素材卡

共用：PNG皆無文字，無Hit，無九宮格，無Repeat／平鋪。彩色圖Straight Alpha、sRGB顏色；T03是不透明特例。全頁W/H與單一DPI路徑見ANIMATION。下表bbox以Alpha>0量測，與透明canvas和draw rect分開；所有數字是實際檔案尺寸或本輪工程配置，不冒稱原圖精確量測。

文字／字體、hover／selected不適用此非互動視覺件。每件phase、Alpha、位移及取消／低動態都按ANIMATION；所有件已離線組裝，UE待驗。

## T01_cloud_left

左厚右散的高雲壁，月白雲脊、灰紫層、深靛下層，細羽邊與內含橘桃捲筆。24px透明padding，左側原生剪口刻意放到畫外；不是平鋪霧條。碰合時另取(200,130,500,420)作柔邊中央雲橋，詳ANIMATION。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T01_cloud_left.png |
| 畫布 | 1024×1024px |
| 可見bbox | 110, 24, 804, 976（貼圖內） |
| draw | cs=max(1.3H,.75W)，正方形；位置隨close/shift變動 |
| pivot／錨 | 左上(0,0)定位，draw公式控制 |
| 來源／處理 | reference-guided generation; alpha artifact cleanup; largest component with4px allowance; uniform contain;24px padding |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T02_cloud_right

右厚左散、上部雲脊較高，獨立輪廓及收筆，沒有鏡射左雲。與T01相同縮放、反向平移及微小y漂移。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T02_cloud_right.png |
| 畫布 | 1024×1024px |
| 可見bbox | 24, 24, 975, 976（貼圖內） |
| draw | cs=max(1.3H,.75W)，正方形；位置隨close/shift變動 |
| pivot／錨 | 左上(0,0)定位，draw公式控制 |
| 來源／處理 | reference-guided generation; alpha artifact cleanup; largest component with4px allowance; uniform contain;24px padding |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T03_film

完整不透明深靛場，中央安靜、周邊紫色墨流。1536×864，Cover等比滿版，超出裁掉；不是含字／手／幾何的整頁底圖。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T03_film.png |
| 畫布 | 1536×864px |
| 可見bbox | 0, 0, 1536, 864（貼圖內） |
| draw | Cover(W,H)，原比例，裁周邊 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | reference-guided opaque generation; cover resize to16:9 |
| 混合與UV | 全像素Alpha255，正常混合；遮幕後用動態Coverage切孔 |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T04_hand_screen_left

畫面左側即創世神右手，水平前臂接入，拇指上側弱露出，四指緊握邊緣。星線在手內，腕尾15%平滑淡出。握姿固定，沒有骨骼、旋轉或逐指動畫。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T04_hand_screen_left.png |
| 畫布 | 1024×512px |
| 可見bbox | 24, 44, 976, 423（貼圖內） |
| draw | w=max(.95H,.53W)、h=w/2；位置由膜邊接點反算 |
| pivot／錨 | gripUV(.965,.51) |
| 來源／處理 | reference-guided generation; alpha artifact cleanup; largest component with4px allowance; uniform contain;24px padding; outer forearm15% smooth fade |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 遮罩外的前景，跟膜同接點 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T05_hand_screen_right

畫面右側即創世神左手，與左手同時出現、保持各自握姿。獨立由配對生成來源右半裁出，未用鏡射。上側拇指與接觸邊保留暖光。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T05_hand_screen_right.png |
| 畫布 | 1024×512px |
| 可見bbox | 24, 46, 976, 420（貼圖內） |
| draw | w=max(.95H,.53W)、h=w/2；位置由膜邊接點反算 |
| pivot／錨 | gripUV(.035,.51) |
| 來源／處理 | reference-guided generation; alpha artifact cleanup; largest component with4px allowance; uniform contain;24px padding; outer forearm15% smooth fade |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 遮罩外的前景，跟膜同接點 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T06_seam_core

長直光縫，中央略寬、上下尖細；中心#FFF4DD、向內邊過渡#FFB98C。128×1024輪廓Alpha以縱向sin錐化與橫向Gaussian形成。是銳亮核，不是一根等寬雷射。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T06_seam_core.png |
| 畫布 | 128×1024px |
| 可見bbox | 19, 1, 90, 1022（貼圖內） |
| draw | 中心(.5W,.5H)，w=.075H，h=.94H |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural measured slender radiance profile, not brush reconstruction |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜前，神手後，核疊在暈上 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T07_seam_glow

獨立柔光暈，中心#FFBE93漸至外側#D77AC4，沿縫長方向漸弱，中央較亮；與核同高，draw寬約為核的3.73倍。沒有黑色底或實心矩形。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T07_seam_glow.png |
| 畫布 | 256×1024px |
| 可見bbox | 28, 15, 200, 994（貼圖內） |
| draw | 中心(.5W,.5H)，w=.28H，h=.94H |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural measured slender radiance profile, not brush reconstruction |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜前，神手後，核疊在暈上 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T08_diamond

細線菱片，四角(20,43),(87,20),(109,87),(42,109)，有兩條對角線；#D897D4，1.8貼圖px。3實例分布及大小見config。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T08_diamond.png |
| 畫布 | 128×128px |
| 可見bbox | 18, 18, 93, 93（貼圖內） |
| draw | config.geometry逐實例中心、角度、尺寸；尺寸×H/1080 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural geometry with SVG source |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T09_triangle

空心三角，頂點(25,21),(108,89),(20,107)，#E6A3D6、2貼圖px線。2實例，非實心石塊。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T09_triangle.png |
| 畫布 | 128×128px |
| 可見bbox | 18, 19, 93, 90（貼圖內） |
| draw | config.geometry逐實例中心、角度、尺寸；尺寸×H/1080 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural geometry with SVG source |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T10_orbit

斜橢圓線環，中心(128,64)、rx108/ry31、−11°、1.5貼圖px #B195CF；附一枚r3 #FFD6AF點。只有1實例，從周邊慢轉。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T10_orbit.png |
| 畫布 | 256×128px |
| 可見bbox | 21, 26, 214, 76（貼圖內） |
| draw | config.geometry逐實例中心、角度、尺寸；尺寸×H/1080 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural geometry with SVG source |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T11_star

接觸光，64中心(32,32)，四向細尖、#FFE8CD。兩個實例僅放在雙手與膜交界，不當滿版星點貼圖。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T11_star.png |
| 畫布 | 64×64px |
| 可見bbox | 6, 6, 52, 52（貼圖內） |
| draw | 兩個接觸點居中，.022H見方 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural geometry with SVG source |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 最前接觸光 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T12_mesh

13條縱經線＋9條橫弧線，1536×864基準，線1.1貼圖px #9374B8、來源Alpha .5。各線公式見SVG與ANIMATION，畫布映射並隨膜UV壓縮，不與世界共變形。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T12_mesh.png |
| 畫布 | 1536×864px |
| 可見bbox | 75, 25, 1386, 814（貼圖內） |
| draw | (0,0,W,H)，可變曲面UV場 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | procedural geometry with SVG source |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T13_ruyi_left

從本輪左雲局部的橘桃筆提取，保留彎鉤／收鋒；透明底、清掉孤立殘點。它是附膜收筆，不是雲壁或載入圖示。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T13_ruyi_left.png |
| 畫布 | 372×207px |
| 可見bbox | 36, 37, 286, 91（貼圖內） |
| draw | config.layout.ornaments中心、寬度；高度依PNG比例 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | warm chroma alpha extraction from T01_cloud_left; source crop 165,530,340,175;12px local edge fade;16px padding |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

## T14_ruyi_right

從右雲局部暖色捲筆提取，2個實例大小不同；不以左件鏡射湊出。微弱暈及飛白從技術選色保留，有相對生成原件的色／Alpha差異。

| 欄位 | 本件 |
|---|---|
| 檔案 | assets/T14_ruyi_right.png |
| 畫布 | 452×342px |
| 可見bbox | 46, 55, 377, 254（貼圖內） |
| draw | config.layout.ornaments中心、寬度；高度依PNG比例 |
| pivot／錨 | (.5,.5)中心；全頁膜／網格左上(0,0) |
| 來源／處理 | warm chroma alpha extraction from T02_cloud_right; source crop 555,210,420,310;12px local edge fade;16px padding |
| 混合與UV | 正常Alpha；UV0–1、Clamp，不裁兩次、不去透明padding |
| 前後關係 | 膜合成層內，一起被開口遮罩及UV牽引 |
| 實例／動態 | ANIMATION完整公式、config實例表；UE待驗 |

