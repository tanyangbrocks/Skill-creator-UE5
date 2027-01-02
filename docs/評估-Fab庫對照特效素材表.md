# 評估：Fab 庫對照特效素材表

產生：`scripts/fab_match_vfx.py`（資料：特效素材表 71 列；Fab 庫快照 2027-01-02 14:36，358 筆）。
**只憑包的標題與類型判斷，沒有打開過內容**，所以都是「候選」：是否有顏色／大小參數、風格是否合幻想光效、有無 Cascade 舊格式，要裝進測試專案後才能確認。括號內是該包的 UE 內容包版本（5.9 = 直接支援；5.8 等 = 版本較舊，需試開）。
判斷依據：表的「形態」欄是目前預設；標「自製」的列多半不需要素材包，候選只當參考。


## A 基礎動作

- `slash_light` 輕攻擊（揮砍）（網格材質；自製為主；批次 1）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；EasySlashNoModel（5.9）；Easy Shockwaves VFX（5.9）
- `slash_heavy` 重攻擊（網格材質；自製為主；批次 1）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；EasySlashNoModel（5.9）；Easy Shockwaves VFX（5.9）
- `charge_loop` 蓄力攻擊（蓄力中）（粒子＋貼花；需素材包；批次 2）→ Magic VFX Sampler Vol 1（5.9）；Magic VFX Sample Vol 2（5.9）；Magic VFX Sampler Vol 3（5.9）；Magic Swirl（5.9）；[18] Free Spells Niagara（5.9）
- `charge_release` 蓄力攻擊（釋放）（網格材質；自製為主；批次 1）→ Magic VFX Sampler Vol 1（5.9）；Magic VFX Sample Vol 2（5.9）；Magic VFX Sampler Vol 3（5.9）；Magic Swirl（5.9）；[18] Free Spells Niagara（5.9）
- `roll_afterimage` 翻滾（網格材質＋粒子；需素材包；批次 2）→ Niagara Footstep VFX (Footstep VFX, Footstep Particles)（5.9）；FootPrintsVFX（5.8）；Invisible VFX（5.9）
- `slide_dust` 滑鏟（粒子；需素材包；批次 2）→ Niagara Footstep VFX (Footstep VFX, Footstep Particles)（5.9）；FootPrintsVFX（5.8）；Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）；Free Sci-Fi VTOL Dust & Engine Vapor FX（5.8）
- `backdash` 快速後撤（L）（網格材質；自製為主；批次 2）→ Free Arrow Trail（5.8）；Easy Zoom Blur（5.9）
- `sprint_trail` 疾跑／超速跑（粒子＋緞帶；需素材包；批次 3）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Particles and Wind Control System（5.8）；Wind VFX（5.9）；Stylized Sword Trails VFX（5.9）
- `jump_ring` 起跳／二段跳／大跳（網格材質；自製為主；批次 2）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）
- `land_dust` 落地（粒子＋網格材質；需素材包；批次 2）→ Niagara Footstep VFX (Footstep VFX, Footstep Particles)（5.9）；FootPrintsVFX（5.8）；Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）；Free Sci-Fi VTOL Dust & Engine Vapor FX（5.8）；Easy Shockwaves VFX（5.9）
- `fly_trail` 飛行／疾飛（緞帶；需素材包；批次 2）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Particles and Wind Control System（5.8）；Wind VFX（5.9）；Stylized Sword Trails VFX（5.9）；Spaceship Starter Kit: Ship, Shield & Trails（5.8）
- `guard_shield` 防禦（網格材質；自製為主；批次 2）→ Basic Shield  VFX（5.7）；Stylized Barrier Shader（5.9）；Stylized Domes Shader（5.9）；Stylized Domes and Hologram Shaders（5.9）；Chain Dome（5.8）；Hologram Shader（5.9）
- `parry_spark` 彈反成功（粒子＋後製；需素材包；批次 2）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）；Sparks Embers（5.7）；Shockwave Distortion（5.8）
- `mine_debris` 採掘揮動（粒子；需素材包；批次 2）→ Item Destruction FX（5.8）；Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free（5.8）；Sparks Embers（5.7）；Bubbles VFX（5.9）；Vertex Collapse VFX（5.9）；Fire VDB Pack Loop（5.8）
- `hit_spark` 受擊（粒子；需素材包；批次 1）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）；Sparks Embers（5.7）；Shockwave Distortion（5.8）
- `death_fade` 死亡（粒子；需素材包；批次 3）→ Vertex Collapse VFX（5.9）；Invisible VFX（5.9）；Item Destruction FX（5.8）

