# -*- coding: utf-8 -*-
"""
把「特效素材表」（docs/設定-特效素材表.json）的每一列，對照使用者 Fab 庫（Saved/fab-library-all.json，
由 scripts/fab_library.py dump 產生）裡的特效包，輸出 docs/評估-Fab庫對照特效素材表.md。
對照規則（哪個 Id 看哪幾個包）寫在本檔 RULES，依「包名稱」比對；只憑標題判斷，沒開過內容，所以報告標「候選」。
  python -I scripts/fab_match_vfx.py
"""
import json, sys, re, os
for _s in (sys.stdout, sys.stderr):
    try: _s.reconfigure(encoding="utf-8")
    except Exception: pass

ROWS = json.load(open("docs/設定-特效素材表.json", encoding="utf-8"))
LIB = json.load(open("Saved/fab-library-all.json", encoding="utf-8"))
ITEMS = {i["title"]: i for i in LIB["items"]}

FIRE = ["Perfect Fire VFX", "Stylized Fire VFX", "Free Flame Vfx Pack", "RPG - Cinematic Flame Attack VFX [FREE]", "Fire Effect VFX", "Stylish Fire VFX (Free asset)", "Free Torch Fire"]
MAGIC = ["Magic VFX Sampler Vol 1", "Magic VFX Sample Vol 2", "Magic VFX Sampler Vol 3", "Magic Swirl", "[18] Free Spells Niagara", "Free Magic Niagara", "Toon Ability VFX - Stylized Spell VFX Pack", "14 Free Spells (3D VFX) | Light Sampler"]
SLASH = ["Stylized Sword Trails VFX", "Niagara Slash", "EasySlashNoModel", "Easy Shockwaves VFX"]
IMPACT = ["Easy Impact Frames", "NEON WEX - Free Muzzle Flash FX", "Anime Stars VFX", "Sparks Embers", "Shockwave Distortion"]
BOOM = ["Realistic Starter VFX Pack Vol 2", "Realistic Fire & Explosion VFX Vol.1 - FREE Starter Pack", "Cinematic Indoor Explosion", "VDB Explosion Pack 1", "Shockwave Distortion", "Easy Shockwaves VFX"]
DUST = ["Niagara Footstep VFX (Footstep VFX, Footstep Particles)", "FootPrintsVFX", "Sandstorm FX | Storms, Tornadoes & Sand Effects", "Free Sci-Fi VTOL Dust & Engine Vapor FX"]
TRAIL = ["Free Arrow Trail", "Spline Particle", "Free Spline VFX", "Particles and Wind Control System", "Wind VFX", "Stylized Sword Trails VFX"]
SHIELD = ["Basic Shield  VFX", "Stylized Barrier Shader", "Stylized Domes Shader", "Stylized Domes and Hologram Shaders", "Chain Dome", "Hologram Shader"]
PORTAL = ["PortalFX - 10 Magic Portals VFX", "Stylized Portals VFX", "Portal Travel", "MagicCircle VFX", "Niagara Mayan Glyphs — Free 12-Glyph Sampler", "Eroding Circle Niagara System", "Map Track Markers VFX"]
POST = ["Stylized PostProcess FX Pack – Vol. 1", "Common Post-Processing Box Effects Materials For UE5", "Easy Zoom Blur", "Black Lines Effect (Similar in Death Stranding)", "Simple Post Process Lite", "Linear Wipe VFX", "Distortion VFX", "2T Glitch Zone: Broken Space Post Process"]
CELEB = ["Loot Drops VFX – Niagara Rarity Effects", "Immortal Loot Drop VFX (Free Asset)", "Niagara loot effects", "Gift Box VFX - Stylized Niagara Effect", "Fantasy Flower VFX — Free Sampler", "Anime Stars VFX", "Money VFX", "Free Baptist Matrix"]
BOLT = ["Stylized Laser Beam VFX – Free", "Free Arrow Trail", "Simple Lightning FX", "Zap VFX", "Free Magic Niagara", "14 Free Spells (3D VFX) | Light Sampler"]
ELEM = FIRE[:3] + ["Wind VFX", "Bubbles VFX", "Simple Lightning FX", "Zap VFX", "Sandstorm FX | Storms, Tornadoes & Sand Effects", "Simplest Aura Anime shader", "Free Niagara Pack", "FX Variety Pack"]
STATUS = ["CPU based Blood VFX", "Free Blood VFX", "Tentacles VFX", "Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free", "Perfect Fire VFX", "Bubbles VFX", "Invisible VFX"]
DEBRIS = ["Item Destruction FX", "Stylized Smoke VFX - Fully Customizable & Easy to Tweak | Free", "Sparks Embers", "Bubbles VFX", "Vertex Collapse VFX", "Fire VDB Pack Loop"]

