# 重點圖示清單：建議交給 GPT 生成（草案，待使用者確認）

2026-12-29。依據：`asset/skill-editor-icons/manifest.json`（共 267 個）、GPT 的 A 編輯器基準圖。
分法：267 個線條圖示已由程式「筆刷化」（`asset/ui-proc-samples/editor-icons/`），夠用於小尺寸。下列是**程式做不出體積與亮面、較常以大尺寸出現**的圖示，才建議交給 GPT。後面括號的數量是我依用途估的，不是使用者確認的需求。

## 判準
- 出現在節點中心的大徽記、左側圖騰磚、節點類型選單（尺寸大、使用者看得最久）。
- 圖案本身代表一個具體概念（火、冰、魂、星），不是抽象符號（箭頭、括號、運算子）。
- 不列：運算符、比較符、座標軸、介面按鈕、數學與邏輯圖示，這些筆刷線條就夠。

## 第一優先：圖騰與能量類型（26 個）
圖騰磚 8 個、能量類型 18 個。範例圖裡左側磚與節點徽記就是這兩類，最顯眼。
- SkEd_080　emb:Branch　分流
- SkEd_081　emb:Choice　選擇
- SkEd_082　emb:Define　定義圖騰
- SkEd_083　emb:Energy　能量圖騰
- SkEd_084　emb:Execute　執行
- SkEd_085　emb:If　如果
- SkEd_086　emb:Repeat　重複
- SkEd_087　emb:Require　使用條件
- SkEd_103　mana:ao_shu　奧術
- SkEd_104　mana:chao_neng　超能
- SkEd_105　mana:fa_dao　法道
- SkEd_106　mana:gai_nian　概念
- SkEd_107　mana:gui_dao　詭道
- SkEd_108　mana:hun_dao　魂道
- SkEd_109　mana:ji_neng　技能
- SkEd_110　mana:mo_fa　魔法
- SkEd_111　mana:shen_li　神力
- SkEd_112　mana:shen_sheng　神聖力
- SkEd_113　mana:wu_dao　武道
- SkEd_114　mana:xian_dao　仙道
- SkEd_115　mana:xing_neng　星能
- SkEd_116　mana:xun_neng　導能
- SkEd_117　mana:yao_li　妖力
- SkEd_118　mana:yi_dao　意道
- SkEd_119　mana:yuan_neng　源能
- SkEd_120　mana:zhi_ye　職業

## 第二優先：動作類型（35 個）
節點中心徽記，例如衝刺、投射、召喚。
- SkEd_000　act_area　act_area
- SkEd_001　act_area:around　act_area:around
- SkEd_002　act_area:beam　act_area:beam
- SkEd_003　act_area:distant　act_area:distant
- SkEd_004　act_area:fan　act_area:fan
- SkEd_005　act_dash　act_dash
- SkEd_006　act_dodge　act_dodge
- SkEd_007　act_domain_barrier　act_domain_barrier
- SkEd_008　act_domain_terrain　act_domain_terrain
- SkEd_009　act_domain_weather　act_domain_weather
- SkEd_010　act_morph_flight　act_morph_flight
- SkEd_011　act_morph_invisible　act_morph_invisible
- SkEd_012　act_morph_possession　act_morph_possession
- SkEd_013　act_morph_speed　act_morph_speed
- SkEd_014　act_morph_strengthen　act_morph_strengthen
- SkEd_015　act_passive_continuous　act_passive_continuous
- SkEd_016　act_passive_switch　act_passive_switch
- SkEd_017　act_portal　act_portal
- SkEd_018　act_projectile　act_projectile
- SkEd_019　act_projectile:energy　act_projectile:energy
- SkEd_020　act_projectile:physical　act_projectile:physical
- SkEd_021　act_summon　act_summon
- SkEd_022　act_summon:building　act_summon:building
- SkEd_023　act_summon:guardian　act_summon:guardian
- SkEd_024　act_summon:minion　act_summon:minion
- SkEd_025　act_summon:turret　act_summon:turret
- SkEd_026　act_summon:vehicle　act_summon:vehicle
- SkEd_027　act_summon:weapon　act_summon:weapon
- SkEd_028　act_technique　act_technique
- SkEd_029　act_technique:punch　act_technique:punch
- SkEd_030　act_technique:sword　act_technique:sword
- SkEd_031　act_technique_shield　act_technique_shield
- SkEd_032　act_teleport　act_teleport
- SkEd_260　act_zone　act_zone
- SkEd_261　act_zone_dispel　act_zone_dispel

