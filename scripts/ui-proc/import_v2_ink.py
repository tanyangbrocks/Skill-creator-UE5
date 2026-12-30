# 匯入 GPT「A14／A15 依原圖更正補件 v2」四張 PNG 到 /Game/UI/StyleA/Parts
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/A14-A15-reference-correction-v2/assets/'
MAP = [('A14_bottom_ink', 'A_v2_A14_bottom_ink'), ('A15_bottom_ink', 'A_v2_A15_bottom_ink'),
       ('A14_top_ink', 'A_v2_A14_top_ink'), ('A14_A15_panel_edge', 'A_v2_panel_edge')]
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
print('Result: 更正補件 v2 匯入完成')
