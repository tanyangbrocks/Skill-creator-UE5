# 本輪入口

本輪只處理R3-1～R3-5，共七張正式PNG。先讀README、SOURCE-CHECK、ASSET-CARDS、INTEGRATION與layout；再看PREVIEW的同位證據。完整來源規範快照在rules/，最新使用者要求與本輪需求優先。

開始下一次修訂先實際開原圖與近圖，對照元件ID與native crop；不能只依需求文字或本輪文字。未看過原圖不能聲稱已比對。新版本另存，不改原圖、不覆寫已通過檔，不把生成候選當正式資產。

重建：node tools/build.cjs → node tools/proofs.cjs → python3 tools/document.py。需要Node sharp與@napi-rs/canvas；本包不安裝新依賴。技術檢查、離線組裝、視覺與UE驗收分列；原圖素材反推不是原生獨立圖層，二倍上採樣不會增加原生細節。

本工作區不是已驗證的遠端checkout。QUEUE/任務表/驗收狀態由整合端依實際repo更新，不代填採用。下輪先讀HANDOFF，再看最新人工回饋。
