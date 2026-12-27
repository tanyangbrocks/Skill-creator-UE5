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
