# 匯入思源宋體 Medium（由 NotoSerifTC-VF.ttf 以 fontTools 固定 wght=500 產生，授權 SIL OFL 1.1）為 UFontFace：/Game/UI/Fonts/FF_NotoSerifTC
import unreal
t = unreal.AssetImportTask()
t.filename = 'C:/SkillCreatorUE5/_main59/asset/fonts/NotoSerifTC-Medium.ttf'
t.destination_path = '/Game/UI/Fonts'
t.destination_name = 'FF_NotoSerifTC'
t.replace_existing = True
t.automated = True
t.save = True
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
for p in t.imported_object_paths:
    a = unreal.load_asset(p)
    unreal.log('[ImportFont] ' + p + ' ' + str(type(a)))

