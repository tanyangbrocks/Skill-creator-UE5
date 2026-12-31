# 匯入 GPT 標題包 17 張執行貼圖到 /Game/UI/StyleA/Parts：A_title_<檔名>（UI 群組、無 mipmap、不串流）。
import unreal, os
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/SkillCreator_Title_Animation_Complete_v2/Title-Layers-v2/assets/'
names = [f[:-4] for f in sorted(os.listdir(SRC)) if f.endswith('.png')]
tasks = []
for n in names:
    t = unreal.AssetImportTask()
    t.filename = SRC + n + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = 'A_title_' + n
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for n in names:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/A_title_' + n)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
print('Result: 標題包匯入 %d 張' % len(names))
