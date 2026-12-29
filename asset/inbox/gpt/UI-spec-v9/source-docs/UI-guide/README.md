# SkillCreatorUE5 UI指南 v5｜優先修補Style A配置

這版沿用Style A／B方向與所有原圖，補足「有素材卻鋪不準」的配置缺口。T面板仍用A；本輪使用者說B還好，不重新設計B。

## 給GPT／Claude的閱讀順序

1. [AGENTS.md](AGENTS.md)：本次修改規範，未來session繼續沿用。
2. [HANDOFF.md](HANDOFF.md)：版本、來源、真正完成與缺口。
3. [LAYOUT-CONTRACT.md](LAYOUT-CONTRACT.md)：座標／縮放／A元件／層級。
4. [LAYOUT-SCREENS.md](LAYOUT-SCREENS.md)與[layout/screens.json](layout/screens.json)：20個畫面逐項配置。
5. [ASSET-PLACEMENT.md](ASSET-PLACEMENT.md)：素材透明留白與draw rect。
6. [PREVIEW.html](PREVIEW.html)：離線對照器，預設只列A，含參考圖／框位／骨架與本機截圖疊圖。
7. [STYLE-A.md](STYLE-A.md)、[STYLE-B.md](STYLE-B.md)、[SCREEN-MAP.md](SCREEN-MAP.md)、[REVIEW.md](REVIEW.md)：保留既有風格與例外。
8. [VALIDATION.md](VALIDATION.md)及[CHANGELOG-v5.md](CHANGELOG-v5.md)：本次檢查與實際差異。

## 重要界線

新增數值是v5制定的實作起始規格，並非原圖逐像素量測，也未經使用者逐值核准或UE實機驗證。配置數值的存在不保證美術完整還原；先做一頁A編輯器對照，再展開其他頁。

來源v4入口原文保留於[README.v4.md](README.v4.md)。舊參考圖、19張原畫面、原提示詞與27張後續零件未改。零件在同層UI-parts-A、UI-parts-B、UI-icon-batch10；它們原README仍保留原交付紀錄。

本包相對repo根路徑為asset/inbox/gpt/，只更新指南與新增配置／工具；不修改正式程式或執行期資源。根AGENTS尚未修改，請整合端採用[ROOT-AGENTS-LINK.md](ROOT-AGENTS-LINK.md)使其他目錄工作的session也能找到規範。

## 更新配置的方法

先改layout/screens.json或components／tokens，再執行`python3 asset/inbox/gpt/UI-guide/tools/refresh.py`同步分檔、表格與預覽；執行`python3 asset/inbox/gpt/UI-guide/tools/validate.py`檢查資料與原圖雜湊。工具只在本指南子樹寫入，不改遊戲。