## B 戰技形式

- `form_strike` 打擊（網格材質；自製為主；批次 1）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）；Sparks Embers（5.7）；Shockwave Distortion（5.8）
- `form_slash` 斬擊（網格材質；自製為主；批次 1）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；EasySlashNoModel（5.9）；Easy Shockwaves VFX（5.9）
- `form_pierce` 刺擊（網格材質；自製為主；批次 1）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）
- `form_smash` 敲擊（網格材質＋貼花＋粒子；需素材包；批次 1）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）；Sparks Embers（5.7）；Shockwave Distortion（5.8）；Shockwave Distortion（5.8）
- `form_chop` 砍擊（網格材質＋粒子；需素材包；批次 2）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；EasySlashNoModel（5.9）；Easy Shockwaves VFX（5.9）；Item Destruction FX（5.8）
- `form_fan_blast` 扇形衝擊（網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）
- `form_multi_hit` 多重連擊（網格材質；自製為主；批次 2）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；Easy Impact Frames（5.9）
- `form_whirlwind` 迴旋旋風（網格材質；自製為主；批次 1）→ Wind VFX（5.9）；Particles and Wind Control System（5.8）；Light Vortex Shader - Dynamic Light Effects for Stunning Visuals（5.9）
- `form_quick_chain` 快速連擊（網格材質；自製為主；批次 2）→ Stylized Sword Trails VFX（5.9）；Niagara Slash（5.8）；Easy Impact Frames（5.9）
- `form_multi_body` 多重身（網格材質＋粒子；自製為主；批次 2）→ Invisible VFX（5.9）；Vertex Collapse VFX（5.9）
- `form_wave` 能量衝擊波（網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）；Magic VFX Sampler Vol 1（5.9）
- `form_giant_shadow` 巨大能量虛影（網格材質；自製為主；批次 2）→ Invisible VFX（5.9）；Hologram Shader（5.9）
- `form_weak_point` 弱點打擊（粒子；需素材包；批次 2）→ Easy Impact Frames（5.9）；Black Lines Effect (Similar in Death Stranding)（5.8）
- `form_custom_path` 自訂路徑（緞帶；自製為主；批次 2）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Particles and Wind Control System（5.8）；Wind VFX（5.9）；Stylized Sword Trails VFX（5.9）

## C 範圍衝擊

- `impact_self` 身邊擴散（網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）；Magic VFX Sampler Vol 1（5.9）
- `impact_fan` 扇形衝擊（網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）；Magic VFX Sampler Vol 1（5.9）
- `impact_line` 直線衝擊（網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）；Magic VFX Sampler Vol 1（5.9）
- `impact_far` 遠處（貼花＋網格材質；自製為主；批次 1）→ Easy Shockwaves VFX（5.9）；Shockwave Distortion（5.8）；Magic VFX Sampler Vol 1（5.9）

## D 投射物

- `proj_bolt` 能量彈（網格材質＋緞帶；需素材包；批次 1）→ Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）；Simple Lightning FX（5.8）；Zap VFX（5.9）；Free Magic Niagara（5.9）；14 Free Spells (3D VFX) | Light Sampler（5.8）
- `proj_arrow` 能量箭矢（網格材質；自製為主；批次 2）→ Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）
- `proj_hit_burst` 命中爆點（粒子＋網格材質；需素材包；批次 1）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）；Sparks Embers（5.7）；Shockwave Distortion（5.8）
- `proj_pierce` 穿透（網格材質；自製為主；批次 3）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）
- `proj_bounce` 反彈（粒子；需素材包；批次 3）→ Easy Impact Frames（5.9）；NEON WEX - Free Muzzle Flash FX（5.8）；Anime Stars VFX（5.9）
- `proj_tracking` 追蹤（小／長期／絕對）（網格材質；自製為主；批次 2）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）
- `proj_split` 分裂（粒子；需素材包；批次 2）→ Magic VFX Sampler Vol 1（5.9）；Magic VFX Sample Vol 2（5.9）；Magic VFX Sampler Vol 3（5.9）
- `proj_muzzle` 連射／多重射擊／散射／陣型（網格材質；自製為主；批次 2）→ NEON WEX - Free Muzzle Flash FX（5.8）；Stylized Laser Beam VFX – Free（5.8）
- `proj_phase` 相位躍遷（粒子＋網格材質；自製為主；批次 3）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）
- `proj_accel` 加速（緞帶；自製為主；批次 3）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Stylized Laser Beam VFX – Free（5.8）；Free Arrow Trail（5.8）

