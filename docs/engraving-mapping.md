# 刻印對照表（節點化 P2 前置）

產生日期：2026-12-22。資料來源：`TotemLibrary.cpp`（117 個刻印）、`USpellCaster.cpp`、`SpellCompiler.cpp`、`ExecutionLoop.cpp`。

## 一、重點結論

1. **117 個刻印全部帶進新模型**：29 個行動刻印 → 動作刻印；其餘 88 個 → 修飾刻印（其中 8 個異常狀態類建議併成一個〔附加異常狀態〕）。
2. **88 個非行動刻印中，執行端有處理的只有 14 個**（以編號字串比對；`red_stun`、`orange_*` 四個、`blue_multi`、`white_dmg`、`green_death_replace`、`green_invincible`、`yellow_hp_cost`、`elem_` 四個）。其餘 74 個只存在資料庫，**玩家放了也沒有效果**。這是「設定與實作落差」，不是新模型造成的。
3. **29 個行動刻印中有 10 個疑似未執行**（變幻 5、領域 3、被動 2）：`DispatchAction` 比對的編號（`act_morph_apply`、`act_domain_activate`、`act_fire_projectile`、`act_summon_entity`）資料庫裡沒有。投射物與召喚走容器路徑所以不受影響。此點**待驗證**（我只讀了程式碼，沒在遊戲內確認）。
4. **更正我先前的說法**：我先前說「玩家血量 > 100 現在寫得出來」是**錯的**。引擎讀玩家血量的唯一管道是 `WaitCondition`，而且只能判斷「低於門檻」，**沒有指令能把玩家血量讀進變數**，所以不能與數值比較、也不能判斷「大於」。見第三節。
5. 被動偵測 7 種裡，**投射物進入範圍、敵方蓄力攻擊、狀態變化 3 種編譯器根本沒處理**（調色盤有，但編譯時會記「未處理的積木型別」警告），玩家放了不會有效果。

## 二、117 個刻印逐項對照

欄位：縮放＝效果曲線（Hyperbolic 雙曲線／Linear 線性）；能力點＝基礎成本；執行端＝`USpellCaster` 等是否有實際處理。「插槽」欄標「待確認」者，是我猜測可能需要插槽、但**沒讀過它的語意**，需你確認或我再讀程式。

