"""
import_ui_bases.py — 把原型截出的元件底圖（asset/skill-editor-ui-bases/UIB_*.png）匯入 /Game/SkEdUiBases/
先跑 node scripts/capture-ui-bases.js 產生 PNG。在 UE Editor 執行（或 UnrealEditor-Cmd -ExecutePythonScript）。
"""
import unreal, os
SRC = os.path.join(unreal.Paths.project_dir(), 'asset', 'skill-editor-ui-bases')   # 以執行的專案為準（2026-12-27：原本寫死 _split）
DEST = '/Game/SkEdUiBases'
tasks = []
for f in sorted(os.listdir(SRC)):
    if not (f.startswith('UIB_') and f.endswith('.png')):
        continue
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(SRC, f))
    t.set_editor_property('destination_path', DEST)
    t.set_editor_property('destination_name', f[:-4])
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    t.set_editor_property('save', True)
    o = unreal.TextureFactory()
    o.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    o.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    o.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    t.set_editor_property('factory', o)
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
print('[OK] 匯入 %d 張底圖到 %s' % (len(tasks), DEST))
