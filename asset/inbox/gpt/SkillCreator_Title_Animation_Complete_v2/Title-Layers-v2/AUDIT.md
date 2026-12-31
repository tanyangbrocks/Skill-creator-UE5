# 交付稽核與修正

## 本次實際修正

- layout.js原先錯匯出TITLE_LAYOUT，預覽讀TITLE_CONFIG；改為共同名稱並檢查。
- 補齊M03..M09共七件，讓原規劃缺少的四類效果均有來源/遮罩和可執行範例。
- 裂口由v1降Alpha改為8秒週期的深部增亮。
- 掃光由直線X掃過改為M03路徑進度，不再宣稱逐條飛白完整追蹤。
- 將時間與位移集中effects.json，原有部分維持runtime.js；文件指定各自權威來源。
- 補入透明完整靜態備案及可重跑驗證工具。

## 規範涵蓋矩陣

|應交代項|入口|
|---|---|
|畫布、比例、留白、視覺主從與圖騰|COMPOSITION.md|
|每層用途/位置/尺寸/Z/旋轉中心|README.md、COMPOSITION.md、LAYERS.md、layout.json|
|所有遮罩通道、UV、色彩空間與混合|UE-INTEGRATION.md|
|動態方向、週期、振幅、相位、事件、出場、減少動態|ANIMATION.md、runtime.js、effects.json|
|原生生成/原像素/技術處理區別|provenance.json、README.md|
|檔案缺漏、可重跑檢查、已驗/未驗|INVENTORY.json、proofs、ACCEPTANCE.md|
|後續工作流程/版本優先|AGENTS.md、HANDOFF.md|

圖層數、貼圖數、遮罩數分開寫。位置表沒有新增不需要的Widget；新增七張是材質用技術圖。若Claude只看LAYERS而不讀動畫文件，仍會漏做效果，因此README指定完整閱讀順序。