| 編號 | 名稱 | 色 | 縮放 | 能力點 | 等級／限制 | 執行端 | 新模型歸類 | 插槽 |
|---|---|---|---|---|---|---|---|---|
| `white_dmg` | 傷害增幅 | White | Hyperbolic | 2 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `white_pen` | 穿透 | White | Hyperbolic | 2 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `white_fixed` | 固定傷害 | White | Linear | 2 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `white_crit` | 暴擊機率 | White | Hyperbolic | 3 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `white_multi_hit` | 連續傷害 | White | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `white_ignore_def` | 無視防禦 | White | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `white_ignore_res` | 無視抗性 | White | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `orange_push` | 擊退 | Orange | Linear | 3 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `orange_slow` | 減速 | Orange | Hyperbolic | 3 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `orange_freeze` | 凍結機率 | Orange | Hyperbolic | 4 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加異常狀態〕（狀態＝Frozen） | 狀態〔選單〕、機率／數值 |
| `orange_pull` | 牽引 | Orange | Linear | 3 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `orange_levitate` | 浮力 | Orange | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `orange_pos_swap` | 位置交換 | Orange | Linear | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `orange_rand_tp` | 隨機傳送 | Orange | Linear | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `orange_prop_change` | 性質改造 | Orange | Linear | 7 | — | **無**（只在資料庫，執行端未引用） | **不做**（先不納入新模型） | — |
| `orange_reflect_atk` | 反射攻擊 | Orange | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `orange_charm` | 操控 | Orange | Hyperbolic | 8 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `blue_multi` | 多段發動 | Blue | Linear | 5 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `blue_chargeable` | 可儲存式 | Blue | Linear | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `blue_condition_trigger` | 條件觸發 | Blue | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | **移除**（改用「如果」結構圖騰） | — |
| `blue_no_interrupt` | 不可打斷 | Blue | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `blue_quick_cancel` | 快速取消 | Blue | Linear | 2 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `blue_track_trail` | 軌跡記錄 | Blue | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `blue_track_replay` | 軌跡回播 | Blue | Linear | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_stun` | 暈眩機率 | Red | Hyperbolic | 4 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加異常狀態〕（狀態＝Stun） | 狀態〔選單〕、機率／數值 |
| `red_instakill` | 瞬殺機率 | Red | Hyperbolic | 8 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝InstantDeath） | 狀態〔選單〕、機率／數值 |
| `red_combo_break` | 斷招 | Red | Hyperbolic | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_sense_deprive` | 感官剝奪 | Red | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_stack_amplify` | 狀態疊加強化 | Red | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_effect_steal` | 效果劫奪 | Red | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_target_replace` | 目標替代 | Red | Hyperbolic | 7 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_dot` | 持續傷害 | Red | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_ability_seal` | 能力封印 | Red | Hyperbolic | 7 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_ability_copy` | 能力複製 | Red | Hyperbolic | 8 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_ability_steal` | 能力奪取 | Red | Hyperbolic | 10 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `red_burn` | 燒傷 | Red | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝Burn） | 狀態〔選單〕、機率／數值 |
| `red_bleed` | 流血 | Red | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝Bleed） | 狀態〔選單〕、機率／數值 |
| `red_petrify` | 石化 | Red | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝Petrify） | 狀態〔選單〕、機率／數值 |
| `red_fear` | 恐懼 | Red | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝Fear） | 狀態〔選單〕、機率／數值 |
| `red_paralyze` | 麻痺 | Red | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加異常狀態〕（狀態＝Paralysis） | 狀態〔選單〕、機率／數值 |
| `green_shield` | 護盾值 | Green | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_heal` | 回復效果 | Green | Linear | 2 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_death_replace` | 死亡替代 | Green | Hyperbolic | 8 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `green_dmg_to_heal` | 傷害轉治療 | Green | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_observe` | 觀測強化 | Green | Linear | 2 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_evasion` | 閃避強化 | Green | Hyperbolic | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_lifesteal` | 吸血 | Green | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_reflect` | 反彈 | Green | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_invincible` | 無敵 | Green | Linear | 10 | — | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `green_super_armor` | 霸體 | Green | Linear | 7 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_tracking` | 追蹤 | Green | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `green_mark` | 附加標記 | Green | Linear | 3 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印（標記另外定義） | 標記〔選單，選項為已定義的標記〕 |
| `purple_discover` | 選擇型效果 | Purple | Linear | 5 | — | **無**（只在資料庫，執行端未引用） | **改為結構圖騰〔選擇〕**（不再是刻印） | —（結構圖騰有 N 個輸出支） |
| `purple_rhythm` | 節奏輸入加強 | Purple | Linear | 4 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `purple_puzzle` | 謎題挑戰 | Purple | Linear | 6 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `purple_bullet_ctrl` | 子彈操控 | Purple | Linear | 7 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `purple_fps` | 第一人稱射擊 | Purple | Linear | 8 | — | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `yellow_cd` | 冷卻限制 | Yellow | Linear | 5 |  限制型 | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `yellow_mp` | MP消耗限制 | Yellow | Linear | 5 |  限制型 | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `yellow_range` | 射程限制 | Yellow | Linear | 4 |  限制型 | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `yellow_hp_cost` | HP代價 | Yellow | Linear | 8 |  限制型 | 有（`USpellCaster.cpp` 以編號處理） | 修飾刻印 | — |
| `yellow_use_condition` | 使用條件 | Yellow | Linear | 6 |  限制型 | **無**（只在資料庫，執行端未引用） | **改為結構圖騰〔使用條件〕**（不再是刻印；接在能量／定義圖騰右側的門檻埠；限制型，負能力點） | 條件〔條件型〕（多個條件以且／或刻印組合） |
| `yellow_negative_cost` | 負面代價 | Yellow | Linear | 7 |  限制型 | **無**（只在資料庫，執行端未引用） | 修飾刻印 | — |
| `elem_metal` | 金屬性 | Elemental | Hyperbolic | 4 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_wood` | 木屬性 | Elemental | Hyperbolic | 4 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_water` | 水屬性 | Elemental | Hyperbolic | 4 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_fire` | 火屬性 | Elemental | Hyperbolic | 4 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_earth` | 土屬性 | Elemental | Hyperbolic | 4 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_ice` | 冰屬性 | Elemental | Hyperbolic | 5 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_wind` | 風屬性 | Elemental | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_light` | 光屬性 | Elemental | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_dark` | 暗屬性 | Elemental | Hyperbolic | 6 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_thunder` | 雷屬性 | Elemental | Hyperbolic | 6 | — | 有（`USpellCaster.cpp` 以編號處理） | 併入〔附加元素〕 | 元素〔選單〕 |
| `elem_poison` | 毒屬性 | Elemental | Hyperbolic | 5 | — | **無**（只在資料庫，執行端未引用） | 併入〔附加元素〕 | 元素〔選單〕 |
| `act_area_fan` | 扇形衝擊發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_area_around` | 周身衝擊發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_area_distant` | 遠距圓形衝擊發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_area_beam` | 射線衝擊發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_technique_sword` | 劍技發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_technique_punch` | 拳擊發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_technique_shield` | 盾防發動 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_projectile_energy` | 能量投射發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_projectile_physical` | 實物投射發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_passive_continuous` | 持續偵測發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_passive_switch` | 開關切換發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_morph_speed` | 加速形態發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_morph_flight` | 飛行形態發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_morph_invisible` | 隱身形態發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_morph_strengthen` | 強化形態發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_morph_possession` | 附體形態發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_dash` | 衝刺 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_teleport` | 瞬移 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_dodge` | 閃避翻滾 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_portal` | 傳送門建立 | Action | Linear | 0 | — | 有（`DispatchAction` 直接處理） | 動作刻印 | — |
| `act_summon_minion` | 召喚精靈發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_summon_turret` | 召喚砲台發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_summon_guardian` | 召喚護衛發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_summon_weapon` | 召喚武器發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_summon_building` | 召喚建築發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_summon_vehicle` | 召喚載具發動 | Action | Linear | 0 | — | 經容器路徑（`ContainerActionIds`）；召喚物 AI 尚未實作（W-11） | 動作刻印 | — |
| `act_domain_barrier` | 結界領域發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_domain_terrain` | 地形改造發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `act_domain_weather` | 天候操控發動 | Action | Linear | 0 | — | **疑似未執行**：`DispatchAction` 比對的是 `act_morph_apply`／`act_domain_activate`，資料庫沒有這些編號（待驗證） | 動作刻印 | — |
| `law_time` | 時間 | Law | Hyperbolic | 15 | LV50 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_space` | 空間 | Law | Hyperbolic | 15 | LV50 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_genesis` | 造化 | Law | Hyperbolic | 15 | LV50 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_causality` | 因果 | Law | Hyperbolic | 15 | LV50 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_cycle` | 輪迴 | Law | Hyperbolic | 20 | LV65 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_life_death` | 生死 | Law | Hyperbolic | 20 | LV65 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_soul` | 靈魂 | Law | Hyperbolic | 20 | LV65 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_yin_yang` | 陰陽 | Law | Hyperbolic | 20 | LV65 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_extreme` | 極點 | Law | Hyperbolic | 25 | LV80 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_infinite` | 無量 | Law | Hyperbolic | 25 | LV80 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_create` | 創造 | Law | Hyperbolic | 25 | LV80 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_dimension` | 次元 | Law | Hyperbolic | 25 | LV80 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_world` | 世界 | Law | Hyperbolic | 30 | LV100 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |
| `law_chaos` | 混沌 | Law | Hyperbolic | 30 | LV100 | **無**（只在資料庫，執行端未引用） | 併入〔附加法則〕 | 法則〔選單〕 |

## 三、被動偵測與「比較刻印」（你的提案）

你的方向正確，而且能大幅簡化：**不再需要「被動專屬結構」那一整類**。被動偵測都變成「如果」＋條件刻印；被動的差別只剩「怎麼觸發」。

| 舊積木 | 新做法 | 現況與缺口 |
|---|---|---|
| 生命值低於 N% | **比較刻印**：左〔玩家屬性：生命值／生命值%／魔力值／魔力值%〕，運算符，右〔數值〕 | 缺：**讀玩家屬性進變數的指令**（新增 `ReadPlayerStat`，使用現有 `PlayerStatsQuery`）。有了它，「大於」「等於」「介於」都能寫 |
| 魔力值低於 N% | 同上 | 同上 |
| 敵人進入範圍時 | 比較刻印：左〔附近敵人數量(半徑)〕 > 0 | **現有 `QueryNear` 就能做**，不用新指令 |
| 受到攻擊時 | 條件刻印〔本幀受到傷害〕（條件型） | 引擎有 `TookDamageThisTickFn`，缺「讀進變數」的指令 |
| 投射物進入範圍時 | 比較刻印：左〔附近投射物數量(半徑)〕 > 0 | **缺**：引擎沒有查詢投射物的注入點（新增） |
| 敵方蓄力攻擊時 | 條件刻印〔範圍內有敵人正在蓄力(半徑)〕 | **缺**：敵人蓄力狀態查詢 |
| 狀態變化時 | 條件刻印〔狀態〔選單〕剛施加／剛解除〕 | **缺**：狀態變化事件 |
| 連擊結束時 | 不帶進（已決定），保留預留名稱 | — |

**被動的觸發語意要先定**：舊的 `WaitCondition` 是「卡住等到條件成立再往下」；新模型中被動的做法建議是「每個 tick 評估入口，『如果』使用『剛成立時』觸發」。但降階轉換器目前**尚未支援邊緣觸發**（第二批回報為不支援），所以被動形態要等邊緣觸發對應完成（P1.5）。

**需要新增的引擎項目**（併入 P1.5 第 1 項）：`ReadPlayerStat`、讀布林事件進變數、投射物查詢、敵人蓄力查詢、狀態變化事件、邊緣觸發降階。

## 四、「附加異常狀態」合併評估

**建議合併，並用狀態選單插槽。** 可合併的 8 個：暈眩（Stun）、燒傷（Burn）、流血（Bleed）、石化（Petrify）、恐懼（Fear）、麻痺（Paralysis）、凍結機率（Frozen）、瞬殺機率（InstantDeath）。括號是 `UGasEffectRegistry` 的狀態名稱（共 24 個 GE 資產）。

| 面向 | 評估 |
|---|---|
| 好處 1 | 新增狀態不用新增刻印：狀態選單直接讀狀態註冊表，24 個 GE 中的負面狀態自動可選 |
| 好處 2 | 與元素／狀態拆分計畫一致（狀態名稱從核心拿掉，只當資料） |
| 好處 3 | **風險最低**：這 8 個裡只有 `red_stun`（與 `orange_freeze` 的凍結時間）執行端有處理，其餘本來就沒效果，合併不會弄壞現有行為 |
| 代價 1 | **能力點與等級不同**：目前暈眩 4 點、石化 6 點、瞬殺 8 點。合併後成本要依狀態查表（每個狀態一筆：基礎成本、等級、縮放曲線） |
| 代價 2 | **效果數值的意義不同**：暈眩／石化是「機率」（雙曲線），燒傷／流血是「強度」（線性）。需每個狀態定義「數值代表什麼」，插槽裡多一個「機率」或「持續時間」參數 |
| 代價 3 | 舊存檔：`red_burn` 等編號要保留為別名，遷移成〔附加異常狀態〕＋狀態選單，投入點數保留 |
| 不合併的 | `red_dot`（持續傷害）、`red_combo_break`、`red_effect_steal`、`red_target_replace`、`red_ability_copy`／`steal`、`red_stack_amplify`、`red_sense_deprive`、`red_ability_seal`：它們不是單純「附加某狀態」，保留為獨立修飾刻印（`red_ability_seal` 可再議，語意接近 EnergySeal／SkillSeal） |

同樣道理，**11 個元素刻印**也可併成〔附加元素〕＋元素選單，**14 個法則刻印**也可併成〔法則〕＋選單。但元素與法則的成本、等級差異更大（法則 15–30 點、LV50–100），且元素目前有 4 個接到執行端，我建議等你決定元素／狀態拆分計畫的資料格式後再一併處理，這裡先不合併。

## 五、新模型新增的刻印（現有 117 個之外）

| 類別 | 刻印 | 插槽 |
|---|---|---|
| 條件 | 比較（左、運算符、右）、且、或、非、本幀受到傷害、狀態剛施加／解除 | 數值或條件型插槽 |
| 數值 | 玩家屬性〔選單〕、敵人屬性〔選單：hp／maxhp／mp／maxmp／x／y／z〕、四則運算、取變數、附近敵人數量、附近投射物數量、最近敵人（實體型）、列表取值、向量運算 | 依型別 |
| 呼叫 | 呼叫定義圖騰〔圖騰參照〕、施放其他技能整構 | 圖騰參照 |
| 修飾 | 延遲（秒／幀）、效果標示（開始／結束時）、發動模式 | 數值 |
| 動作 | 設變數、設實體屬性、移動到座標、施加狀態、廣播、攔截、錨點／回溯、終止技能整構、跳出／繼續 | 依型別 |

## 六、使用者決定（2026-12-22，已定案）

1. **〔附加異常狀態〕要做**，成本依狀態查表（每個狀態一筆：基礎成本、等級、縮放曲線、「數值代表機率或強度」）。
2. **元素與法則也合併**：〔附加元素〕＋元素選單、〔附加法則〕＋法則選單。成本與等級同樣依選項查表（元素 4–6 點；法則 15–30 點、LV50–100）。舊編號（`elem_*`、`law_*`）保留為別名供遷移使用。
3. 幾個特殊刻印：
   - **附加標記**：「標記」另外定義，刻印用選單選取。（標記定義放在技能整構內，還是遊戲全域？**待確認**）
   - **條件觸發（`blue_condition_trigger`）**：移除，改用「如果」。舊存檔含此刻印者，遷移時丟棄並列入報告。
   - **使用條件（`yellow_use_condition`）**：**改為結構圖騰〔使用條件〕**（接在能量／定義圖騰右側的門檻埠）；條件符合，該圖騰才有生效的可能。可使用的條件是一整串，以且／或刻印組合。這是「刻印有安裝位置限制」的新概念（刻印定義需有「可安裝於」清單）。條件不符時的行為（不扣 MP 不施放，或是施放失敗）**待確認**。
   - **選擇型效果（`purple_discover`）**：改為**結構圖騰〔選擇〕**：玩家從多個效果中選一個，可發生在技能發動途中（不一定在開始施放時）。結構圖騰從 4 種變 5 種（如果、重複、分流、執行、選擇）。需新增引擎能力：執行暫停等待玩家選擇（類似 `WaitCondition` 的暫停狀態）與一個選擇介面的注入點。原本的能力點（5 點）如何處理**待確認**。
   - **性質改造（`orange_prop_change`）**：先不做，不納入新模型；舊存檔含此刻印者，遷移時丟棄並列入報告。
4. 沒有執行端處理的 74 個刻印：**保留，在畫面上灰顯並註明「尚未實作」**（原因：世界系統尚未完成，許多效果依賴它）。
5. 疑似未執行的 10 個行動刻印：**不另外確認**（遊戲目前打不開）。仍記為風險，待遊戲可執行後再查。

### 補充決定（2026-12-22）

- **〔使用條件〕改為結構圖騰**，取代上面「安裝位置限制」的做法；條件不符時**不扣 MP、不施放**。詳見節點化計畫第十三之七。
- **標記就是定義圖騰**：〔附加標記〕的選單列出同一技能整構內的定義圖騰。
- **結構圖騰可有能力點（多數為 0）**：〔選擇〕5 點、〔使用條件〕負值。
- 第六節第 3 項中「使用條件限安裝在能量／定義圖騰」「標記定義位置待確認」「選擇能力點待確認」三處，以本補充為準。

## 七、再合併評估（2026-12-23，依使用者準則重做）

**合併準則（使用者定）：同一種執行方式，只是對象不同，才合併**（附加 A、附加 B、召喚 A、召喚 B）；執行概念不同就不併。**只是評估，沒有改程式。** 上一版把概念不同的（額外操作、替代效果、傷害轉化、能力操作）也算進去，已撤回。

合併的共同代價：每個選單項各有成本、等級、縮放，要查表；舊編號保留為別名；降階時換回舊編號（已併的三個就是這樣做的）。

| 提案 | 併入哪些 | 選單（對象） | 好處 | 代價／風險 | 建議 | 要先決定 |
|---|---|---|---|---|---|---|
| 召喚 | 召喚精靈／砲台／護衛／武器／建築／載具 6 → 1〔召喚〕 | 對象：精靈、砲台、護衛、武器、建築、載具 | 同一個動作「召喚一個東西」，只差召喚什麼；加新召喚物不用新刻印 | 基礎 14–22 點、解鎖 LV30 要依對象查表；執行端目前是容器路徑，降階時換回舊編號 | 建議做 | — |
| 範圍衝擊 | 扇形／周身／遠距圓形／射線 4 → 1〔範圍衝擊〕 | 對象（形狀）：扇形、周身、遠距圓形、射線 | 同一個動作「在某個形狀範圍爆炸」，只差形狀 | 基礎 8–10 點依形狀查表；射線是直線光束、爆炸半徑算法不同，但仍是『放出一個範圍效果』 | 建議做 | — |
| 變幻形態 | 加速／飛行／隱身／強化／附體 5 → 1〔變幻〕 | 對象：加速、飛行、隱身、強化、附體 | 同一個動作「進入某種形態」 | 基礎 10–20 點、LV20 依對象查表；目前執行端都疑似沒做，併了也不影響現況 | 建議做 | — |
| 領域 | 結界／地形改造／天候操控 3 → 1〔領域〕 | 對象：結界、地形、天候 | 同一個動作「改變一片環境」，只差改變什麼 | 基礎 20–30 點、LV50 依對象查表；執行端疑似都沒做 | 建議做 | — |
| 近戰武技 | 劍技／拳擊 2 → 1〔近戰武技〕 | 對象：劍、拳 | 兩者執行方式相同（在面前偏移處爆炸，只差偏移與半徑） | 盾防不併：它的設計是防禦與反擊，執行方式不同（目前程式只是佔位） | 建議做 | — |
| 投射物 | 能量投射／實物投射 2 → 1〔投射物〕 | 對象：能量、實物 | 同一個動作「發射投射物」，命中行為相同，差在走不走容器路徑 | 基礎 10／12 點依對象查表 | 建議做 | — |
| 直線位移 | 衝刺／閃避翻滾 2 → 1〔直線位移〕 | 方向：向前、向後 | 兩者都是沿面向直線移動、遇牆停；只差方向與最遠格數（10／5） | 格數不同要依選項帶預設值；基礎 8／10 點 | 建議做 | — |
| 瞬間位移 | 瞬移／傳送門 2 → 1〔瞬間位移〕 | 對象：瞬移、傳送門 | 目前傳送門的行為與瞬移完全相同（最遠 20 格倒找空氣格） | 傳送門設計上應是「建立一對門」，若日後要做成不同行為就不該併，要你決定 | 待你決定 | 傳送門日後是否做成真正的傳送門（一對、可被進入） |
| 無視減傷 | 無視防禦／無視抗性 2 → 1〔無視減傷〕 | 對象：防禦、抗性 | 兩者公式完全相同（a＝0.8、5 點），只差無視哪一種 | 〔穿透〕（a＝0.5、2 點）若也是「無視一部分」就會與無視防禦重複，應確認後刪除而不是併 | 建議做（前兩項） | 穿透指的是什麼 |
| 強制位移 | 擊退／牽引 2 → 1〔強制位移〕 | 方向：推開、拉近 | 執行端是同一段邏輯，只差方向 | 位置交換、隨機傳送、浮力是不同的移動方式，不併 | 建議做（只併這兩項） | — |
| 附加狀態 | 把〔附加異常狀態〕改名〔附加狀態〕，加入霸體、無敵；日後減速、持續傷害等有了狀態再加 | 對象：狀態表裡的任何狀態；另加「對象」選單（自己／目標） | 異常狀態表已有霸體、無敵，刻印與狀態重複；同一個動作「附加某個狀態」 | 現在的語意是對敵人，要加對象選單；護盾、回復是數值不是狀態，不併；減速、操控、失明等狀態表還沒有 | 霸體、無敵建議做；其餘等狀態表補齊 | 元素與狀態拆分計畫的結果 |
| 限制 | 冷卻／MP 消耗／射程／HP 代價／負面代價 5 → 1〔限制〕 | 對象：冷卻、MP、射程、HP、負面效果 | 做法都是「加一項限制換回能力點」，換點率查表（5／5／4／8／7） | 各項單位不同（秒、%MP、格、HP、負面等級），要逐項定義；是否算「同一種執行方式」由你判斷 | 待你決定 | 冷卻、MP、射程這類限制是否視為同一種 |
| 撤回：額外操作 4 個 | 節奏輸入／謎題／子彈操控／第一人稱射擊 | — | — | 四種是完全不同的玩法，執行方式不同 | 不併（原提案撤回） | — |
| 撤回：替代效果、傷害轉化 | 效果劫奪／目標替代／死亡替代／傷害轉治療；吸血／反彈／反射攻擊 | — | — | 概念不同，原提案太硬湊 | 不併（原提案撤回）；吸血、反傷的實作仍可跟戰鬥缺口計畫 C3 同批 | 反射攻擊與反彈有何不同 |
| 撤回：能力操作、軌跡 | 封印／複製／奪取；軌跡記錄／回播 | — | — | 封印其實是狀態；複製、奪取沒有設計；軌跡兩項掛的位置不同 | 不併（原提案撤回） | — |
| 本來就不併 | 被動兩項（持續偵測、開關切換）；傷害增幅／固定傷害／暴擊／連續傷害；多段發動／可儲存／不可打斷／快速取消 | — | — | 各自概念不同 | 保持獨立 | 連續傷害與多段發動有何不同 |

全部照建議做：動作刻印 38 → 約 20（29 個舊的併成 11 個，加 9 個新的），修飾刻印 54 → 約 46。粗估。

### 已併入的三個刻印的選單內容

**〔附加異常狀態〕**（8 項；狀態名稱以 `UGasEffectRegistry` 為準）

| 選單項 | 狀態 | 舊編號 | 基礎點 | 縮放 | 係數 | 執行端 | 數值代表 |
|---|---|---|---|---|---|---|---|
| Stun | 暈眩 | `red_stun` | 4 | Hyperbolic | 2 | 有 | 持續時間（現行執行端）；名稱寫機率，待定 |
| Burn | 燒傷 | `red_burn` | 3 | Linear | 1 | 無 | 強度（線性） |
| Bleed | 流血 | `red_bleed` | 3 | Linear | 1 | 無 | 強度（線性） |
| Petrify | 石化 | `red_petrify` | 6 | Hyperbolic | 1.5 | 無 | 機率（雙曲線） |
| Fear | 恐懼 | `red_fear` | 5 | Hyperbolic | 1.5 | 無 | 機率（雙曲線） |
| Paralysis | 麻痺 | `red_paralyze` | 5 | Hyperbolic | 1.5 | 無 | 機率（雙曲線） |
| Frozen | 結凍 | `orange_freeze` | 4 | Hyperbolic | 2 | 有 | 持續時間（現行執行端）；名稱寫機率，待定 |
| InstantDeath | 即死 | `red_instakill` | 8 | Hyperbolic | 0.1 | 無 | 機率（雙曲線，a 很小） |

**〔附加元素〕**（11 項）

| 選單項 | 元素 | 舊編號 | 基礎點 | 係數 |
|---|---|---|---|---|
| metal | 金 | `elem_metal` | 4 | 0.8 |
| wood | 木 | `elem_wood` | 4 | 0.8 |
| water | 水 | `elem_water` | 4 | 0.8 |
| fire | 火 | `elem_fire` | 4 | 0.8 |
| earth | 土 | `elem_earth` | 4 | 0.8 |
| ice | 冰 | `elem_ice` | 5 | 1 |
| wind | 風 | `elem_wind` | 5 | 1 |
| light | 光 | `elem_light` | 6 | 1.2 |
| dark | 暗 | `elem_dark` | 6 | 1.2 |
| thunder | 雷 | `elem_thunder` | 6 | 1.2 |
| poison | 毒 | `elem_poison` | 5 | 1 |

**〔附加法則〕**（14 項）。⚠ 程式有 14 個法則（含 LV100 的世界、混沌），世界觀文件寫「12 大法則（基軸、天道、根源各四）」，兩邊數量對不上，要核對。

| 選單項 | 法則 | 舊編號 | 基礎點 | 係數 | 解鎖等級 |
|---|---|---|---|---|---|
| time | 時間 | `law_time` | 15 | 0.5 | LV 50 |
| space | 空間 | `law_space` | 15 | 0.5 | LV 50 |
| genesis | 造化 | `law_genesis` | 15 | 0.5 | LV 50 |
| causality | 因果 | `law_causality` | 15 | 0.5 | LV 50 |
| cycle | 輪迴 | `law_cycle` | 20 | 0.3 | LV 65 |
| life_death | 生死 | `law_life_death` | 20 | 0.3 | LV 65 |
| soul | 靈魂 | `law_soul` | 20 | 0.3 | LV 65 |
| yin_yang | 陰陽 | `law_yin_yang` | 20 | 0.3 | LV 65 |
| extreme | 極點 | `law_extreme` | 25 | 0.2 | LV 80 |
| infinite | 無量 | `law_infinite` | 25 | 0.2 | LV 80 |
| create | 創造 | `law_create` | 25 | 0.2 | LV 80 |
| dimension | 次元 | `law_dimension` | 25 | 0.2 | LV 80 |
| world | 世界 | `law_world` | 30 | 0.1 | LV 100 |
| chaos | 混沌 | `law_chaos` | 30 | 0.1 | LV 100 |
