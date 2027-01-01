# 匯入 Style A 第五輪「原圖分離」素材（41 張，未驗收）到 /Game/UI/StyleA/Parts，命名 A_R5_<去掉 R5_ 的原名>。
# 來源 asset/inbox/gpt/UI-StyleA-R5-SourceSeparated/StyleA_R5/assets/（GPT 包 SkillCreator_StyleA_R5_SourceSeparated_v1）。
# 執行：scripts\run-editor-python.ps1 -Scripts scripts/ui-proc/import_r5.py -UProject <uproject>
import unreal, glob, os
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/UI-StyleA-R5-SourceSeparated/StyleA_R5/assets/'
tasks = []
for f in sorted(glob.glob(SRC + 'R5_*.png')):
    n = os.path.basename(f)[:-4]
    t = unreal.AssetImportTask()
    t.filename = f; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = 'A_R5_' + n[3:]
    t.replace_existing = True; t.automated = True; t.save = False
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
k = 0
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
            tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
            tex.set_editor_property('never_stream', True)
            unreal.EditorAssetLibrary.save_loaded_asset(tex); k += 1
open('C:/Users/譚揚勳/AppData/Local/Temp/claude/s/723836887510/scratchpad/r5_import_out.txt', 'w', encoding='utf-8').write('匯入 %d／%d' % (k, len(tasks)))
print('Result: 匯入 %d／%d' % (k, len(tasks)))
