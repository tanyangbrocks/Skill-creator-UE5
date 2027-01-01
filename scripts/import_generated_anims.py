"""
import_generated_anims.py — 把腳本生成的動作 FBX（asset/3d/generated_anim/AS_<代號>.fbx）匯入成玩家的 AnimSequence，並更新素材登記表。
流程：scripts/anim/export_anim_blender.py（Blender）產生 FBX → 本腳本匯入到 /Game/Characters/Player/Anim/AS_<代號> →
      make_game_asset_registry.py（本腳本結尾自動呼叫）掃資料夾登記 → 代號等於 ActionDef.cpp 的 AnimKey 就會被 PlayAction 播出。
執行（電腦端，不用開 Editor）：scripts\\run-editor-python.ps1 scripts\\import_generated_anims.py
骨架：用 /Game/Characters/Player/SK_Player 使用的骨架（找不到再退回 SK_Player_Skeleton）。已存在的同名動畫會被取代（replace_existing）。
【未在 UE 實跑】Blender 端（匯出、重新匯入比對）已實測；UE 匯入選項沿用 import_assets.py 已驗證過的 Mixamo 動畫匯入設定。
"""
import glob
import json
import os

import unreal

ANIM_DIR = '/Game/Characters/Player/Anim'
MESH_PATH = '/Game/Characters/Player/SK_Player'
SKELETON_FALLBACK = '/Game/Characters/Player/SK_Player_Skeleton'

root = unreal.Paths.project_dir()
src_dir = os.path.normpath(os.path.join(root, 'asset', '3d', 'generated_anim'))
files = sorted(glob.glob(os.path.join(src_dir, 'AS_*.fbx')))
print('[GenAnim] 來源資料夾 %s，找到 %d 個' % (src_dir, len(files)))

# Mixamo 動作（scripts/anim/sync_mixamo_actions.py 複製進 asset/3d/action/mixamo，清單在 docs/素材記錄/動作素材紀錄.json）：
# 資產名 AS_<anim_key>；目前一律全匯入（513 個）。。
mixamo_rec = os.path.join(root, 'docs', '素材記錄', '動作素材紀錄.json')
names = {}   # FBX 完整路徑 → 資產名
for f in files:
    names[f] = os.path.splitext(os.path.basename(f))[0]
if os.path.exists(mixamo_rec):
    for c in json.load(open(mixamo_rec, encoding='utf-8'))['clips']:
        f = os.path.normpath(os.path.join(root, c['file']))
        if os.path.exists(f):
            names[f] = 'AS_' + c['anim_key']
    files = sorted(names)
    print('[GenAnim] 加上 Mixamo 紀錄後共 %d 個' % len(files))

skeleton = None
if unreal.EditorAssetLibrary.does_asset_exist(MESH_PATH):
    mesh = unreal.load_asset(MESH_PATH)
    skeleton = mesh.get_editor_property('skeleton') if mesh else None
if skeleton is None:
    skeleton = unreal.load_asset(SKELETON_FALLBACK)
if skeleton is None:
    raise RuntimeError('[GenAnim] 找不到玩家骨架（%s 或 %s）' % (MESH_PATH, SKELETON_FALLBACK))
print('[GenAnim] 骨架 %s' % skeleton.get_path_name())

tools = unreal.AssetToolsHelpers.get_asset_tools()
tasks = []
for fbx in files:
    name = names[fbx]   # AS_<代號>
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', fbx)
    t.set_editor_property('destination_path', ANIM_DIR)
    t.set_editor_property('destination_name', name)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', True)
    o = unreal.FbxImportUI()
    o.set_editor_property('import_mesh', False)
    o.set_editor_property('import_as_skeletal', True)
    o.set_editor_property('import_animations', True)
    o.set_editor_property('skeleton', skeleton)
    anim_data = unreal.FbxAnimSequenceImportData()
    anim_data.set_editor_property('remove_redundant_keys', True)
    o.set_editor_property('anim_sequence_import_data', anim_data)
    t.set_editor_property('options', o)
    tasks.append(t)

if tasks:
    tools.import_asset_tasks(tasks)

ok, bad = [], []
for fbx in files:
    name = names[fbx]
    path = '%s/%s' % (ANIM_DIR, name)
    (ok if unreal.EditorAssetLibrary.does_asset_exist(path) else bad).append(name)
print('Result: 動作匯入 成功 %d：%s；失敗 %d：%s' % (len(ok), ', '.join(ok), len(bad), ', '.join(bad)))

# 更新素材登記表（掃 /Game/Characters/Player/Anim 下所有 AS_*）
reg_script = os.path.join(root, 'scripts', 'make_game_asset_registry.py')
if ok and os.path.exists(reg_script):
    exec(compile(open(reg_script, encoding='utf-8').read(), reg_script, 'exec'))
