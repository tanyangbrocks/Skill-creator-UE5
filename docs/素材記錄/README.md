# 素材記錄表（Artifact「蒼究素材記錄表」）

- 資料在 `docs/素材記錄/index.html`（內嵌 `MODELS`＝3D、`SPRITES`＝2D）；Artifact slug：`ff581d31-1a95-4ad3-bdbd-602b9f5d85cf`。
- 更新流程：電腦端跑 `scripts\run-editor-python.ps1 scripts\scan_game_assets.py` → 產生 `docs/素材記錄/content-scan.json`（草稿腳本，未跑過）→ commit 推上來 → 雲端讀它更新 `index.html` 並重新發布 Artifact。
- 來源類型五種：AI 建置、外部匯入、佔位／無資產、程式生成（不需素材）、來源不明（待確認）。
- 外部匯入的素材要補：來源網址、作者、授權、下載日期（目前只有疑似 Mixamo 的角色與動畫、一把劍的模型，都還沒有紀錄）。
- 依 `docs/plan-asset-registry.md`，新增或替換素材都走登記表；這張表記錄「用在哪、來自哪、有沒有」，登記表記錄「程式怎麼查」。

## 逐項資料（物品、異常狀態、地形材質、面板素材）
- 由 `python scripts/build_asset_table_data.py` 從 repo 的原始碼與腳本重算，寫回 `index.html` 裡 `// <<AUTO:xxx>>` 到 `// <<END>>` 之間的區塊；**不要手改這些區塊**。
- 新增 `EItemId`、異常狀態或 `EMaterialType`，或新增圖示、模型腳本之後，重跑這支腳本，再重新發布 Artifact。
- 它只反映「repo 提交了什麼、腳本產生什麼」；實際 Content 以 `scan_game_assets.py` 的結果為準（電腦端核對）。

## 資料架構（2026-12-30 整理）

素材從 GPT 或腳本進來之後，分三層記錄，每一層只記自己的事：

1. **素材包層**（GPT 交付的 zip）：`asset/inbox/gpt/<資料夾>` ＋ `docs/素材記錄/packages.json`（手填：類別、狀態、接線、被誰取代、對應的素材記錄表列、備註）。交付日、PNG 數、有無 GPT 規範由 git 與檔案算出。頁面分頁「GPT 素材包」。沒登記的資料夾會顯示「未登記」，漏記看得見。
2. **素材項目層**（遊戲裡實際有的素材）：頁面分頁 3D、2D、物品逐項、地形、生物、技能面板，以及「特效」。特效分頁的內容由 `build_asset_table_data.py` 掃 `Content/VFX` 得到（材質與 Niagara 的檔名、建立腳本、程式引用處）。新增種類（粒子、後製、音效）時在「種類」欄加值，不另開表。
3. **需求層**（還沒有、要向 GPT 要的）：`docs/清單-給GPT待做素材.md`。

狀態詞固定：`待重用測試` → `已送出` → `已交付未驗收` → `已接線` → `已驗收`；另有 `已取代`、`僅規格`（只有數值沒有圖）、`待核對`。

一件事只改一處：
- 收到包：`packages.json` 加一列（並照 CLAUDE.md 同步 QUEUE.md 與製作過程日誌）。
- 接線或取代：改 `packages.json` 的接線與取代欄、素材記錄表對應列。
- 新增特效檔案：重跑 `python -I scripts/build_asset_table_data.py` 即可，不用手改。

重新產生頁面資料：`python -I scripts/build_asset_table_data.py`（改寫 `index.html` 內 AUTO 區塊；手填的 MODELS／SPRITES 不動），再重新發布 Artifact 並說「更新了 artifact」。
