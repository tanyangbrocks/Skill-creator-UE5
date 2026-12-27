"""
build_asset_table_data.py — 從 repo 的原始碼、腳本與檔案，重算「素材記錄表」的逐項資料，寫回 docs/素材記錄/index.html。
雲端與電腦端都能跑（純 Python 標準庫，不需要 UE5）：
    python scripts/build_asset_table_data.py
會改寫 index.html 裡 `// <<AUTO:xxx>>` 到 `// <<END>>` 之間的區塊（物品、異常狀態、地形材質、面板素材）。
來源與判斷規則：
  物品清單      Source/SkillCreatorCore/Public/ItemId.h（EItemId）
  物品模型      generate_models.py 的 ITEMS（有→AI 建置）；WeaponWoodSword 有外部資產（import_assets.py 的 SM_DemonSword）；其餘→佔位（引擎基本形狀）
  物品圖示      asset/icons/ICO_*.png 存在，且 generate_icons.py 的 generate_all 有產生它→AI 建置；存在但腳本沒產生→來源不明；不存在→缺
  異常狀態      Source/SkillCreatorRuntime/Public/AbnormalStatusEffects.h 的 AbnormalStatusId；圖示規則同上（STA_*）
  地形材質      Source/SkillCreatorCore/Public/MaterialType.h 的 EMaterialType；對照 Content/VoxelMaterials/M_Tile_*.uasset（repo 內的檔）與
                generate_physical_materials.py 的 PM_*（名稱以「完整名稱，或去掉第一段後綴」推測配對，標「推測配對」）
  面板素材      asset/skill-editor-icons/manifest.json、scripts/ui-bases.json、scripts/make_ui_*.py
⚠️ 「repo 內的檔」只代表 repo 提交了什麼；實際 Content 有什麼要靠 scripts/scan_game_assets.py 的結果（電腦端核對）。
"""
import json, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
def rd(p): return open(os.path.join(ROOT, p), encoding="utf-8").read()

# ── 物品 ──
t = rd("Source/SkillCreatorCore/Public/ItemId.h")
body = t[t.index("enum class EItemId"):]; body = body[:body.index("};")]
items = [n for n in re.findall(r"^\s*([A-Z][A-Za-z0-9_]*)\s*(?:=|,|//)", body, re.M) if n != "None"]

gm = rd("generate_models.py")
gm_items = dict(re.findall(r"'([A-Za-z0-9]+)':\s*(gen_\w+)", gm[gm.index("ITEMS = {"):]))
ext_models = {"WeaponWoodSword": "SM_DemonSword（import_assets.py；Sword_A；來源與授權待確認）"}

gp = rd("generate_placeholders.py")
prefix = re.findall(r"\('(\w+)',\s*'(\w+)'\)", gp[gp.index("PREFIX = ["):gp.index("DEFAULT_SHAPE")])
override = dict(re.findall(r"'(\w+)':\s*'(\w+)'", gp[gp.index("SHAPE_OVERRIDE"):gp.index("SHAPE_SOURCE")]))
def shape_of(n):
    if n in override: return override[n]
    for p, s in prefix:
        if n.startswith(p): return s
    return "Cube"
SHAPE_ZH = {"Cube": "方塊", "Cylinder": "圓柱", "Sphere": "球", "Cone": "圓錐"}

gi = rd("generate_icons.py")
ico_gen = set(re.findall(r"icon_\w+\s*\(\s*'(\w+)'", gi[gi.index("def generate_all"):]))
ico_files = {f[4:-4] for f in os.listdir(os.path.join(ROOT, "asset/icons")) if f.startswith("ICO_") and f.endswith(".png")}
sta_files = {f[4:-4] for f in os.listdir(os.path.join(ROOT, "asset/icons")) if f.startswith("STA_") and f.endswith(".png")}
sta_gen = set(re.findall(r"STA_(\w+)", gi))

def category(n):
    for p, z in [("Block", "方塊"), ("Tool", "工具"), ("Weapon", "武器"), ("Equip", "裝備"), ("Ore", "礦石"), ("Fragment", "碎片"),
                 ("Material", "素材"), ("Placeable", "可放置物"), ("Consumable", "消耗品"), ("Ingot", "錠"), ("Oak", "橡木"), ("Fallen", "落葉"), ("Weed", "雜草")]:
        if n.startswith(p): return z
    return "其他"

ITEMS = []
for n in items:
    if n in ext_models:      mo, md = "EXT", ext_models[n]
    elif n in gm_items:      mo, md = "AI", "Blender 腳本 " + gm_items[n]
    else:                    mo, md = "NONE", "引擎基本形狀（" + SHAPE_ZH.get(shape_of(n), shape_of(n)) + "）"
    if n in ico_files and n in ico_gen:   io, idt = "AI", "generate_icons.py（已有檔）"
    elif n in ico_files:                  io, idt = "UNK", "有檔但 generate_icons.py 沒產生它（可能手繪或外部）"
    else:                                 io, idt = "NONE", "缺圖示"
    ITEMS.append([n, category(n), mo, md, io, idt])

