# 匯入 GPT 第三輪 7 張到 /Game/UI/StyleA/Parts：A_R3_<名稱>（UI 群組、無 mipmap、不串流）。
import unreal, os
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/StyleA-ribbon-kit-r3-v1/assets/'
files = [f for f in sorted(os.listdir(SRC)) if f.endswith('.png')]
tasks = []
for f in files:
    n = f[3:-7] if f.endswith('_v1.png') else f[3:-4]   # R3_xxx_v1.png -> xxx
    t = unreal.AssetImportTask()
    t.filename = SRC + f; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = 'A_R3_' + n
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append((t, n))
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for t, _ in tasks])
for _, n in tasks:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/A_R3_' + n)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 第三輪匯入 %d 張' % len(tasks))