RULES = {
 "slash_": SLASH, "form_slash": SLASH, "form_chop": SLASH + DEBRIS[:1], "form_strike": IMPACT, "form_smash": IMPACT + BOOM[4:5], "form_pierce": SLASH[:2],
 "form_weak_point": ["Easy Impact Frames", "Black Lines Effect (Similar in Death Stranding)"], "form_wave": ["Easy Shockwaves VFX", "Shockwave Distortion"] + MAGIC[:1],
 "form_fan_blast": ["Easy Shockwaves VFX", "Shockwave Distortion"], "form_whirlwind": ["Wind VFX", "Particles and Wind Control System", "Light Vortex Shader - Dynamic Light Effects for Stunning Visuals"],
 "form_multi_body": ["Invisible VFX", "Vertex Collapse VFX"], "form_giant_shadow": ["Invisible VFX", "Hologram Shader"], "form_custom_path": TRAIL,
 "form_": SLASH[:2] + IMPACT[:1], "charge_": MAGIC[:5], "roll_": DUST[:2] + ["Invisible VFX"], "slide_dust": DUST, "land_dust": DUST + ["Easy Shockwaves VFX"],
 "sprint_trail": TRAIL, "fly_trail": TRAIL + ["Spaceship Starter Kit: Ship, Shield & Trails"], "backdash": TRAIL[:1] + ["Easy Zoom Blur"], "jump_ring": ["Easy Shockwaves VFX", "Shockwave Distortion"],
 "guard_shield": SHIELD, "parry_spark": IMPACT, "mine_debris": DEBRIS, "hit_spark": IMPACT, "death_fade": ["Vertex Collapse VFX", "Invisible VFX", "Item Destruction FX"],
 "impact_": ["Easy Shockwaves VFX", "Shockwave Distortion"] + MAGIC[:1], "proj_bolt": BOLT, "proj_arrow": BOLT[:2], "proj_hit_burst": IMPACT, "proj_bounce": IMPACT[:3], "proj_split": MAGIC[:3], "proj_muzzle": IMPACT[1:2] + BOLT[:1],
 "proj_": TRAIL[:3] + BOLT[:2], "boom_": BOOM, "terrain_chunk_smoke": DEBRIS, "explosion_guard": SHIELD,
 "elem_": ELEM, "buff_deflect_shield": SHIELD, "buff_superarmor": SHIELD[:3] + ["Simplest Aura Anime shader"], "buff_stealth": ["Invisible VFX"], "buff_haste_fly_focus": TRAIL[:4] + ["Simplest Aura Anime shader"],
 "buff_absorb_thorns": SHIELD[:2] + ["Simplest Aura Anime shader", "FX Variety Pack"], "status_abnormal": STATUS, "domain": PORTAL[3:] + SHIELD[2:4], "summon": PORTAL, "teleport": PORTAL[:3], "mark": PORTAL[3:7],
 "cast_windup": MAGIC[:5] + PORTAL[3:5], "emo_": POST, "level_up": CELEB, "skill_learned": CELEB, "quest_done": CELEB, "sleep_wake": ["Easy Zoom Blur", "Lightshaft Genie"] + POST[:1], "world_particles": DEBRIS + ["Fire VDB Pack Loop"],
}

