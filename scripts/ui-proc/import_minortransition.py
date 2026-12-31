# 匯入 GPT 小轉場包 StyleA-MinorTransition-v1 的 5 張素材到 /Game/UI/StyleA/Parts：A_minor_ST_01…05。
# 依 INTEGRATION.md §1：sRGB 開、保留 Alpha（直通）、Clamp、非循環、不九宮格、不產生 mip（細絲與圖集避免變弱）。
import unreal
ROOT = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-MinorTransition-v1/assets/'
DEST = '/Game/UI/StyleA/Parts'
MAP = [('ST_01_smoke_color_v1', 'A_minor_ST_01_smoke_color'), ('ST_02_front_ridge_v1', 'A_minor_ST_02_front_ridge'),
       ('ST_03_ink_wake_black_v1', 'A_minor_ST_03_ink_wake_black'), ('ST_04_ink_flywhite_v1', 'A_minor_ST_04_ink_flywhite'),
       ('ST_05_geometry_atlas_v1', 'A_minor_ST_05_geometry_atlas')]
tasks = []
for s, d in MAP:
    t = unreal.AssetImportTask()
    t.filename = ROOT + s + '.png'; t.destination_path = DEST; t.destination_name = d
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for s, d in MAP:
    tex = unreal.load_asset(DEST + '/' + d)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 小轉場 5 張匯入完成')
