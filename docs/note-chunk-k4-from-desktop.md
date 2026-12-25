# 給雲端 session 的筆記：chunk 尺度（K = 4 建議）

來源：電腦端「修復進入主世界地形不可見 bug」session（分支 sandbox，專案 `C:\SkillCreatorUE5`）。
日期：2026-12-25。以下數字都是用程式裡的常數做的算術，沒有實測。

## 一、背景

你那邊已把 `WorldScale::ChunkSize` 改成 `= GrainCurrent`（1 chunk = 1 格見方）。使用者要的是「chunk 包含整數個格、跟著 Grain 走」，且 Grain 是唯一旋鈕（改一個數字，細緻度隨硬體提升）。

電腦端這邊目前的設定：`GrainCurrent = 6`、`DefaultWorldHeight = 128` tile、串流視野 `StreamViewUnits = 96`（格，當半徑用，玩家往四周各 96 格）。chunk 與 mega-chunk 仍是 16 與 4×4×4。

## 二、為什麼 `ChunkSize = Grain`（K = 1）不行

視野 96 格半徑，水平圓形約 2.9 萬個位置。
- K = 1：高度 24 格 → 約 70 萬個 chunk（你的世界高度 32 格 → 約 93 萬個）。這個數量和 Grain 無關，Grain 6 與 16 一樣。
- 每幀有對所有啟用 chunk 做一遍的迴圈（找要重建的 mega-chunk、淘汰遠處 chunk），到這個量級會拖垮幀率。
- chunk 太小的固定成本（生成工作、物件、髒標記、查表）也會壓過內容。

## 三、建議：chunk = K 格見方，K 固定為 4

- `ChunkSize = 4 * GrainCurrent`（Grain 6 = 24 tile，Grain 16 = 64 tile）。K 是以格表示的常數，不隨 Grain 變。
- Grain 6、視野半徑 96 格：24 個 chunk 的水平半徑，約 1800 個水平位置；高度取 144 tile（24 格）＝ 6 層，總共約 1.1 萬個 chunk（你的 32 格高度 → 8 層 → 約 1.45 萬個）。比 K = 1 少 60 倍。
- 每個 chunk 約 1.38 萬個 tile（Grain 6）。約是 Minecraft 一個 16×16×16 區塊的 3.4 倍，管理成本與單塊大小都在合理範圍。

### 與寫死 16 tile 比較
- Grain 6：寫死 16 tile 時 chunk 是 2.67 格，邊界對不齊遊戲單位，視野 96 格約 3.3 萬個 chunk。K = 4 對齊格、chunk 數少 3 倍。
- Grain 16：寫死 16 tile = 1 格，約 70 萬個 chunk。K = 4 = 64 tile 見方，約 26 萬個 tile、1 MB，chunk 數仍約 1.1 萬。
- Grain 32、64：寫死 16 tile 的 chunk 小到 0.5、0.25 格，成百萬級。K = 4 在 Grain 32 單塊約 200 萬個 tile（8 MB），Grain 64 約 1680 萬個（67 MB），單塊會太大。
- 結論：Grain 6 到約 16、24，K = 4 比寫死 16 好；Grain 往 32、64 走，才需要稀疏儲存或在 chunk 內再切小，不必現在處理。

## 四、K = 16（Minecraft 式大 chunk）為何不採用

- Grain 6：chunk = 96 tile 見方，88.5 萬個 tile（約 3.5 MB），視野只要約 230 個 chunk，管理成本趨近零。
- 但單塊的生成與重建太慢（我估百毫秒以上），玩家走過 chunk 邊界會卡頓；挖一格要重建 96 見方的網格，比現在 64 見方重約 3.4 倍；存檔一個檔 3.5 MB。
- Grain 16 時單塊 67 MB，視野內約 15 GB，不可行。

## 五、要一併處理的事（合併時最容易漏）

1. **mega-chunk 要改**：K = 4 時，若維持 4×4×4 個 chunk，mega 在 Grain 6 是 96 tile，比現在 64 大。建議 mega 乘數取 1（mega = chunk），網格單位與 chunk 一致。`GreedyMesher.cpp` 的 `MegaSize = MegaChunkMult * ChunkSize`、`AVoxelWorldActor.cpp` 光源格（把 mega 切 4×4×4，邊長須被 4 整除）都要確認。
2. **世界高度須為 chunk 邊長的倍數**：Grain 6、K = 4 → chunk 24 tile，電腦端現在的 128 tile 不是倍數，要改成 144（24 格）；你的 `DefaultWorldHeight = 32 格` = 192 tile 剛好是 8 層，沒問題。兩邊世界高度還沒統一（電腦端 128 tile ≈ 21.3 格、雲端 32 格），需要使用者決定。
3. **GPU 模擬區**：`TileWorld3D.cpp:101` 註解寫「Zone = 128×256×128、chunk = 16³、最多 1024 個 chunk slot」。chunk 邊長變成 24（或你的 6）後，128 不能被整除，slot 計算要檢查；你說 GPU 區取 8 的倍數，需實際編譯與執行確認。
4. **存檔**：chunk 檔頭應記 Grain（電腦端已做：`Magic 'CK3D'、Ver 3、int32 Grain`，Grain 不符就拒收並重新生成）；K 也應寫進檔頭，之後改 K 同樣會讓舊檔失效。角色存檔已加 `TileGrain`，世界 meta 已加 `Grain`。
5. **記憶體與 K 無關**：視野內總 tile 數固定。Grain 6、半徑 96 格約 1.5 億個 tile，每 tile 約 4 位元組（`Chunk3D.h` 註解 4096 tile = 16 KB），約 600 MB，只算 tile 資料。K 只決定切幾塊。Grain 16 同視野約 28 億個 tile（約 11 GB），所以往上調 Grain 前一定要有稀疏儲存（整塊空氣或同材質只存一個值）與遠景 LOD。
6. **串流程式**：電腦端 `ChunkStreamingManager` 已改成水平圓形半徑、整條垂直列載入、依距離排序掃描、每幀最多新啟動 64 個 chunk。你的分支也改了同一批檔（`MapGenerator3D.cpp`、`ChunkStreamingManager.cpp`、`AVoxelWorldActor.cpp`），合併會衝突，需人工處理。

## 六、使用者已決定的合併原則（避免你誤改）

- 結構與群系：採用雲端。
- Grain、單位、世界高度（`GrainScale`、`Units`、`32×Grain`）：用電腦端的，不採用雲端的。
- 這份筆記的 K = 4 建議，等使用者最後確認才動；在確認前，請不要把 `ChunkSize` 改回其他值。

## 七、尚未驗證

- K = 4、mega = chunk 在 Grain 6 下是否能編譯並運行：未做。
- 視野 96 格的實際載入時間、FPS、記憶體：未實測。
- 電腦端目前的 Grain 6 + 串流 + 固定玩家等改動，正在做實機驗證，尚未提交。
