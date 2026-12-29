# 匯入 GPT「Style A UE 回饋三項修訂 v2」到 /Game/UI/StyleA/Parts，並建 M_UI_StripFlow（鏡射取樣＋UV 扭曲＋透明底噪清除）。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/UI-A-UE-revision-02/assets/'
MAP = [('A01_cloud_body_v2', 'A_rep_cloud_body_v2', 'ui'), ('A08_cloud_head_right_v1', 'A_rep_cloud_head_right_v1', 'ui'),
       ('A07_button_primary_v2', 'A_rep_button_primary_v2', 'ui')]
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

print('Result: 修訂 v2 匯入完成')
