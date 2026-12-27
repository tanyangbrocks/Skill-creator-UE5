"""
import_items.py — 只匯入 asset/3d/generated/ 的 SM_*（/Game/Items/），不動角色、動作、魔劍。
執行（不用開 Editor）：scripts/run-editor-python.ps1 import_items.py [-UProject 目標專案]
同一個 stem 優先取 .fbx，沒有才取 .obj。已存在的資產 replace_existing=True 會被覆蓋，所以 generate_models.py
只產「引擎裡還沒有」的名稱。
"""
import unreal
import os
BASE = os.path.join(unreal.Paths.project_dir(), 'asset', '3d')   # 以執行的專案為準
tools = unreal.AssetToolsHelpers.get_asset_tools()
import os as _os

gen_dir = BASE + r'\generated'
if not _os.path.isdir(gen_dir):
    print('  (generated/ folder not found — run generate_models.py first)')
else:
    # 同一個 stem 優先取 .fbx，沒有才取 .obj
    by_stem = {}
    for fname in _os.listdir(gen_dir):
        if not fname.startswith('SM_'):
            continue
        ext  = fname.rsplit('.', 1)[-1].lower()
        if ext not in ('fbx', 'obj'):
            continue
        stem = fname[3:].rsplit('.', 1)[0]      # 'SM_BlockDirt.fbx' → 'BlockDirt'
        if stem not in by_stem or ext == 'fbx':  # FBX 優先
            by_stem[stem] = fname

    gen_tasks = []
    for stem, fname in sorted(by_stem.items()):
        ext = fname.rsplit('.', 1)[-1].lower()
        t = unreal.AssetImportTask()
        t.set_editor_property('filename',         _os.path.join(gen_dir, fname))
        t.set_editor_property('destination_path', '/Game/Items')
        t.set_editor_property('destination_name', f'SM_{stem}')
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated',        True)
        t.set_editor_property('save',             True)

        if ext == 'fbx':
            opts = unreal.FbxImportUI()
            opts.set_editor_property('import_mesh',        True)
            opts.set_editor_property('import_as_skeletal', False)
            opts.set_editor_property('import_animations',  False)
            opts.set_editor_property('import_materials',   False)
            opts.set_editor_property('import_textures',    False)
            t.set_editor_property('options', opts)

        gen_tasks.append(t)

    if gen_tasks:
        tools.import_asset_tasks(gen_tasks)
        print(f'  ✓ {len(gen_tasks)} models imported to /Game/Items/')
    else:
        print('  (no SM_*.fbx/obj files found — run generate_models.py first)')

