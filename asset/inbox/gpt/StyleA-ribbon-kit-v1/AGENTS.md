# Style A 彩墨流帶零件 v1｜接手入口

先讀 HANDOFF.md → README.md → INTEGRATION.md → layout.json → QA.json，再開 proofs/A07_source_new_old.png 及逐件 *_compare.png。

## 工作流程（應該怎樣）
1. 每次先確認 repo、branch、commit、根 AGENTS、任務入口、最新人工修訂；本包只是本地快照，遠端 commit 未確認，不宣稱已同步。
2. 補做時先開完整原圖、定位區域並裁切放大；將描述、實際形態、來源 hash、原生座標、素材 ID 一起記錄。描述與圖有差異時，以圖核對並明列推定。
3. 先清點組件及共用關係，再寫可執行參數：畫布、可見範圍、錨點、接點、方向、縮放、UV、圖層、透明度、動態、不同尺寸與失敗時替代方式。
4. 生成或分離後，用真正輸出的 PNG 做局部並排、三連排、接合、原座標組裝；同時評估數值和視覺。像素接縫通過不等於形態通過。
5. 區分原圖分離、生成重繪、技術處理、原生解析度、推定細節、離線測試、UE 實測及人工驗收。逐項如實標記。
6. 對外已交付檔案不覆寫；後續修訂用 v2，新版保留來源與失敗原因，先讀本包限制與 Claude 實測回報。
7. 只將本包加到 asset/inbox/gpt/StyleA-ribbon-kit-v1/，由 Claude 按 repo 規則入庫並登記未驗收；本包沒有更改 QUEUE、程式或遠端。

本次規範與來源見 rules/、reference/REQUEST.md、reference/A07_trial_路徑參數.md。