## E 爆炸與地形

- `boom_small` 小爆炸（粒子＋網格材質；需素材包；批次 1）→ Realistic Starter VFX Pack Vol 2（5.9）；Realistic Fire & Explosion VFX Vol.1 - FREE Starter Pack（5.7）；Cinematic Indoor Explosion（5.8）；VDB Explosion Pack 1（5.6）；Shockwave Distortion（5.8）；Easy Shockwaves VFX（5.9）
- `boom_large` 大爆炸（粒子＋網格材質＋貼花；需素材包；批次 1）→ Realistic Starter VFX Pack Vol 2（5.9）；Realistic Fire & Explosion VFX Vol.1 - FREE Starter Pack（5.7）；Cinematic Indoor Explosion（5.8）；VDB Explosion Pack 1（5.6）；Shockwave Distortion（5.8）；Easy Shockwaves VFX（5.9）
- `boom_huge` 超大爆炸（粒子＋網格材質＋後製；需素材包；批次 2）→ Realistic Starter VFX Pack Vol 2（5.9）；Realistic Fire & Explosion VFX Vol.1 - FREE Starter Pack（5.7）；Cinematic Indoor Explosion（5.8）；VDB Explosion Pack 1（5.6）；Shockwave Distortion（5.8）；Easy Shockwaves VFX（5.9）
- `terrain_chunk_smoke` 地形碎塊飛出／新斷面燒紅（粒子；需素材包；批次 2）→ Item Destruction FX（5.8）；Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free（5.8）；Sparks Embers（5.7）；Bubbles VFX（5.9）；Vertex Collapse VFX（5.9）；Fire VDB Pack Loop（5.8）
- `explosion_guard` 爆炸保護／免疫爆炸（網格材質；自製為主；批次 2）→ Basic Shield  VFX（5.7）；Stylized Barrier Shader（5.9）；Stylized Domes Shader（5.9）；Stylized Domes and Hologram Shaders（5.9）；Chain Dome（5.8）；Hologram Shader（5.9）

## F 元素

- `elem_aura` 元素附著（身上光環）（粒子；需素材包；批次 2）→ Perfect Fire VFX（5.9）；Stylized Fire VFX（5.9）；Free Flame Vfx Pack（5.9）；Wind VFX（5.9）；Bubbles VFX（5.9）；Simple Lightning FX（5.8）；Zap VFX（5.9）；Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）；Simplest Aura Anime shader（5.7）；Free Niagara Pack（5.9）；FX Variety Pack（5.9）
- `elem_hit` 元素命中（粒子；需素材包；批次 2）→ Perfect Fire VFX（5.9）；Stylized Fire VFX（5.9）；Free Flame Vfx Pack（5.9）；Wind VFX（5.9）；Bubbles VFX（5.9）；Simple Lightning FX（5.8）；Zap VFX（5.9）；Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）；Simplest Aura Anime shader（5.7）；Free Niagara Pack（5.9）；FX Variety Pack（5.9）
- `elem_reaction` 元素反應（粒子＋網格材質；需素材包；批次 3）→ Perfect Fire VFX（5.9）；Stylized Fire VFX（5.9）；Free Flame Vfx Pack（5.9）；Wind VFX（5.9）；Bubbles VFX（5.9）；Simple Lightning FX（5.8）；Zap VFX（5.9）；Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）；Simplest Aura Anime shader（5.7）；Free Niagara Pack（5.9）；FX Variety Pack（5.9）

## G 增益狀態

