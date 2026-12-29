# 匯入已摳好的 GPT 面板框（左側加工面板、HP/MP 圓環）到 /Game/UI/StyleB/Parts。
import unreal
FR = 'C:/SkillCreatorUE5/_main59/asset/ui-proc-samples/frames/'
ITEMS = [(FR + 'leftpanel_frame.png', 'B_leftpanel_frame_v1'), (FR + 'hpmp_frame.png', 'B_hpmp_frame_v1')]
tasks = []
for fn, name in ITEMS:
    t = unreal.AssetImportTask()
    t.filename = fn; t.destination_path = '/Game/UI/StyleB/Parts'; t.destination_name = name
    t.replace_existing = True; t.automated = True; t.save = False
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
n = 0
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            tex.set_editor_property('never_stream', True)
            unreal.EditorAssetLibrary.save_loaded_asset(tex); n += 1
print('Result: 匯入 %d' % n)
