# 匯入 GPT 大轉場包 StyleA-grand-transition-v1 的 14 張素材到 /Game/UI/StyleA/Parts：A_grand_T01…T14。
# 依 UE-INTEGRATION.md：彩色 PNG 以 sRGB 解讀、Alpha 直通、Clamp、非循環、不九宮格、固定 UI 不產 mip。
import unreal
ROOT = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-grand-transition-v1/assets/'
DEST = '/Game/UI/StyleA/Parts'
NAMES = ['T01_cloud_left', 'T02_cloud_right', 'T03_film', 'T04_hand_screen_left', 'T05_hand_screen_right', 'T06_seam_core', 'T07_seam_glow',
         'T08_diamond', 'T09_triangle', 'T10_orbit', 'T11_star', 'T12_mesh', 'T13_ruyi_left', 'T14_ruyi_right']
tasks = []
for n in NAMES:
    t = unreal.AssetImportTask()
    t.filename = ROOT + n + '.png'; t.destination_path = DEST; t.destination_name = 'A_grand_' + n
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for n in NAMES:
    tex = unreal.load_asset(DEST + '/A_grand_' + n)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('srgb', True)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 大轉場 14 張匯入完成')