def cands(rid):
    best = ""
    for k in RULES:
        if rid.startswith(k) and len(k) > len(best): best = k
    return RULES.get(best, [])

def tag(t):
    i = ITEMS.get(t)
    if not i: return f"{t}（⚠庫裡找不到）"
    opt = [o for o in i.get("installOptions", []) if o["assetFormat"] == "unreal-engine"]
    if not opt: return f"{t}（不可裝）"
    return f"{t}（{opt[0].get('engineVersion','').replace('UE_','')}）"

out = ["# 評估：Fab 庫對照特效素材表", "",
 f"產生：`scripts/fab_match_vfx.py`（資料：特效素材表 {len(ROWS)} 列；Fab 庫快照 {LIB['fetched']}，{LIB['count']} 筆）。",
 "**只憑包的標題與類型判斷，沒有打開過內容**，所以都是「候選」：是否有顏色／大小參數、風格是否合幻想光效、有無 Cascade 舊格式，要裝進測試專案後才能確認。括號內是該包的 UE 內容包版本（5.9 = 直接支援；5.8 等 = 版本較舊，需試開）。",
 "判斷依據：表的「形態」欄是目前預設；標「自製」的列多半不需要素材包，候選只當參考。", ""]
used = {}
grp = None
for r in ROWS:
    if r["群組"] != grp:
        grp = r["群組"]; out += ["", f"## {grp}", ""]
    c = cands(r["Id"])
    for t in c: used.setdefault(t, []).append(r["Id"])
    need = "需素材包" if "素材包" in r["製作"] or "手做" in r["製作"] else "自製為主"
    out.append(f"- `{r['Id']}` {r['情境']}（{r['形態']}；{need}；批次 {r['批次']}）→ " + ("；".join(tag(t) for t in c) if c else "庫裡沒有明顯對應，走自製"))
out += ["", "## 被用到的包（反查）", ""]
for t, ids in sorted(used.items(), key=lambda x: -len(x[1])):
    out.append(f"- {tag(t)}：{len(ids)} 列（{', '.join(ids[:8])}{'…' if len(ids)>8 else ''}）")
miss = [t for t in used if t not in ITEMS]
if miss: out += ["", "⚠ 規則裡有名稱庫裡找不到（請修 RULES）：" + "；".join(miss)]
open("docs/評估-Fab庫對照特效素材表.md", "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
print("完成；被引用的包", len(used), "個；庫找不到", len(miss))
for t in miss: print(" 找不到:", t)

# 候選清單（反查彙整）：每個被引用的包一行，給使用者逐項決定要不要下載
lst = ["# Fab 候選特效清單（2027-01-02，未下載）", "", "由 `scripts/fab_match_vfx.py` 產生。只列被特效素材表對照到的包；「引用列數」越多越通用。版本＝Fab 標示的 UE 內容包版本。**下載前要使用者逐項同意。**", ""]
def ver(i):
    o = [x for x in i.get("installOptions", []) if x["assetFormat"] == "unreal-engine"]
    return o[0].get("engineVersion", "").replace("UE_", "") if o else ""
rows = []
for t, ids in used.items():
    i = ITEMS[t]
    rows.append((ver(i) != "5.9", -len(ids), t, i, ids))
rows.sort(key=lambda x: (x[0], x[1], x[2]))
sect = None
for old, n, t, i, ids in rows:
    s = "UE 5.9 內容包" if not old else "版本較舊或不可裝"
    if s != sect: sect = s; lst += ["", f"## {s}", ""]
    v = ver(i)
    lst.append(f"- {t}｜{i['seller']}｜{'/'.join(i.get('licenses', []))}｜" + (f"內容包 {v}" if v else "不可裝：" + i.get("notInstallableReason", "")[:50]) + f"｜引用 {len(ids)} 列｜{i.get('fabUrl','')}")
open("docs/評估-Fab候選特效清單.md", "w", encoding="utf-8", newline="\n").write("\n".join(lst) + "\n")