- `buff_deflect_shield` 偏折護盾（網格材質；自製為主；批次 2）→ Basic Shield  VFX（5.7）；Stylized Barrier Shader（5.9）；Stylized Domes Shader（5.9）；Stylized Domes and Hologram Shaders（5.9）；Chain Dome（5.8）；Hologram Shader（5.9）
- `buff_superarmor` 霸體／無敵（網格材質；自製為主；批次 2）→ Basic Shield  VFX（5.7）；Stylized Barrier Shader（5.9）；Stylized Domes Shader（5.9）；Simplest Aura Anime shader（5.7）
- `buff_stealth` 隱匿（後製／材質；自製為主；批次 3）→ Invisible VFX（5.9）
- `buff_haste_fly_focus` 加速時流／飛翔／專注（網格材質＋粒子；需素材包；批次 3）→ Free Arrow Trail（5.8）；Spline Particle（5.8）；Free Spline VFX（5.8）；Particles and Wind Control System（5.8）；Simplest Aura Anime shader（5.7）
- `buff_absorb_thorns` 吸收／反傷／臨時強化／免疫傷害（粒子＋網格材質；需素材包；批次 3）→ Basic Shield  VFX（5.7）；Stylized Barrier Shader（5.9）；Simplest Aura Anime shader（5.7）；FX Variety Pack（5.9）
- `status_abnormal` 異常狀態（燃燒、中毒、凍結、暈眩、恐懼、石化、麻痺、流血…）（粒子＋網格材質；需素材包；批次 2）→ CPU based Blood VFX（5.8）；Free Blood VFX（5.9）；Tentacles VFX（5.9）；Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free（5.8）；Perfect Fire VFX（5.9）；Bubbles VFX（5.9）；Invisible VFX（5.9）

## H 領域容器

- `domain` 領域（網格材質＋貼花；自製為主；批次 2）→ MagicCircle VFX（5.8）；Niagara Mayan Glyphs — Free 12-Glyph Sampler（5.8）；Eroding Circle Niagara System（5.8）；Map Track Markers VFX（5.8）；Stylized Domes Shader（5.9）；Stylized Domes and Hologram Shaders（5.9）
- `summon` 召喚（貼花＋網格材質＋粒子；需素材包；批次 2）→ PortalFX - 10 Magic Portals VFX（5.9）；Stylized Portals VFX（5.6）；Portal Travel（5.0）；MagicCircle VFX（5.8）；Niagara Mayan Glyphs — Free 12-Glyph Sampler（5.8）；Eroding Circle Niagara System（5.8）；Map Track Markers VFX（5.8）
- `teleport` 傳送陣／傳送（貼花＋網格材質；自製為主；批次 3）→ PortalFX - 10 Magic Portals VFX（5.9）；Stylized Portals VFX（5.6）；Portal Travel（5.0）
- `mark` 標記（網格材質；自製為主；批次 3）→ MagicCircle VFX（5.8）；Niagara Mayan Glyphs — Free 12-Glyph Sampler（5.8）；Eroding Circle Niagara System（5.8）；Map Track Markers VFX（5.8）
- `cast_windup` 技能施放前搖（吟唱）（粒子＋貼花；需素材包；批次 2）→ Magic VFX Sampler Vol 1（5.9）；Magic VFX Sample Vol 2（5.9）；Magic VFX Sampler Vol 3（5.9）；Magic Swirl（5.9）；[18] Free Spells Niagara（5.9）；MagicCircle VFX（5.8）；Niagara Mayan Glyphs — Free 12-Glyph Sampler（5.8）

## I 情緒系統

- `emo_berserk` 失控：狂暴（粒子＋後製；需素材包；批次 3）→ Stylized PostProcess FX Pack – Vol. 1（5.6）；Common Post-Processing Box Effects Materials For UE5（5.8）；Easy Zoom Blur（5.9）；Black Lines Effect (Similar in Death Stranding)（5.8）；Simple Post Process Lite（5.8）；Linear Wipe VFX（5.9）；Distortion VFX（5.9）；2T Glitch Zone: Broken Space Post Process（5.8）
- `emo_break_other` 失控：崩潰／麻木／驚慌（後製＋粒子；需素材包；批次 3）→ Stylized PostProcess FX Pack – Vol. 1（5.6）；Common Post-Processing Box Effects Materials For UE5（5.8）；Easy Zoom Blur（5.9）；Black Lines Effect (Similar in Death Stranding)（5.8）；Simple Post Process Lite（5.8）；Linear Wipe VFX（5.9）；Distortion VFX（5.9）；2T Glitch Zone: Broken Space Post Process（5.8）
- `emo_chaos_warning` 心緒大亂預警（後製；自製為主；批次 3）→ Stylized PostProcess FX Pack – Vol. 1（5.6）；Common Post-Processing Box Effects Materials For UE5（5.8）；Easy Zoom Blur（5.9）；Black Lines Effect (Similar in Death Stranding)（5.8）；Simple Post Process Lite（5.8）；Linear Wipe VFX（5.9）；Distortion VFX（5.9）；2T Glitch Zone: Broken Space Post Process（5.8）

