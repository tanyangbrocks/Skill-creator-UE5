"""
apply_effect_mapping.py — 依 docs/設定-特效對應.json 把 Fab 特效包的 Niagara 系統填進特效登記表 /Game/Data/DA_EffectRegistry（2027-01-02；未跑過）。
每列：Id（可帶 .變體）→ 資產（用 docs/設定-特效包內容.json 的路徑）、Kind＝Niagara、預設縮放、持續秒數、來源＝外部匯入。
已有資產的列「不覆蓋」（避免蓋掉你手動換的素材）；要強制覆蓋：加命令列參數 --force（run-editor-python 之後接 -- --force 或改環境變數 EFFECT_MAP_FORCE=1）。
執行（電腦端、不用開 Editor 視窗）：scripts\\run-editor-python.ps1 scripts\\apply_effect_mapping.py
前置：含 FEffectEntry::ColorParam 的版本已編譯；先跑過 make_effect_registry.py 建立登記表。
"""
import json, os, unreal


def _empty(v):
    return v is None or (hasattr(v, 'is_null') and v.is_null())


ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
REG = '/Game/Data/DA_EffectRegistry'
force = os.environ.get('EFFECT_MAP_FORCE') == '1'
mapping = json.load(open(os.path.join(ROOT, 'docs', '設定-特效對應.json'), encoding='utf-8'))['map']
scan = json.load(open(os.path.join(ROOT, 'docs', '設定-特效包內容.json'), encoding='utf-8'))['systems']
path_of = dict(((s['pack'], s['name']), s['path']) for s in scan)

reg = unreal.load_asset(REG)
if reg is None:
    raise RuntimeError('找不到登記表 ' + REG + '（先跑 make_effect_registry.py）')
effects = dict((str(k), v) for k, v in reg.get_editor_property('effects').items())
added = skipped = missing = 0
for m in mapping:
    key = (m['pack'], m['name'])
    p = path_of.get(key)
    if not p or not unreal.EditorAssetLibrary.does_asset_exist(p.split('.')[0]):
        print('Warning: 找不到資產 %s / %s（%s）' % (m['pack'], m['name'], m['Id']))
        missing += 1
        continue
    e = effects.get(m['Id']) or unreal.EffectEntry()
    if not _empty(e.get_editor_property('asset')) and not force:
        skipped += 1
        continue
    e.set_editor_property('kind', unreal.EffectKind.NIAGARA)
    e.set_editor_property('asset', unreal.EditorAssetLibrary.load_asset(p.split('.')[0]))
    e.set_editor_property('default_scale', float(m['scale']))
    if m['duration']:
        e.set_editor_property('default_duration', float(m['duration']))
    e.set_editor_property('source', unreal.EffectSource.IMPORTED)
    e.set_editor_property('source_note', 'Fab 包 %s（見素材記錄表「Fab 匯入」）；依名稱初次提案，未看過畫面。%s' % (m['pack'], m.get('note', '')))
    effects[m['Id']] = e
    added += 1
reg.set_editor_property('effects', dict((unreal.Name(k), v) for k, v in effects.items()))
unreal.EditorAssetLibrary.save_asset(REG)
print('Result: 特效對應已填 %d 列、略過已有素材 %d 列、缺資產 %d 列（登記表共 %d 列）' % (added, skipped, missing, len(effects)))
