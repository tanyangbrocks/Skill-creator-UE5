# UI v5 跨session交接

目標：修補Style A「有素材仍鋪不準」的交付缺口。這次優先A，B已有的素材／切片資料保留，未重新設計B。

## 真正讀到的來源

SkillCreatorUE5_UI_Styles_AB_v4.zip的全部六份指南、manifest與A/B參考圖；StyleA_UI_parts_8.zip、StyleB_UI_parts_9.zip與StyleA_icons_batch10.zip的README、JSON／layout及PNG。舊主包源Library ID：libfile_8d596e5ff4d48191a4409df35e005538。來源原圖與零件未修改。

## 發現與已修補

v4有風格與區域關係，缺逐畫面的配置契約。B後續零件有精確來源裁切及九宮格，並非完全無數字；主要缺口是沒有接到整體畫面的位置。新增20個畫面配置、A元件內部規則、素材註冊、縮放與層級、離線配置對照器及寫檔規範。數值是本次制定的可比較起始規格，未冒稱原圖量測或使用者逐值核准。

## 後續步驟

1. 由整合端把ROOT-AGENTS-LINK引用接入repo根入口，並讀最新程式／素材清單；本次未取得實作畫面與最新程式。
2. 先打開PREVIEW.html選17編輯器，比較參考圖、配置框與骨架。節點fixture只是比較，不覆寫存檔。實作端接入真端口、資料與節點大小。
3. 核對UE既有DPI：只縮一次。檢查圖片canvas透明留白，使用註冊後的draw rect。先做靜態1:1檢查再動畫。
4. 在1920×1200及1920×1080截圖對照，先修幾何，再處理質感；T14／15與其他A選單依共享元件展開。
5. 缺件先按ASSET-REQUESTS盤點；此次不新增生圖。後續生圖仍須先詢問。

## 尚未解決／不可宣稱

未在UE編譯或執行、未取得Claude的問題截圖、未確定真正DPI或字型，沒有證明原美術可由程式完整重現。A節點本體、網格與小雲角不是完整生產素材；CSS骨架只示範位置。B局部近圖不是動態資產。repo根入口未自動更改，本包未推送repo。

啟動文字：請先讀asset/inbox/gpt/UI-guide/AGENTS.md、README、LAYOUT-CONTRACT和HANDOFF。優先診斷Style A配置，沿用screens.json；不重生素材、不改節點拓撲和T用A規則。先交一張代表畫面的實際對照結果，再擴展其餘畫面，回報真正驗證與仍缺的美術。