## J 世界事件

- `level_up` 升級（粒子＋網格材質；需素材包；批次 3）→ Loot Drops VFX – Niagara Rarity Effects（5.8）；Immortal Loot Drop VFX (Free Asset)（5.7）；Niagara loot effects（5.8）；Gift Box VFX - Stylized Niagara Effect（5.9）；Fantasy Flower VFX — Free Sampler（5.8）；Anime Stars VFX（5.9）；Money VFX（5.9）；Free Baptist Matrix（5.8）
- `skill_learned` 存下新技能／學會技能（粒子；需素材包；批次 3）→ Loot Drops VFX – Niagara Rarity Effects（5.8）；Immortal Loot Drop VFX (Free Asset)（5.7）；Niagara loot effects（5.8）；Gift Box VFX - Stylized Niagara Effect（5.9）；Fantasy Flower VFX — Free Sampler（5.8）；Anime Stars VFX（5.9）；Money VFX（5.9）；Free Baptist Matrix（5.8）
- `quest_done` 完成任務（粒子；需素材包；批次 3）→ Loot Drops VFX – Niagara Rarity Effects（5.8）；Immortal Loot Drop VFX (Free Asset)（5.7）；Niagara loot effects（5.8）；Gift Box VFX - Stylized Niagara Effect（5.9）；Fantasy Flower VFX — Free Sampler（5.8）；Anime Stars VFX（5.9）；Money VFX（5.9）；Free Baptist Matrix（5.8）
- `sleep_wake` 睡覺／醒來（粒子＋後製；自製為主；批次 3）→ Easy Zoom Blur（5.9）；Lightshaft Genie（5.7）；Stylized PostProcess FX Pack – Vol. 1（5.6）
- `world_particles` 水花／火焰蔓延／煙／方塊破壞碎屑（粒子；需素材包；批次 2）→ Item Destruction FX（5.8）；Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free（5.8）；Sparks Embers（5.7）；Bubbles VFX（5.9）；Vertex Collapse VFX（5.9）；Fire VDB Pack Loop（5.8）；Fire VDB Pack Loop（5.8）

## 被用到的包（反查）

