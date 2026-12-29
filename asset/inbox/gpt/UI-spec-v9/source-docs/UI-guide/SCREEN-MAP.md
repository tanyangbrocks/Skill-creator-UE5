# 畫面分配與類推表

2026-12-29。最新更正：**T 面板是 A**；這是明確例外，不能以「背景有世界」歸 B。

| 原序 | 畫面 | 風格 | 主參考／類推方式 |
|---|---|---|---|
| 01 | 啟動 | A | [A啟動](styles/A/A_01_title.png) |
| 02 | 角色選擇 | A | [A列表](styles/A/A_02_character-select.png) |
| 03 | 刪除角色確認 | A | [A確認框](styles/A/A_03_character-delete.png) |
| 04 | 創角名稱 | A | 類推[A輸入欄](styles/A/A_07_world-create.png)，保留快速建立、上一步、下一步及名稱欄 |
| 05 | 創角最終確認 | A | [A資訊確認](styles/A/A_05_character-review.png) |
| 06 | 世界選擇 | A | 類推[A列表](styles/A/A_02_character-select.png)，保留返回角色選擇、世界列及創建世界 |
| 07 | 創建世界 | A | [A世界創建](styles/A/A_07_world-create.png) |
| 08 | 生成世界 | A | [A載入](styles/A/A_08_world-generating.png) |
| 09 | 載入地形 | A | 類推A載入氣氛，保留原兩行訊息，不捏造百分比／進度條 |
| 10 | 主世界HUD | B | [最新B HUD v2](styles/B/B_10_hud-explore_v2.png)＋三張局部近圖 |
| 11 | 技能組切換 | B | 類推[B小彈窗](styles/B/B_12_shape.png)，保留五組與V關閉 |
| 12 | 形狀／大小 | B | [B形狀面板](styles/B/B_12_shape.png)，外圍HUD以v2更新 |
| 13 | 地圖 | B | [B地圖](styles/B/B_13_map.png)，外圍HUD以v2更新 |
| 14 | T個人資訊 | **A** | [A個人資訊](styles/A/A_14_personal-panel.png)；誤生成B稿排除 |
| 15 | T技能創建空間 | **A** | [A技能創建空間](styles/A/A_15_skill-space.png)；誤生成B稿排除 |
| 16 | 編輯器缺MP錯誤 | A | 類推[A編輯器](styles/A/A_17_energy-picker.png)，關閉選單，保留原錯誤、紅色警示及數值 |
| 17 | 編輯器能量選單 | A | [A能量選單](styles/A/A_17_energy-picker.png) |
| 18 | 已儲存提示 | A | 類推A編輯器，收起選單、原名12345與儲存提示；不刪既有操作 |
| 19 | 帶技能組圓章HUD | B | B HUD v2已包含右下角技能組1示意，不需重畫整張 |
| 追加 | NPC互動 | B | [已選定B基準](styles/B/B_NPC_basis.png)，十一圓形選項 |
| 未提供 | T職業能力、T內部空間 | **A** | 共用A頁籤與視覺語言，保留實際功能，不憑空補內容 |

原序01～19的原圖在 `sources/`，按相同編號尋找。NPC來源見其JSON與原對話，未假造本機原圖。

所有類推只延伸美術；不移植另一頁的功能、文案或資料。

## v5逐畫面配置

原序01–19及NPC現在各有layout/screens/{編號}.json（NPC為NPC.json），全部匯總在LAYOUT-SCREENS.md。原「類推」只指共用美術，位置與控制項已列明，不再要求實作端自行猜整頁配置。風格板與局部細節不列為功能畫面。
