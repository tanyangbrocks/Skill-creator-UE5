"""
make_effect_registry.py — 建立並補齊特效登記表 /Game/Data/DA_EffectRegistry（UEffectRegistry）。
依 docs/設定-特效素材表.json 為每個特效 Id 補一列空列（形態、批次、預設時間、說明）；
已存在的列「只補沒有的欄位，不覆蓋你已填的資產、材質、來源」，所以可重複執行，也不會蓋掉手動替換的素材。
素材放進來的方式（任選，不必手動開 Editor）：
  - 把素材命名為 /Game/Effects/FX_<特效Id>（Niagara System 或 StaticMesh），再跑一次本腳本，會自動填進該列並把來源標成「待確認」；
  - 或直接在登記表資產裡改該列。
執行：scripts\\run-editor-python.ps1 scripts\\make_effect_registry.py（要先編譯含 UEffectRegistry.h 的版本）
"""
import json, os, unreal


def _empty(v):
    return v is None or (hasattr(v, 'is_null') and v.is_null())


DEST_DIR, DEST_NAME = '/Game/Data', 'DA_EffectRegistry'
PATH = DEST_DIR + '/' + DEST_NAME
TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs', '設定-特效素材表.json')
FX_DIR = '/Game/Effects'

cls = getattr(unreal, 'EffectRegistry', None)
if cls is None:
    raise RuntimeError('找不到 UEffectRegistry（先編譯含 UEffectRegistry.h 的版本）')

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    reg = unreal.load_asset(PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    reg = unreal.AssetToolsHelpers.get_asset_tools().create_asset(DEST_NAME, DEST_DIR, cls, factory)
if reg is None:
    raise RuntimeError('建立登記表失敗')

rows = json.load(open(TABLE, encoding='utf-8'))
KIND = {'粒子': unreal.EffectKind.NIAGARA, '緞帶': unreal.EffectKind.NIAGARA, '網格材質': unreal.EffectKind.MESH_MATERIAL,
        '貼花': unreal.EffectKind.DECAL, '後製': unreal.EffectKind.POST_PROCESS}

def kind_of(form):
    """形態欄可能是「網格材質＋粒子」：取第一個認得的；先到先得，之後在表上改。"""
    for k, v in KIND.items():
        if form.startswith(k):
            return v
    return unreal.EffectKind.NONE

effects = dict((str(k), v) for k, v in reg.get_editor_property('effects').items())
added = filled = 0
for r in rows:
    eid = r['Id']
    isNew = eid not in effects
    e = unreal.EffectEntry() if isNew else effects[eid]
    if isNew:
        e.set_editor_property('kind', kind_of(r['形態']))
        e.set_editor_property('batch', int(r['批次']))
        try:
            e.set_editor_property('default_duration', float(r['時間（秒）']))
        except (TypeError, ValueError):
            pass   # 「持續」「依陣型」之類文字，保留預設值
        e.set_editor_property('attach_to_owner', '持續' in str(r['時間（秒）']))
        added += 1
    # 命名慣例的素材：/Game/Effects/FX_<Id>。只在這列還沒有資產時才自動填
    ap = '%s/FX_%s' % (FX_DIR, eid)
    if _empty(e.get_editor_property('asset')) and unreal.EditorAssetLibrary.does_asset_exist(ap):
        asset = unreal.EditorAssetLibrary.load_asset(ap)
        e.set_editor_property('asset', asset)
        if isinstance(asset, unreal.StaticMesh):
            e.set_editor_property('kind', unreal.EffectKind.MESH_MATERIAL)   # 靜態網格＝網格＋發光材質形態
            e.set_editor_property('source', unreal.EffectSource.AI_BUILT)
            e.set_editor_property('source_note', 'V1 佔位，腳本生成（docs/plan-特效系統.md 第三節）')
        else:
            e.set_editor_property('source', unreal.EffectSource.UNKNOWN)
            e.set_editor_property('source_note', '依命名慣例自動填入，來源待確認（請補進素材記錄表）')
        filled += 1
    # 材質實例 /Game/Effects/MI_<Id>：只在這列還沒有材質時填
    mp = '%s/MI_%s' % (FX_DIR, eid)
    if _empty(e.get_editor_property('material')) and unreal.EditorAssetLibrary.does_asset_exist(mp):
        e.set_editor_property('material', unreal.EditorAssetLibrary.load_asset(mp))
    effects[eid] = e

reg.set_editor_property('effects', dict((unreal.Name(k), v) for k, v in effects.items()))
unreal.EditorAssetLibrary.save_asset(PATH)
with_asset = sum(1 for v in effects.values() if not _empty(v.get_editor_property('asset')))
print('Result: 特效登記表 %s：共 %d 列（新增 %d、自動填入素材 %d），已有素材 %d、缺 %d' % (PATH, len(effects), added, filled, with_asset, len(effects) - with_asset))
