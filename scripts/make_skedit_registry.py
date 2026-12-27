"""
make_skedit_registry.py — 建立並填滿面板素材登記表 /Game/SkEdAssets/DA_SkEdAssetRegistry（USkEdAssetRegistry）。
圖示：讀 Plugins/SkillEditorUI/.../SkEdIconManifest.inc（key → SkEd_###），指向 /Game/SkEdIcons/SkEd_###。
底圖：/Game/SkEdUiBases 下所有 UIB_* 貼圖。
可重複執行（已有就更新內容，不重建）。要先編譯過含 SkEdAssetRegistry.h 的版本。
執行：scripts\\run-editor-python.ps1 scripts\\make_skedit_registry.py（專案用 SkillPanelHost）
"""
import re, unreal

REPO = unreal.Paths.project_dir().rstrip('/\\')   # 以執行的專案為準（2026-12-27：原本寫死 _split）
MANIFEST = REPO + r'\Plugins\SkillEditorUI\Source\SkillEditorUI\Private\UI\SkEdIconManifest.inc'
DEST_DIR, DEST_NAME = '/Game/SkEdAssets', 'DA_SkEdAssetRegistry'
PATH = DEST_DIR + '/' + DEST_NAME

cls = getattr(unreal, 'SkEdAssetRegistry', None)
if cls is None:
    raise RuntimeError('找不到 USkEdAssetRegistry（先編譯含 SkEdAssetRegistry.h 的版本）')

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    reg = unreal.load_asset(PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    reg = unreal.AssetToolsHelpers.get_asset_tools().create_asset(DEST_NAME, DEST_DIR, cls, factory)
if reg is None:
    raise RuntimeError('建立登記表失敗')

icons, missing = {}, 0
for m in re.finditer(r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\}', open(MANIFEST, encoding='utf-8').read()):
    key, asset = m.group(1), m.group(2)
    tex = unreal.load_asset('/Game/SkEdIcons/%s.%s' % (asset, asset))
    if tex is None:
        missing += 1
        continue
    icons[unreal.Name(key)] = tex

bases = {}
for p in unreal.EditorAssetLibrary.list_assets('/Game/SkEdUiBases', recursive=False, include_folder=False):
    name = p.split('/')[-1].split('.')[0]
    if name.startswith('UIB_'):
        t = unreal.load_asset(p)
        if t is not None:
            bases[unreal.Name(name)] = t

reg.set_editor_property('icons', icons)
reg.set_editor_property('ui_bases', bases)
unreal.EditorAssetLibrary.save_asset(PATH)
print('Result: 登記表 %s：圖示 %d 筆（缺貼圖略過 %d）、底圖 %d 筆' % (PATH, len(icons), missing, len(bases)))
