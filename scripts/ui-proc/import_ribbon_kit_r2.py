# 匯入 GPT「StyleA-ribbon-kit-r2-r2-v1」第二輪流帶零件到 /Game/UI/StyleA/Parts（名稱 R_*）。捲頭三件沿用 v1。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-ribbon-kit-r2-v1/assets/'
NAMES = ['R_body_thin_v2', 'R_body_med_v2', 'R_body_thick_v2', 'R_side_fog_left_v1', 'R_side_fog_right_v1', 'R_btn_primary_wisp_left_v2', 'R_btn_primary_wisp_right_v2',
         'R_btn_primary_flame_edge_v2', 'R_tab_stroke_A14_v1', 'R_tab_capsule_A15_v1', 'R_orb_inner_waves_v1']
tasks = []
for n in NAMES:
    t = unreal.AssetImportTask()
    t.filename = SRC + n + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = n
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for n in NAMES:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/' + n)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 流帶零件匯入完成 %d 件' % len(NAMES))
