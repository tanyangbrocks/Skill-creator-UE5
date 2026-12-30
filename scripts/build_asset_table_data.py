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
import ast, json, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
def rd(p): return open(os.path.join(ROOT, p), encoding="utf-8").read()

# ── 物品 ──
t = rd("Source/SkillCreatorCore/Public/ItemId.h")
body = t[t.index("enum class EItemId"):]; body = body[:body.index("};")]
body_nc = re.sub(r"//[^\n]*", "", body)
items = []
for tok in re.findall(r"\b([A-Z][A-Za-z0-9_]*)\b", body_nc[body_nc.index("{") + 1:]):
    if tok in ("None", "COUNT", "UMETA", "Hidden") or tok in items: continue
    items.append(tok)

gm = rd("generate_models.py")
def _fn_name(node):
    if isinstance(node, ast.Name): return node.id
    if isinstance(node, ast.Lambda) and isinstance(node.body, ast.Call) and isinstance(node.body.func, ast.Name): return node.body.func.id
    return "?"
gm_items = {}
for node in ast.walk(ast.parse(gm)):
    if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "ITEMS" for t in node.targets) and isinstance(node.value, ast.Dict):
        for k, v in zip(node.value.keys, node.value.values):
            if k is None and isinstance(v, ast.DictComp):            # **{k: gen_x for k in [...]}
                fn = _fn_name(v.value)
                for el in getattr(v.generators[0].iter, "elts", []): gm_items[el.value] = fn
            elif isinstance(k, ast.Constant): gm_items[k.value] = _fn_name(v)
# 外部模型：ItemRegistry.cpp 仍有 MeshPath 指定的才算（2026-12-27 木劍已改用自己的造型，不再借魔劍）
ir = rd("Source/SkillCreatorCore/Private/ItemRegistry.cpp")
ext_models = {}
for m in re.finditer(r"EItemId::(\w+)[^\n]*\n?[^\n]*MeshPath\s*=\s*FSoftObjectPath\(TEXT\(\"([^\"]+)\"", ir):
    ext_models[m.group(1)] = m.group(2) + "（來源與授權待確認）"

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
ri_path = os.path.join(ROOT, "render_icons.py")
has_render = os.path.exists(ri_path)   # 沒有 generate_icons 畫的圖示，由 render_icons.py（Blender 渲染造型）補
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
    if n in ico_files and n in ico_gen:   io, idt = "AI", "generate_icons.py（像素繪製，已有檔）"
    elif n in ico_files and has_render:   io, idt = "AI", "render_icons.py（Blender 渲染造型，已有檔）"
    elif n in ico_files:                  io, idt = "UNK", "有檔但腳本沒產生它（可能手繪或外部）"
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
    ico = "有 ICO_Mat_%s.png（render_icons.py）" % n if n in {f[8:-4] for f in os.listdir(os.path.join(ROOT, "asset/icons")) if f.startswith("ICO_Mat_")} else "缺材質圖示"
    TERRAIN.append([n, "AI", tm, pmx, ico])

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

# ── 生物模型（generate_mobs.py → asset/3d/generated_mobs/SK_Mob_*.fbx；import_mobs.py 匯入並建 DT_MobMeshRegistry）──
mob_dir = os.path.join(ROOT, "asset/3d/generated_mobs")
MOB_USE = {"Humanoid": "所有 NPC（164 種族暫時共用）", "Beast_Melee": "EEnemyType::Melee 近戰", "Beast_Ranged": "EEnemyType::Ranged 遠程",
           "Beast_Patrol": "EEnemyType::Patrol 巡邏", "Beast_Heavy": "EEnemyType::Heavy 重裝", "WhiteBeast": "白獸通用（預留，程式還沒有白獸 Actor）"}
MOBS = []
for k, use in MOB_USE.items():
    f = os.path.join(mob_dir, "SK_Mob_%s.fbx" % k)
    MOBS.append([k, use, "AI", "generate_mobs.py（Blender 低多邊形、單色、每部位一根骨頭）", "repo 內有 FBX" if os.path.exists(f) else "repo 內沒有 FBX"])

