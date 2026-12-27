"""
import_skill_icons.py — 把面板圖示 PNG 匯入 UE5 的 /Game/SkEdIcons/（Texture2D，UI 群組、不壓縮、不串流）
在 UE5 Editor 的 Output Log 執行：
    py "C:\\SkillCreatorUE5\\scripts\\import_skill_icons.py"
來源：asset/skill-editor-icons/png/SkEd_###.png（由 node scripts/gen-skill-icons.js 產生；已提交進 repo）
面板找不到貼圖時會用文字符號頂替，所以這個腳本沒跑也不會壞，只是沒有圖示。
"""
import unreal, os

ICON_DIR = os.path.join(unreal.Paths.project_dir(), 'asset', 'skill-editor-icons', 'png')   # 以執行的專案為準（2026-12-27：原本寫死根目錄）
DEST = '/Game/SkEdIcons'

if not os.path.isdir(ICON_DIR):
    print('[ERROR] 找不到圖示資料夾：' + ICON_DIR)
else:
    tasks = []
    for fname in sorted(os.listdir(ICON_DIR)):
        if not (fname.startswith('SkEd_') and fname.endswith('.png')):
            continue
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', os.path.join(ICON_DIR, fname))
        t.set_editor_property('destination_path', DEST)
        t.set_editor_property('destination_name', fname[:-4])
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('automated', True)
        t.set_editor_property('save', True)
        opts = unreal.TextureFactory()
        opts.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        opts.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        opts.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        t.set_editor_property('factory', opts)
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    print('[OK] 匯入 %d 張圖示到 %s' % (len(tasks), DEST))
