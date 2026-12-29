# 匯入 GPT 圓球 600 v2 與上緣三條雲絲 v1 到 /Game/UI/StyleA/Parts。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/'
MAP = [('UI-A-orb-600-revision-02/assets/A09_orb_ring_600_v2', 'A_orb_ring_v2', 'ui'),
       ('UI-A-orb-600-revision-02/assets/A10_orb_interior_circle_600_v2', 'A_orb_interior_v2', 'ui'),
       ('UI-A-orb-600-revision-02/assets/A11_plus_128_v2', 'A_orb_plus_v2', 'ui'),
       ('UI-A-orb-topwisps-01/assets/A12_top_wisp_left_v1', 'A_wisp_left_v1', 'ui'),
       ('UI-A-orb-topwisps-01/assets/A13_top_wisp_middle_v1', 'A_wisp_mid_v1', 'ui'),
       ('UI-A-orb-topwisps-01/assets/A14_top_wisp_right_v1', 'A_wisp_right_v1', 'ui')]
tasks = []
for s, d, k in MAP:
    t = unreal.AssetImportTask()
    t.filename = SRC + s + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = d
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for (s, d, k) in MAP:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/' + d)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    if k == 'data':
        tex.set_editor_property('srgb', False)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)

print('Result: 圓球與雲絲匯入完成')
