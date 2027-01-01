# 匯入 GPT 點擊特效包 StyleA-click-v1 到 /Game/UI/StyleA/Parts。
# 彩色圖（C01–C11、C13）：sRGB、Straight Alpha、Clamp、雙線性、無 mip。
# 資料圖（C12 水波剖面、三張筆絲進度遮罩）：線性（sRGB 關）、Clamp、無有損壓縮。
# 依 UE-INTEGRATION.md §1。命名：A_clickfx_<原檔名>（遮罩已含 _progress）。
import unreal
ROOT = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-click-v1/'
DEST = '/Game/UI/StyleA/Parts'   # UiStyle::Tex 的慣例路徑，key＝A_clickfx_<原檔名>
COLOR = ['C01_core', 'C02_flash', 'C03_tech_ring', 'C04_color_ink', 'C05_ink_left', 'C06_ink_down',
         'C07_triangle', 'C08_diamond', 'C09_fairy_upper', 'C10_fairy_lower', 'C11_ink_fleck', 'C13_white_orbits']
DATA = [('assets/', 'C12_water_profile'),
        ('masks/', 'C04_color_ink_progress'), ('masks/', 'C05_ink_left_progress'), ('masks/', 'C06_ink_down_progress')]
items = [('assets/', n, True) for n in COLOR] + [(d, n, False) for d, n in DATA]
tasks = []
for d, n, srgb in items:
    t = unreal.AssetImportTask()
    t.filename = ROOT + d + n + '.png'; t.destination_path = DEST; t.destination_name = 'A_clickfx_' + n
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for d, n, srgb in items:
    tex = unreal.load_asset(DEST + '/A_clickfx_' + n)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    tex.set_editor_property('srgb', srgb)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 點擊特效 16 張匯入完成 ' + str(len(items)))
