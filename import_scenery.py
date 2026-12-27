# import_scenery.py — 匯入 generate_scenery.py 的 FBX。裝飾→/Game/Decorations；可放置物與碎片→/Game/Placed
# 執行：scripts\run-editor-python.ps1 import_scenery.py
import unreal, os
BASE = os.path.join(unreal.Paths.project_dir(), 'asset', '3d', 'generated_scenery')   # 以執行的專案為準
DECO = {'Rock_Small', 'Mushroom_Red', 'Cactus', 'Crystal_Blue', 'Weed_Grass'}
tools = unreal.AssetToolsHelpers.get_asset_tools()
tasks = []
for f in sorted(os.listdir(BASE)):
    if not (f.startswith('SM_') and f.lower().endswith('.fbx')): continue
    stem = f[:-4]
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(BASE, f))
    t.set_editor_property('destination_path', '/Game/Decorations' if stem[3:] in DECO else '/Game/Placed')
    t.set_editor_property('destination_name', stem)
    t.set_editor_property('replace_existing', True); t.set_editor_property('automated', True); t.set_editor_property('save', True)
    o = unreal.FbxImportUI()
    o.set_editor_property('import_mesh', True); o.set_editor_property('import_as_skeletal', False)
    o.set_editor_property('import_animations', False); o.set_editor_property('import_materials', False)
    o.set_editor_property('import_textures', False)
    t.set_editor_property('options', o); tasks.append(t)
if tasks: tools.import_asset_tasks(tasks)
print('[import_scenery] imported', len(tasks))
