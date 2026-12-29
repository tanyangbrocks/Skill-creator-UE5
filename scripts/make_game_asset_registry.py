"""
make_game_asset_registry.py — 建立並填滿遊戲素材登記表 /Game/Data/DA_GameAssetRegistry（UGameAssetRegistry）。
掃資料夾：/Game/Items/SM_<名稱>（物品模型）、/Game/Icons/ICO_<名稱>（物品圖示）、/Game/Icons/STA_<狀態>（異常狀態圖示）、
/Game/Characters/Player/SK_Player 與 /Game/Characters/Player/Anim/AS_{Walk,Run,FastRun,Punch}（玩家角色）。
可重複執行（已有就更新內容，不重建）；掃不到的類別就留空。要先編譯過含 UGameAssetRegistry.h 的版本。
執行：scripts\\run-editor-python.ps1 scripts\\make_game_asset_registry.py（專案是有這些素材的那個，例如主專案）
"""
import unreal

DEST_DIR, DEST_NAME = '/Game/Data', 'DA_GameAssetRegistry'
PATH = DEST_DIR + '/' + DEST_NAME

cls = getattr(unreal, 'GameAssetRegistry', None)
if cls is None:
    raise RuntimeError('找不到 UGameAssetRegistry（先編譯含 UGameAssetRegistry.h 的版本）')

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    reg = unreal.load_asset(PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    reg = unreal.AssetToolsHelpers.get_asset_tools().create_asset(DEST_NAME, DEST_DIR, cls, factory)
if reg is None:
    raise RuntimeError('建立登記表失敗')


def scan(folder, prefix):
    """回傳 {去掉前綴的名稱: 載入的資產}"""
    out = {}
    if not unreal.EditorAssetLibrary.does_directory_exist(folder):
        return out
    for p in unreal.EditorAssetLibrary.list_assets(folder, recursive=False, include_folder=False):
        name = p.split('/')[-1].split('.')[0]
        if name.startswith(prefix):
            a = unreal.load_asset(p)
            if a is not None:
                out[unreal.Name(name[len(prefix):])] = a
    return out


item_meshes = scan('/Game/Items', 'SM_')
item_icons = scan('/Game/Icons', 'ICO_')
status_icons = scan('/Game/Icons', 'STA_')
reg.set_editor_property('item_meshes', item_meshes)
reg.set_editor_property('item_icons', item_icons)
reg.set_editor_property('status_icons', status_icons)

ui_tex = {}
for f in ('/Game/UI/StyleA', '/Game/UI/StyleB', '/Game/UI/StyleA/Parts', '/Game/UI/StyleB/Parts'):   # 根目錄的程式生成範本與 A 零件也登記（Parts 內同名者優先）
    ui_tex.update(scan(f, ''))
ui_tex = {k: v for k, v in ui_tex.items() if isinstance(v, unreal.Texture2D)}
ui_mat = scan('/Game/VFX', 'M_UI_')
ui_mat = {unreal.Name('M_UI_' + str(k)): v for k, v in ui_mat.items()}
reg.set_editor_property('ui_textures', ui_tex)
reg.set_editor_property('ui_materials', ui_mat)

player_mesh = unreal.load_asset('/Game/Characters/Player/SK_Player') if unreal.EditorAssetLibrary.does_asset_exist('/Game/Characters/Player/SK_Player') else None
reg.set_editor_property('player_mesh', player_mesh)
anims = {}
for key in ('Walk', 'Run', 'FastRun', 'Punch'):
    ap = '/Game/Characters/Player/Anim/AS_%s' % key
    if unreal.EditorAssetLibrary.does_asset_exist(ap):
        anims[unreal.Name(key)] = unreal.load_asset(ap)
reg.set_editor_property('player_anims', anims)

unreal.EditorAssetLibrary.save_asset(PATH)
print('Result: 介面貼圖 %d、介面材質 %d' % (len(ui_tex), len(ui_mat)))
print('Result: 遊戲登記表 %s：物品模型 %d、物品圖示 %d、狀態圖示 %d、玩家骨架 %s、玩家動畫 %d' % (
    PATH, len(item_meshes), len(item_icons), len(status_icons), 'OK' if player_mesh else '無', len(anims)))