# ── 結構／群系元件（generate_scenery.py → asset/3d/generated_scenery；import_scenery.py 匯入 /Game/Decorations、/Game/Placed）──
gs = rd("generate_scenery.py")
sc_names = re.findall(r"'(\w+)':\s*\w+", gs[gs.index("ITEMS = {"):gs.index("for name, fn in ITEMS.items()")])
DECO = {"Rock_Small", "Mushroom_Red", "Cactus", "Crystal_Blue", "Weed_Grass"}
sc_dir = os.path.join(ROOT, "asset/3d/generated_scenery")
SCENERY = [[n, "裝飾（群系散布）" if n in DECO else ("可放置物／碎片" if n != "Debris" else "掉落碎片"), "/Game/%s/SM_%s" % ("Decorations" if n in DECO else "Placed", n), "AI",
            "generate_scenery.py", "repo 內有 FBX" if os.path.exists(os.path.join(sc_dir, "SM_%s.fbx" % n)) else "repo 內沒有 FBX（電腦端本機生成）"] for n in sc_names]

# ── 特效（Content/VFX 的材質與 Niagara）：名稱＝實際檔案；建立腳本與引用處由 grep 得到 ──
import glob, subprocess
fx_names = sorted(os.path.splitext(os.path.basename(f))[0] for f in glob.glob(os.path.join(ROOT, "Content/VFX/*.uasset")))
_scripts = {f: rd(f) for f in glob.glob("scripts/**/*.py", root_dir=ROOT, recursive=True)}
_srcs = {f: rd(f) for f in glob.glob("Source/**/*.cpp", root_dir=ROOT, recursive=True)}
def _fx_row(n):
    made = sorted(f.replace("\\", "/") for f, t in _scripts.items() if n in t)
    used = sorted(os.path.basename(f) for f, t in _srcs.items() if n in t)
    kind = "Niagara" if n.startswith("NS_") else "材質"
    return [n, kind, "；".join(made[:2]) or "找不到建立腳本", "；".join(used[:4]) or "程式未引用", "AI" if made else "UNK"]
EFFECTS = [_fx_row(n) for n in fx_names]

# ── GPT 收件匣素材包：git 事實＋手填 packages.json ──
pk_manual = json.load(open(os.path.join(ROOT, "docs/素材記錄/packages.json"), encoding="utf-8"))
def _git(*a):
    return subprocess.run(["git", "-C", ROOT] + list(a), capture_output=True, text=True, encoding="utf-8").stdout.strip()
PACKAGES = []
for d in sorted(os.listdir(os.path.join(ROOT, "asset/inbox/gpt"))):
    full = os.path.join(ROOT, "asset/inbox/gpt", d)
    if not os.path.isdir(full): continue
    first = (_git("log", "--diff-filter=A", "--format=%h %ad", "--date=short", "--", "asset/inbox/gpt/" + d).splitlines() or ["git 沒有紀錄"])[-1]
    pngs = len(glob.glob(os.path.join(full, "**/*.png"), recursive=True))
    own = any(os.path.exists(os.path.join(full, x)) for x in ("AGENTS.md", "HANDOFF.md"))
    m = pk_manual.get(d)
    if m: row = [d, m["category"], first, pngs, "有" if own else "無", m["status"], m["wired"], m["replaced_by"], m["records"], m["note"]]
    else: row = [d, "未登記", first, pngs, "有" if own else "無", "未登記", "未登記", "", "未登記", "packages.json 沒有這個資料夾，請補登"]
    PACKAGES.append(row)

def block(name, data):
    return "// <<AUTO:%s>>\nconst %s = %s;\n// <<END>>" % (name, name, json.dumps(data, ensure_ascii=False))
page = os.path.join(ROOT, "docs/素材記錄/index.html")
s = open(page, encoding="utf-8").read()
for name, data in [("ITEMS", ITEMS), ("STATUS", STATUS), ("TERRAIN", TERRAIN), ("PANEL_GROUPS", PANEL_GROUPS),
                   ("PANEL_UIB", PANEL_UIB), ("PANEL_UIMAT", PANEL_UIMAT), ("MOBS", MOBS), ("SCENERY", SCENERY), ("EFFECTS", EFFECTS), ("PACKAGES", PACKAGES)]:
    pat = re.compile(r"// <<AUTO:%s>>\n.*?// <<END>>" % name, re.S)
    if not pat.search(s): sys.exit("index.html 缺少標記 AUTO:" + name)
    s = pat.sub(lambda m: block(name, data), s)
open(page, "w", encoding="utf-8").write(s)
print("MOBS", len(MOBS), "SCENERY", len(SCENERY), "ITEMS", len(ITEMS), "STATUS", len(STATUS), "TERRAIN", len(TERRAIN), "PANEL_GROUPS", len(PANEL_GROUPS))