## 第三優先：元素、異常狀態、法則（35 個）
修飾刻印的屬性類，圖案具體（火、冰、雷、暈眩、結凍…），做出辨識度很有價值。
- SkEd_122　mod:attach_element:光　光
- SkEd_123　mod:attach_element:冰　冰
- SkEd_124　mod:attach_element:土　土
- SkEd_125　mod:attach_element:暗　暗
- SkEd_126　mod:attach_element:木　木
- SkEd_127　mod:attach_element:毒　毒
- SkEd_128　mod:attach_element:水　水
- SkEd_129　mod:attach_element:火　火
- SkEd_130　mod:attach_element:金　金
- SkEd_131　mod:attach_element:雷　雷
- SkEd_132　mod:attach_element:風　風
- SkEd_134　mod:attach_law:世界　世界
- SkEd_135　mod:attach_law:創造　創造
- SkEd_136　mod:attach_law:因果　因果
- SkEd_137　mod:attach_law:時間　時間
- SkEd_138　mod:attach_law:極點　極點
- SkEd_139　mod:attach_law:次元　次元
- SkEd_140　mod:attach_law:混沌　混沌
- SkEd_141　mod:attach_law:無量　無量
- SkEd_142　mod:attach_law:生死　生死
- SkEd_143　mod:attach_law:空間　空間
- SkEd_144　mod:attach_law:輪迴　輪迴
- SkEd_145　mod:attach_law:造化　造化
- SkEd_146　mod:attach_law:陰陽　陰陽
- SkEd_147　mod:attach_law:靈魂　靈魂
- SkEd_149　mod:attach_status:即死　即死
- SkEd_150　mod:attach_status:恐懼　恐懼
- SkEd_151　mod:attach_status:暈眩　暈眩
- SkEd_152　mod:attach_status:流血　流血
- SkEd_153　mod:attach_status:無敵　無敵
- SkEd_154　mod:attach_status:燒傷　燒傷
- SkEd_155　mod:attach_status:石化　石化
- SkEd_156　mod:attach_status:結凍　結凍
- SkEd_157　mod:attach_status:霸體　霸體
- SkEd_158　mod:attach_status:麻痺　麻痺

## 不交給 GPT（其餘）
mod 的其他類（藍、綠、橘修飾等）、calc、cmp、op、comp、flow、rp、tr、ui、st、sub、form 等，共約 171 個，維持程式筆刷化版本。

## 給 GPT 的規格（建議，尚未與 GPT 確認）
- Style A（見 `asset/inbox/gpt/UI-guide/STYLE-A.md`）。
- 單一圖示一張、透明底 PNG、無文字、無外框；512×512，主體約占 70%，四周留光暈空間。
- 檔名用本表的編號，例如 `SkEd_031_v1.png`，附同名 `.json`（task、item、tool、date、完整 prompt、style_ref、license_note）。
- 先交第一優先 26 個，使用者看過質感再決定是否做第二、第三優先。
- **透明邊緣要乾淨**（2026-12-29 實測加入）：前幾批透明背景圖，透明與半透明像素的顏色裡殘留黃、紅色鍵色，忽略透明度的檢視器與雙線性取樣會露出。請 GPT 交件前確認：透明處不留黃或紅的殘色；半透明邊緣的顏色要接近旁邊的主體色，不要是鮮豔的色鍵色。我們收到後會先跑 `scripts/ui-proc/clean_matte.py` 清一次，但來源乾淨比事後清理好。
- 光暈是否畫進圖，或交給程式疊加，要先與 GPT 說明：建議圖內只含發光的主體，外暈由程式加，這樣縮放時不會糊。

## 進度更新（2026-12-29）

三張代表樣張（能量圖騰、魔法、仙道）已由 GPT 交付，放在 `asset/inbox/gpt/UI-icon-trial/`，**待使用者驗收**，尚未決定採用。電腦端用腳本做了同樣三張的對照（`asset/ui-proc-samples/lit-trial/`），評估見 `docs/紀錄-介面素材製作過程.md`：腳本可達約六成質感，輪廓與流光方向做不到。

### 剩下建議交給 GPT 的（輪廓需要重畫，共 10 個）
- SkEd_103　mana:ao_shu　奧術
- SkEd_104　mana:chao_neng　超能
- SkEd_105　mana:fa_dao　法道
- SkEd_107　mana:gui_dao　詭道
- SkEd_108　mana:hun_dao　魂道
- SkEd_111　mana:shen_li　神力
- SkEd_115　mana:xing_neng　星能
- SkEd_117　mana:yao_li　妖力
- SkEd_118　mana:yi_dao　意道
- SkEd_119　mana:yuan_neng　源能

### 第一優先裡改用腳本批次做（13 個，輪廓是幾何符號，腳本打光就夠）
- SkEd_080　emb:Branch　分流
- SkEd_081　emb:Choice　選擇
- SkEd_082　emb:Define　定義圖騰
- SkEd_084　emb:Execute　執行
- SkEd_085　emb:If　如果
- SkEd_086　emb:Repeat　重複
- SkEd_087　emb:Require　使用條件
- SkEd_106　mana:gai_nian　概念
- SkEd_109　mana:ji_neng　技能
- SkEd_112　mana:shen_sheng　神聖力
- SkEd_113　mana:wu_dao　武道
- SkEd_116　mana:xun_neng　導能
- SkEd_120　mana:zhi_ye　職業

### 第二、第三優先
動作類型 35 個、元素／異常狀態／法則 35 個，預設全部先用腳本做；看過腳本成果後，再從中挑輪廓特別要緊的送 GPT。清單見上方原表。

### 全部交付前還需決定
- GPT 三張是否採用，或要增加筆觸、調亮度。
- 既有圖示若靠純白貼圖在執行期染色，不能直接換成彩圖；整合端要先核對。
