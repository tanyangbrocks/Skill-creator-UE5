# 匯入 GPT「StyleA 依原圖修訂 v3」的小捲與圓球零件到 /Game/UI/StyleA/Parts
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-reference-rework-v3/assets/'
MAP = [('A18_ruyi_tab_upper_v3', 'A_v3_tab_upper'), ('A19_ruyi_tab_lower_v3', 'A_v3_tab_lower'),
       ('A20_button_finish_v3', 'A_v3_button_finish'), ('A21_outer_corner_v3', 'A_v3_outer_corner'),
       ('A09_orb_ring_v3', 'A_v3_orb_ring'), ('A10_purple_flow_v3', 'A_v3_orb_flow'),
       ('orb_grid_600_v3', 'A_v3_orb_grid'), ('orb_stars_600_v3', 'A_v3_orb_stars')]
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
print('Result: v3 零件匯入完成')