- Shockwave Distortion（5.8）：16 列（jump_ring, parry_spark, hit_spark, form_strike, form_smash, form_smash, form_fan_blast, form_wave…）
- Easy Shockwaves VFX（5.9）：15 列（slash_light, slash_heavy, jump_ring, land_dust, form_slash, form_chop, form_fan_blast, form_wave…）
- Free Arrow Trail（5.8）：15 列（backdash, sprint_trail, fly_trail, form_custom_path, proj_bolt, proj_arrow, proj_pierce, proj_pierce…）
- Stylized Sword Trails VFX（5.9）：10 列（slash_light, slash_heavy, sprint_trail, fly_trail, form_slash, form_pierce, form_chop, form_multi_hit…）
- Magic VFX Sampler Vol 1（5.9）：9 列（charge_loop, charge_release, form_wave, impact_self, impact_fan, impact_line, impact_far, proj_split…）
- Easy Impact Frames（5.9）：9 列（parry_spark, hit_spark, form_strike, form_smash, form_multi_hit, form_quick_chain, form_weak_point, proj_hit_burst…）
- Anime Stars VFX（5.9）：9 列（parry_spark, hit_spark, form_strike, form_smash, proj_hit_burst, proj_bounce, level_up, skill_learned…）
- Spline Particle（5.8）：8 列（sprint_trail, fly_trail, form_custom_path, proj_pierce, proj_tracking, proj_phase, proj_accel, buff_haste_fly_focus）
- Free Spline VFX（5.8）：8 列（sprint_trail, fly_trail, form_custom_path, proj_pierce, proj_tracking, proj_phase, proj_accel, buff_haste_fly_focus）
- Sparks Embers（5.7）：8 列（parry_spark, mine_debris, hit_spark, form_strike, form_smash, proj_hit_burst, terrain_chunk_smoke, world_particles）
- Niagara Slash（5.8）：7 列（slash_light, slash_heavy, form_slash, form_pierce, form_chop, form_multi_hit, form_quick_chain）
- Wind VFX（5.9）：7 列（sprint_trail, fly_trail, form_whirlwind, form_custom_path, elem_aura, elem_hit, elem_reaction）
- NEON WEX - Free Muzzle Flash FX（5.8）：7 列（parry_spark, hit_spark, form_strike, form_smash, proj_hit_burst, proj_bounce, proj_muzzle）
- Bubbles VFX（5.9）：7 列（mine_debris, terrain_chunk_smoke, elem_aura, elem_hit, elem_reaction, status_abnormal, world_particles）
- Stylized Laser Beam VFX – Free（5.8）：7 列（proj_bolt, proj_arrow, proj_pierce, proj_tracking, proj_muzzle, proj_phase, proj_accel）
- Invisible VFX（5.9）：6 列（roll_afterimage, death_fade, form_multi_body, form_giant_shadow, buff_stealth, status_abnormal）
- Simplest Aura Anime shader（5.7）：6 列（elem_aura, elem_hit, elem_reaction, buff_superarmor, buff_haste_fly_focus, buff_absorb_thorns）
- Sandstorm FX | Storms, Tornadoes & Sand Effects（5.9）：5 列（slide_dust, land_dust, elem_aura, elem_hit, elem_reaction）
- Easy Zoom Blur（5.9）：5 列（backdash, emo_berserk, emo_break_other, emo_chaos_warning, sleep_wake）
- Particles and Wind Control System（5.8）：5 列（sprint_trail, fly_trail, form_whirlwind, form_custom_path, buff_haste_fly_focus）
- Basic Shield  VFX（5.7）：5 列（guard_shield, explosion_guard, buff_deflect_shield, buff_superarmor, buff_absorb_thorns）
- Stylized Barrier Shader（5.9）：5 列（guard_shield, explosion_guard, buff_deflect_shield, buff_superarmor, buff_absorb_thorns）
- Stylized Domes Shader（5.9）：5 列（guard_shield, explosion_guard, buff_deflect_shield, buff_superarmor, domain）
- Item Destruction FX（5.8）：5 列（mine_debris, death_fade, form_chop, terrain_chunk_smoke, world_particles）
- Vertex Collapse VFX（5.9）：5 列（mine_debris, death_fade, form_multi_body, terrain_chunk_smoke, world_particles）
- EasySlashNoModel（5.9）：4 列（slash_light, slash_heavy, form_slash, form_chop）
- Magic VFX Sample Vol 2（5.9）：4 列（charge_loop, charge_release, proj_split, cast_windup）
- Magic VFX Sampler Vol 3（5.9）：4 列（charge_loop, charge_release, proj_split, cast_windup）
- Stylized Domes and Hologram Shaders（5.9）：4 列（guard_shield, explosion_guard, buff_deflect_shield, domain）
- Hologram Shader（5.9）：4 列（guard_shield, form_giant_shadow, explosion_guard, buff_deflect_shield）
- Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free（5.8）：4 列（mine_debris, terrain_chunk_smoke, status_abnormal, world_particles）
- Fire VDB Pack Loop（5.8）：4 列（mine_debris, terrain_chunk_smoke, world_particles, world_particles）
- Black Lines Effect (Similar in Death Stranding)（5.8）：4 列（form_weak_point, emo_berserk, emo_break_other, emo_chaos_warning）
- Simple Lightning FX（5.8）：4 列（proj_bolt, elem_aura, elem_hit, elem_reaction）
- Zap VFX（5.9）：4 列（proj_bolt, elem_aura, elem_hit, elem_reaction）
- Perfect Fire VFX（5.9）：4 列（elem_aura, elem_hit, elem_reaction, status_abnormal）
- FX Variety Pack（5.9）：4 列（elem_aura, elem_hit, elem_reaction, buff_absorb_thorns）
- MagicCircle VFX（5.8）：4 列（domain, summon, mark, cast_windup）
- Niagara Mayan Glyphs — Free 12-Glyph Sampler（5.8）：4 列（domain, summon, mark, cast_windup）
- Stylized PostProcess FX Pack – Vol. 1（5.6）：4 列（emo_berserk, emo_break_other, emo_chaos_warning, sleep_wake）
- Magic Swirl（5.9）：3 列（charge_loop, charge_release, cast_windup）
- [18] Free Spells Niagara（5.9）：3 列（charge_loop, charge_release, cast_windup）
- Niagara Footstep VFX (Footstep VFX, Footstep Particles)（5.9）：3 列（roll_afterimage, slide_dust, land_dust）
- FootPrintsVFX（5.8）：3 列（roll_afterimage, slide_dust, land_dust）
- Chain Dome（5.8）：3 列（guard_shield, explosion_guard, buff_deflect_shield）
- Realistic Starter VFX Pack Vol 2（5.9）：3 列（boom_small, boom_large, boom_huge）
- Realistic Fire & Explosion VFX Vol.1 - FREE Starter Pack（5.7）：3 列（boom_small, boom_large, boom_huge）
- Cinematic Indoor Explosion（5.8）：3 列（boom_small, boom_large, boom_huge）
- VDB Explosion Pack 1（5.6）：3 列（boom_small, boom_large, boom_huge）
- Stylized Fire VFX（5.9）：3 列（elem_aura, elem_hit, elem_reaction）
- Free Flame Vfx Pack（5.9）：3 列（elem_aura, elem_hit, elem_reaction）
- Free Niagara Pack（5.9）：3 列（elem_aura, elem_hit, elem_reaction）
- Eroding Circle Niagara System（5.8）：3 列（domain, summon, mark）
- Map Track Markers VFX（5.8）：3 列（domain, summon, mark）
- Common Post-Processing Box Effects Materials For UE5（5.8）：3 列（emo_berserk, emo_break_other, emo_chaos_warning）
- Simple Post Process Lite（5.8）：3 列（emo_berserk, emo_break_other, emo_chaos_warning）
- Linear Wipe VFX（5.9）：3 列（emo_berserk, emo_break_other, emo_chaos_warning）
- Distortion VFX（5.9）：3 列（emo_berserk, emo_break_other, emo_chaos_warning）
- 2T Glitch Zone: Broken Space Post Process（5.8）：3 列（emo_berserk, emo_break_other, emo_chaos_warning）
- Loot Drops VFX – Niagara Rarity Effects（5.8）：3 列（level_up, skill_learned, quest_done）
- Immortal Loot Drop VFX (Free Asset)（5.7）：3 列（level_up, skill_learned, quest_done）
- Niagara loot effects（5.8）：3 列（level_up, skill_learned, quest_done）
- Gift Box VFX - Stylized Niagara Effect（5.9）：3 列（level_up, skill_learned, quest_done）
- Fantasy Flower VFX — Free Sampler（5.8）：3 列（level_up, skill_learned, quest_done）
- Money VFX（5.9）：3 列（level_up, skill_learned, quest_done）
- Free Baptist Matrix（5.8）：3 列（level_up, skill_learned, quest_done）
- Free Sci-Fi VTOL Dust & Engine Vapor FX（5.8）：2 列（slide_dust, land_dust）
- PortalFX - 10 Magic Portals VFX（5.9）：2 列（summon, teleport）
- Stylized Portals VFX（5.6）：2 列（summon, teleport）
- Portal Travel（5.0）：2 列（summon, teleport）
- Spaceship Starter Kit: Ship, Shield & Trails（5.8）：1 列（fly_trail）
- Light Vortex Shader - Dynamic Light Effects for Stunning Visuals（5.9）：1 列（form_whirlwind）
- Free Magic Niagara（5.9）：1 列（proj_bolt）
- 14 Free Spells (3D VFX) | Light Sampler（5.8）：1 列（proj_bolt）
- CPU based Blood VFX（5.8）：1 列（status_abnormal）
- Free Blood VFX（5.9）：1 列（status_abnormal）
- Tentacles VFX（5.9）：1 列（status_abnormal）
- Lightshaft Genie（5.7）：1 列（sleep_wake）
