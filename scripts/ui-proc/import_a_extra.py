# 匯入 A 風格元件（進度條、輸入框、列表列）到 /Game/UI/StyleA/Parts。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/ui-proc-samples/'
NAMES = ['A_progress-fill_v1', 'A_progress-track_v1', 'A_input-field_v1', 'A_list-row_v1', 'A_list-row_selected_v1']
tasks = []
for n in NAMES:
    t = unreal.AssetImportTask()
    t.filename = SRC + n + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = n.replace('-', '_')
    t.replace_existing = True; t.automated = True; t.save = False
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
k = 0
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            tex.set_editor_property('never_stream', True)
            unreal.EditorAssetLibrary.save_loaded_asset(tex); k += 1
print('Result: 匯入 %d' % k)
