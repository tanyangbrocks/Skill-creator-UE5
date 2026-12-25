# 實作計畫：生物群系與結構生成（2026-12-25）

> 設計依據：`docs/設定-生物群系與地形.md`（§二 群系、§四 大結構、§九～§十二 定案與生成規則）。
> 世界觀相關內容（城邦、占領、哥布林、鬼族…）之後會大調整 → **一律資料驅動，不寫死**（`CLAUDE.md`、設定檔 §十二）。
> 狀態標記：`[ ]` 未做、`[x]` 已完成（程式已寫但**未編譯**時另註）。編譯與測試由電腦端負責。

## 一、現況（2026-12-25 讀程式確認）
- `FMapGenerator3D::ComputeChunkData(CC, Seed, Height, WaterPools, OutCells)` 是 **static 純函數**，在背景 thread 逐 chunk（16³ 格）算；所有 noise 在函數內用 `Seed` 衍生。**高度 noise 在 `GetHeightAt()` 與 `ComputeChunkData()` 各寫一份**（歷史上因漏同步出過 bug）；**群系 noise（溫度、濕度）在 `ComputeChunkData()` 與 `PlantTreesForChunk()` 各寫一份**。
- `FBiomeRegistry`：靜態表 `FBiomeDef{BiomeId, TempMin/Max, HumidMin/Max, SurfaceMat, SubsurfaceMat, TreeDensityMult}`，第一個符合的生效；現有 6 個群系（沙漠、凍原、惡地、沼澤、高地、溫帶）。
- 世界水平無邊界（`WorldWidth/Depth = 0`）、垂直 256 格；出生點在 `(WorldW/2, WorldD/2)`，無邊界時為 `(0,0)`。
- chunk 之間獨立生成，**跨 chunk 的東西只能靠「每個 chunk 都能獨立重算同一份結構擺放計畫」**（地表水池、礦脈都是這種模式）。
- 玩家編輯過的 chunk 由存檔記錄；未編輯的 chunk 靠種子重算 → 結構擺放必須**只由種子決定**（同種子永遠一樣）。

## 二、架構決定
1. **共用世界 noise**：新增 `FWorldNoise`（`WorldNoise.h/.cpp`），一次建構、提供 `Height(wx,wz)`、`Temperature(wx,wz)`、`Humidity(wx,wz)`、`VariantNoise(wx,wz)`；`GetHeightAt`、`ComputeChunkData`、`PlantTreesForChunk`、結構規劃全部用它 → 從此只有一份參數。
2. **群系資料化**：`FBiomeDef` 擴充（顯示名、品種噪聲範圍、標籤清單），群系表依 `docs/設定-生物群系與地形.md` §二；仍是「第一個符合的生效」。
3. **結構規劃是純函數**：`FStructurePlanner::PlanRegion(Seed, RegionCoord, Probe) → TArray<FStructurePlacement>`；`Probe` 是 `FWorldNoise` 的唯讀包裝（高度、群系、深度比例、坡度、離水距離）。同一個 (Seed, 區域) 永遠回同一份。
4. **結構定義是資料**：`FStructureDef`（`FName` Id、條件、尺寸、區域下限／上限、間距、每單元機率、優先序、跨類距離、模板 Id、OwnerFaction）＋ `FStructureRegistry`（靜態表，比照 `FBiomeRegistry`）。演算法不認識任何具體結構名稱。
5. **結構模板是資料**：`FStructureTemplate` ＝一串「圖元操作」（挖橢球、填圓柱、鋪牆環、散布材質…），**不需要美術資產**；每個模板有 `Id`，結構定義用 Id 引用。之後可換成 `.vox`。
6. **蓋章在 chunk 生成最後**：`ComputeChunkData` 結尾（地形、洞穴、礦脈、裝飾之後）對該 chunk 相交的所有放置做 `StampPlacement`；圖元操作是**純座標函數**（給 wx,wy,wz 回材質或「不動」），所以跨 chunk 自然接縫。
7. **區域計畫快取**：`FStructurePlanCache`（`FCriticalSection` ＋ `TMap<FIntPoint, TSharedPtr<const TArray<FStructurePlacement>>>`），背景 thread 共用；需要時算 3×3 區域（最大結構半徑 200 格 < 區域 1024 格，所以一個 chunk 最多碰到 2×2 個區域，3×3 是保守值）。
8. **狀態不在這裡**：占領／解放等「玩家造成的變化」是之後的結構狀態表（本計畫不做，只保證結構有穩定的 `StructureId`＝`FName(定義Id + 區域 + 單元)` 之類的雜湊）。

## 三、階段與步驟

### P1 共用 noise 與群系資料化（無結構）
- [ ] P1-1 新增 `WorldNoise.h/.cpp`（`FWorldNoise`：高度、溫度、濕度、品種噪聲；參數完全沿用現有常數）。
- [ ] P1-2 `GetHeightAt`、`ComputeChunkData`、`PlantTreesForChunk` 改用 `FWorldNoise`（行為不變；先用測試確認同座標回傳同值）。
- [ ] P1-3 擴充 `FBiomeDef`、依設計更新群系表：雪原、灰燼高地、沙漠、惡地、漿果叢林、沼澤、蒼莽草原、橡木森林、櫻花木森林（以品種噪聲與橡木分區）、青綠草原（後備）。**只做純氣候群系**；尖鋒山地（需高度振幅）、海洋、浮空碎島、地下群系屬 P6。
- [ ] P1-4 新材質（群系需要的）：櫻花木、櫻花葉（`MaterialType.h` 尾端追加，欄位見設計 §六）。
- [ ] P1-5 測試：同座標高度一致；群系表覆蓋全部 (溫度, 濕度)（無空隙、無重疊歧義）；各群系地表／次表材質正確。

