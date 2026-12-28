# 在編輯器 Python 執行：把程式生成的 UI 樣張匯入 /Game/UI/（不覆蓋既有 /Game/SkEd*）。
import os, unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/ui-proc-samples/'
# (來源資料夾, 目的 /Game 路徑, 檔名前綴篩選, 是否要平鋪 wrap)
GROUPS = [
    ('', '/Game/UI/StyleA', ('A_',), {'A_mist_v2.png', 'A_geo-sheet_v1.png', 'A_mist_v1.png'}),
    ('', '/Game/UI/StyleB', ('B_',), set()),
    ('editor-bases/', '/Game/UI/StyleA/EditorBases', ('UIB_',), set()),
    ('editor-icons/', '/Game/UI/StyleA/EditorIcons', ('SkEd_',), set()),
    ('hero-ref/', '/Game/UI/StyleA/HeroRef', ('SkEd_',), set()),
    ('cleaned/', '/Game/UI/GptTrial', ('B_detail', 'SkEd_'), set()),
]
tasks = []
wrap = []
for sub, dest, prefixes, wraps in GROUPS:
    folder = SRC + sub
    for f in sorted(os.listdir(folder)):
        if not f.lower().endswith('.png') or f.startswith('_'):
            continue
        if not f.startswith(prefixes):
            continue
        t = unreal.AssetImportTask()
        t.filename = folder + f
        t.destination_path = dest
        t.destination_name = os.path.splitext(f)[0].replace('-', '_').replace('.', '_')
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
        if f in wraps:
            wrap.append(dest + '/' + t.destination_name)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
done = 0
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if not isinstance(tex, unreal.Texture2D):
            continue
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('never_stream', True)
        if p.split('.')[0] in wrap:
            tex.set_editor_property('address_x', unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property('address_y', unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_FROM_TEXTURE_GROUP)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        done += 1
result = {'tasks': len(tasks), 'configured': done}
