# 匯入 GPT 游標四態 v1（48×48）到 /Game/UI/StyleA/Parts：A_cursor_idle／moving／hover／pressed。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-cursor-states-v1/assets/48/'
MAP = [('idle', 'A_cursor_idle'), ('moving', 'A_cursor_moving'), ('hover', 'A_cursor_hover'), ('pressed', 'A_cursor_pressed')]
tasks = []
for s, d in MAP:
    t = unreal.AssetImportTask()
    t.filename = SRC + s + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = d
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for s, d in MAP:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/' + d)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 游標四態匯入完成')