### P2 結構規劃框架（純演算法，無蓋章）
- [ ] P2-1 `StructureDef.h`：`FStructureDef`、`FStructurePlacement`（StructureId、DefId、中心、半徑、高度、單元座標、優先值）。
- [ ] P2-2 `StructureRegistry.h/.cpp`：靜態表，**第一版填 §10-3／10-4／10-5 的全部 15 種結構的數字**（條件、上下限、間距、機率、跨類距離、優先序）。
- [ ] P2-3 `StructurePlanner.h/.cpp`：五步流程（條件篩選 → 抖動網格 → 擲機率 → 區域夾上下限 → 跨類距離與占地不重疊 → 出生點保護與保證）。優先值用座標雜湊。
- [ ] P2-4 `FStructurePlanCache`。
- [ ] P2-5 自動測試（§10-7）：20 種子 × 16 區域，斷言數量、同類間距、跨類距離、不重疊、出生點保證、可重現；壓力測試（機率 100％＋條件放寬仍被上限夾住）。

### P3 模板與蓋章框架
- [ ] P3-1 `StructureTemplate.h/.cpp`：圖元操作（`CarveEllipsoid`、`FillCylinder`、`WallRing`、`Box`、`ScatterMat`、`Pillar`）與求值函數 `EvalTemplate(Template, Placement, wx, wy, wz) → optional<材質>`。
- [ ] P3-2 `StampPlacementsIntoChunk(CC, Placements, Cells)`；接進 `ComputeChunkData` 結尾（保護基岩層、不蓋出世界範圍）。
- [ ] P3-3 測試：蓋章結果只看座標（兩個相鄰 chunk 接縫連續）；同種子同結果。

### P4 第一批結構模板（只需現有材質的）
- [ ] P4-1 岩漿湖（挖橢球、填熔岩、岸邊黑曜石、湖心島）。
- [ ] P4-2 礦脈大洞（大橢球空腔、洞壁多礦、柱子支撐）。
- [ ] P4-3 哥布林據點（木柵環、營火、小屋盒子、牢籠；**只做布景，不刷怪**）。
- [ ] P4-4 城邦（整平、城牆環與四門、街道十字、民宅盒子、工坊區、水井；建築材質依所在群系）；被占領版只在資料層標記，外觀變體待之後。
- [ ] P4-5 水晶洞窟（需要新材質「水晶」）、蜘蛛洞穴（需要「蛛網」）、鐘乳石洞穴（需要「鐘乳石」「石灰岩」）：**材質在 P4-5 一併新增**（設計 §六已通過）。
- [ ] P4-6 其餘結構（火山、巨樹、冰窟、沉船、沙漠神殿、浮空塔、蒼鬱洞窟）：**P5 之後**，有的要新群系。

### P5 驗證與調整
- [ ] P5-1 在 `Hosts` 或遊戲內加偵錯指令：列出附近結構（Id、座標、距離）、傳送到最近的某種結構。
- [ ] P5-2 電腦端實機：在多個種子下走過各結構，回報位置、接縫、效能（每 chunk 生成時間不得因結構規劃超過現值的 +20%）。
- [ ] P5-3 依實機結果調數字（只改資料表）。

### P6 不在本計畫（另列計畫）
敵人編隊與刷怪、占領／解放與結構狀態存檔、NPC 營業與俘虜、尖鋒山地（高度振幅）、海洋、浮空碎島、地下水層、地貌（小結構）、氧氣、載具、世界記憶、天氣。

## 四、依賴與風險
| 項目 | 說明 |
|---|---|
| 高度／群系 noise 目前複製貼上 | P1 先合併成 `FWorldNoise`，否則結構擺放（用預測高度）會和實際地形不符（歷史上出過同類 bug） |
| 背景 thread 安全 | 規劃與蓋章全是純函數＋加鎖快取；不得使用共用可變 RNG（用座標雜湊） |
| 樹木在主執行緒另外種（`PlantTreesForChunk`） | 結構占地內不得種樹：`PlantTreesForChunk` 需查詢「這格是否在結構占地內」（用同一份規劃） |
| 水池與結構重疊 | 條件要求「離水池／海 ≥ 40 格」（城邦），其他結構蓋章時**不覆蓋水池水體**（蓋章保護 `Water_Still`，除非模板明確允許） |
| 效能 | 規劃以區域快取，每區域一次；條件判定用的高度採樣要少（每候選位置最多約 9 次高度查詢） |
| 玩家已編輯的 chunk | 已存檔 chunk 不重新蓋章（沿用現有存檔邏輯）；因此結構必須在 chunk **第一次生成**時蓋好 |
| 無邊界世界的出生點 | 出生點＝(0,0)（有邊界＝世界中心）；保證規則以這個點為中心 |
| 資料表欄位會變 | 世界觀調整時改資料列即可；`FStructureDef` 欄位先求夠用、不追求完整 |

## 五、驗收
- P1：群系表測試全過；世界看起來和改前一致（只多了新群系）。
- P2：§10-7 測試全過，且壓力測試顯示數量被上限夾住。
- P3／P4：兩個相鄰 chunk 的結構接縫無斷層；在多個種子下，出生點附近 1024 格內有哥布林據點與城邦。
- 全程：Build 0 錯誤 0 警告（電腦端）。
