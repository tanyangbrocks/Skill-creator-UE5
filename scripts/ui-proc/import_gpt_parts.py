# 匯入 GPT 拆層零件（asset/ui-proc-samples/gpt-parts/A、B）到 /Game/UI/StyleA/Parts、/Game/UI/StyleB/Parts。
import os, unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/ui-proc-samples/gpt-parts/'
GROUPS = [('A/', '/Game/UI/StyleA/Parts'), ('B/', '/Game/UI/StyleB/Parts')]
EXTRA = [('C:/SkillCreatorUE5/_main59/asset/ui-proc-samples/frames/survival_frame.png', '/Game/UI/StyleB/Parts', 'B_survival_frame_v1')]
tasks = []
for sub, dest in GROUPS:
    for f in sorted(os.listdir(SRC + sub)):
        if not f.lower().endswith('.png') or f.startswith('_'):
            continue
        t = unreal.AssetImportTask()
        t.filename = SRC + sub + f
        t.destination_path = dest
        t.destination_name = os.path.splitext(f)[0]
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
for fn, dest, name in EXTRA:
    t = unreal.AssetImportTask()
    t.filename = fn
    t.destination_path = dest
    t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = False
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
done = 0
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if not isinstance(tex, unreal.Texture2D):
            continue
        tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        tex.set_editor_property('never_stream', True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        done += 1
unreal.log('[ImportGptParts] tasks=%d configured=%d' % (len(tasks), done))