# ── 異常狀態 ──
a = rd("Source/SkillCreatorRuntime/Public/AbnormalStatusEffects.h")
sec = a[a.index("namespace AbnormalStatusId"):]
statuses = re.findall(r"static const FName (\w+)\s*=\s*TEXT\(", sec[:12000])
STATUS = []
for s in statuses:
    if s in sta_files and s in sta_gen: STATUS.append([s, "AI", "generate_icons.py（已有檔）"])
    elif s in sta_files:                STATUS.append([s, "UNK", "有檔但腳本沒產生它"])
    else:                               STATUS.append([s, "NONE", "缺圖示"])

# ── 地形材質 ──
mt = rd("Source/SkillCreatorCore/Public/MaterialType.h")
mb = mt[mt.index("enum class EMaterialType"):]; mb = mb[:mb.index("};")]
mats = [n for n in re.findall(r"^\s*([A-Z][A-Za-z0-9_]*)\s*(?:=\s*\d+\s*)?(?:,|//|$)", mb, re.M) if n != "Count"]
vm_dir = os.path.join(ROOT, "Content/VoxelMaterials")
tile = {f[len("M_Tile_"):-len(".uasset")] for f in os.listdir(vm_dir) if f.startswith("M_Tile_") and f.endswith(".uasset")} if os.path.isdir(vm_dir) else set()
pm = set(re.findall(r'^\s*"PM_(\w+)"', rd("generate_physical_materials.py"), re.M))
def match(n, pool):
    if n in pool: return n, "精確"
    first = n.split("_")[0]
    if first in pool: return first, "推測配對"
    return None, ""
TERRAIN = []
for n in mats:
    if n == "Air": TERRAIN.append([n, "GEN", "空氣，不需要材質", "—", ""]); continue
    t_hit, t_how = match(n, tile)
    p_hit, p_how = match(n, pm)
    if t_hit: tm = "repo 內有 M_Tile_%s.uasset（%s）" % (t_hit, t_how)
    else:     tm = "repo 內沒有對應 M_Tile 檔（可能在電腦端 Content，或由 generate_tile_materials.py 補建）"
    pmx = ("PM_%s（%s）" % (p_hit, p_how)) if p_hit else "腳本沒有對應 PM"
    TERRAIN.append([n, "AI", tm, pmx, ""])

# ── 面板素材 ──
mf = json.load(open(os.path.join(ROOT, "asset/skill-editor-icons/manifest.json"), encoding="utf-8"))
groups = {}
for k in mf: groups.setdefault(k.split(":")[0].split("_")[0], []).append(k)
GROUP_ZH = {"act": "行動（技能因子）", "mod": "修飾刻印", "calc": "運算", "mana": "MP 類型", "flow": "流程", "attr": "屬性", "emb": "嵌入", "cmp": "比較",
            "ui": "介面按鈕", "op": "運算符", "rp": "重複", "sub": "子項", "tr": "觸發", "br": "分支", "comp": "組合", "form": "施放形態", "st": "狀態",
            "arms": "武器類別", "count": "次數", "dest": "目標", "plus": "加", "radius": "半徑"}
PANEL_GROUPS = [[g, GROUP_ZH.get(g, g), len(v), "、".join(sorted(v)[:4]) + ("…" if len(v) > 4 else "")] for g, v in sorted(groups.items(), key=lambda x: -len(x[1]))]
PANEL_UIB = [b["name"] for b in json.load(open(os.path.join(ROOT, "scripts/ui-bases.json"), encoding="utf-8"))["bases"]]
PANEL_UIMAT = sorted(set(re.findall(r"M_UI_\w+", rd("scripts/make_ui_materials.py") + rd("scripts/make_ui_glow_material.py"))))

def block(name, data):
    return "// <<AUTO:%s>>\nconst %s = %s;\n// <<END>>" % (name, name, json.dumps(data, ensure_ascii=False))
page = os.path.join(ROOT, "docs/素材記錄/index.html")
s = open(page, encoding="utf-8").read()
for name, data in [("ITEMS", ITEMS), ("STATUS", STATUS), ("TERRAIN", TERRAIN), ("PANEL_GROUPS", PANEL_GROUPS),
                   ("PANEL_UIB", PANEL_UIB), ("PANEL_UIMAT", PANEL_UIMAT)]:
    pat = re.compile(r"// <<AUTO:%s>>\n.*?// <<END>>" % name, re.S)
    if not pat.search(s): sys.exit("index.html 缺少標記 AUTO:" + name)
    s = pat.sub(lambda m: block(name, data), s)
open(page, "w", encoding="utf-8").write(s)
print("ITEMS", len(ITEMS), "STATUS", len(STATUS), "TERRAIN", len(TERRAIN), "PANEL_GROUPS", len(PANEL_GROUPS))
