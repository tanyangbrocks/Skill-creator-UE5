"""
import_mobs.py — 生物佔位模型匯入＋登記（電腦端自動執行，不用開 Editor）

  .\\scripts\\run-editor-python.ps1 import_mobs.py

做三件事：
  1. 把 asset/3d/generated_mobs/SK_Mob_*.fbx 匯入成骨架網格 /Game/Mobs/SK_Mob_*（骨架自動產生，材質在 /Game/Mobs/Materials）。
  2. 建立／更新資料表 /Game/Data/DT_MobMeshRegistry（列結構 FMobMeshEntry，見 UMobMeshRegistry.h）。
  3. 登記列：
     - Humanoid                  ← 人型
     - 每個種族 Id（FRaceRegistry 全部，從 RaceRegistry.cpp 讀出）→ 同一個人型（ANPCCharacter 用 RaceId 查）
     - Beast_Melee/Ranged/Patrol/Heavy ← EEnemyType 四種（ABeastCharacter 用 "Beast_" + 型態名查）
     - WhiteBeast                ← 白獸通用三段
已存在的資產會被覆蓋（replace_existing）；資料表整張重填。
"""
import os, re
import unreal

# 來源檔（FBX、RaceRegistry.cpp）的根目錄：預設是這支腳本所在的資料夾；從別的專案
# （例如 _main59）匯入時，用環境變數 MOB_SRC_ROOT 指定，或直接用下面的絕對路徑。
try:
    PROJ = os.environ.get("MOB_SRC_ROOT") or os.path.dirname(os.path.abspath(__file__))
except NameError:
    PROJ = os.environ.get("MOB_SRC_ROOT") or unreal.Paths.project_dir()
FBX_DIR = os.path.join(PROJ, "asset", "3d", "generated_mobs")
MESH_DIR = "/Game/Mobs"
TABLE_DIR = "/Game/Data"
TABLE_NAME = "DT_MobMeshRegistry"

tools = unreal.AssetToolsHelpers.get_asset_tools()

KEYS = ["Humanoid", "Beast_Melee", "Beast_Ranged", "Beast_Patrol", "Beast_Heavy", "WhiteBeast"]

# ── 1. 匯入 ───────────────────────────────────────────────────────────────
tasks = []
for key in KEYS:
    fbx = os.path.join(FBX_DIR, f"SK_Mob_{key}.fbx")
    if not os.path.exists(fbx):
        unreal.log_error(f"[MobImport] 找不到 {fbx}（先跑 generate_mobs.py）")
        continue
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", fbx)
    t.set_editor_property("destination_path", MESH_DIR)
    t.set_editor_property("destination_name", f"SK_Mob_{key}")
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", True)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("create_physics_asset", False)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", False)
    t.set_editor_property("options", ui)
    tasks.append(t)
tools.import_asset_tasks(tasks)

# 材質被匯入到 /Game/Mobs 旁邊；整理到 Materials 子資料夾
unreal.EditorAssetLibrary.make_directory(MESH_DIR + "/Materials")
for p in unreal.EditorAssetLibrary.list_assets(MESH_DIR, recursive=False, include_folder=False):
    a = unreal.EditorAssetLibrary.load_asset(p)
    if isinstance(a, unreal.MaterialInterface):
        name = a.get_name()
        unreal.EditorAssetLibrary.rename_asset(p, f"{MESH_DIR}/Materials/{name}")

# 匯入時自動建立的骨架（SK_Mob_*_Skeleton）只存在記憶體，不會被 save=True 存檔（2026-12-27 實測：
# 重開後網格的 Skeleton 變成 None）。明確把 /Game/Mobs 整個資料夾存一遍。
unreal.EditorAssetLibrary.save_directory(MESH_DIR, only_if_is_dirty=False, recursive=True)
for k in KEYS:
    m = unreal.EditorAssetLibrary.load_asset(f"{MESH_DIR}/SK_Mob_{k}")
    if not m or not m.get_editor_property("skeleton"):
        unreal.log_error(f"[MobImport] {k} 沒有骨架資產")

missing = [k for k in KEYS if not unreal.EditorAssetLibrary.does_asset_exist(f"{MESH_DIR}/SK_Mob_{k}")]
if missing:
    unreal.log_error(f"[MobImport] 匯入失敗：{missing}")

# ── 2. 登記列 ─────────────────────────────────────────────────────────────
def ref(key):
    return f"{MESH_DIR}/SK_Mob_{key}.SK_Mob_{key}"

rows = {"Humanoid": "Humanoid", "WhiteBeast": "WhiteBeast"}
for k in ("Beast_Melee", "Beast_Ranged", "Beast_Patrol", "Beast_Heavy"):
    rows[k] = k

race_src = os.path.join(PROJ, "Source", "SkillCreatorCore", "Private", "RaceRegistry.cpp")
races = []
with open(race_src, encoding="utf-8") as f:
    for line in f:
        m = re.match(r'\s*R\(TEXT\("(\w+)"\)', line)
        if m:
            races.append(m.group(1))
for r in races:
    rows[r] = "Humanoid"   # 全部種族先共用人型；之後可個別換成自己的模型

import json
data = []
for name, mesh_key in rows.items():
    data.append({"Name": name, "Mesh": ref(mesh_key), "Material": "", "AnimBPClass": ""})

# ── 3. 資料表 ─────────────────────────────────────────────────────────────
table_path = f"{TABLE_DIR}/{TABLE_NAME}"
if unreal.EditorAssetLibrary.does_asset_exist(table_path):
    table = unreal.EditorAssetLibrary.load_asset(table_path)
else:
    f = unreal.DataTableFactory()
    f.set_editor_property("struct", unreal.MobMeshEntry.static_struct())
    table = tools.create_asset(TABLE_NAME, TABLE_DIR, unreal.DataTable, f)
ok = unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(data))
unreal.EditorAssetLibrary.save_loaded_asset(table)
unreal.log(f"[MobImport] 資料表 {table_path}：{len(data)} 列（種族 {len(races)}），fill={ok}")
print(f"[MobImport] done rows={len(data)} races={len(races)} fill={ok}")
