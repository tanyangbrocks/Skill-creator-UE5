# 匯入 GPT「Style A 三組補充 v1」中本輪用到的 6 張：圓球細網／星點、四款小收筆（A18–A21）。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-three-supplements-v1/assets/'
MAP = [('orb_grid_600', 'A_orb_grid_v1'), ('orb_stars_600', 'A_orb_stars_v1'),
       ('A18_ruyi_tab_upper_v1', 'A_ruyi_tab_upper_v1'), ('A19_ruyi_tab_lower_v1', 'A_ruyi_tab_lower_v1'),
       ('A20_button_finish_v1', 'A_button_finish_v1'), ('A21_outer_corner_v1', 'A_outer_corner_v1')]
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
print('Result: 補充包匯入完成')
