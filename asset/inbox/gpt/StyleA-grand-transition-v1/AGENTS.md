# 開工／續接入口

任務：Style A大轉場，標準與創世神兩版。使用者已批准整體方案與修正後神手姿勢，也已授權依序生成、修正、動畫、文件、驗證與打包。例行可逆工作繼續做完，不需每步重問；必要來源缺失或設計衝突才詢問。

1. 確認repo、branch、commit、工作樹，先讀現行根AGENTS與任務規範。此包只附已讀快照，不能宣稱是遠端最新版；來源邊界見rules/SOURCES.md。
2. 開references/combined_approved.png與hands_approved.png，再看相關crop。核准前一版錯誤手勢不作造型依據。最新人工決定：神手從正左右水平延伸，拇指在上弱露出，揭幕前原位淡入，前後姿勢一致。
3. 規格寫到構圖、逐件造型、實際配置三層；每個可見元素對應PNG或程序，數值標定／工程提案分開。採用REFERENCE-MAP、ASSET-CARDS、ANIMATION。
4. 改圖後用同份配置重組，檢查手膜接點、遮滿、新舊頁切換時機、DPI、不同寬高比與等待／錯誤。不能用原圖或線框冒充實作。
5. 更動JS、JSON、shader或素材時同步文件及證據；config.js須同步JSON。先跑tools/render-check、technical-check，再重建影片與對照，最後重做INVENTORY與SHA、ZIP。
6. 分開記錄來源完整、文件、技術、組裝、視覺差異、瀏覽器、UE與推送；前一項完成不代表後一項通過。接入後按ACCEPTANCE回報，更新HANDOFF。

不擴成小轉場、3D、標題或點擊重製。本輪收件匣路徑內工作，不覆寫遊戲實作；沒有提交／推送授權流程的實際執行。
