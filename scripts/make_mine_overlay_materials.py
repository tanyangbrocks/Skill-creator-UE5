"""
make_mine_overlay_materials.py — 建立採掘框與進度色塊用的材質，並填進特效登記表（2027-01-02；未跑過、未驗證）。
  /Game/Effects/M_MineFrame  ：無光照、半透明、雙面；邊緣光（Fresnel）讓球與圓柱的殼有邊；方盒外框用 12 條細柱，整條同色
  /Game/Effects/M_MineFill   ：同上，底色較淡，邊緣稍亮（進度色塊）
  參數：Tint（顏色，由程式依採掘狀態設：青／橘／紅）、Intensity（發光倍率）、BaseOpacity（中心的不透明度）、EdgePower（邊緣光集中度）
登記表：mine_frame、mine_progress 兩列，Kind＝網格＋材質、Material＝上面兩個、來源＝AI 建置。
執行（電腦端、不用開 Editor 視窗）：scripts\\run-editor-python.ps1 scripts\\make_mine_overlay_materials.py
重複執行：材質已存在就只更新登記表，不重建（要改材質請在 Editor 裡改，或刪掉再跑）。
"""
import unreal

DIR = '/Game/Effects'
REG = '/Game/Data/DA_EffectRegistry'
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

def expr(mat, cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)

def build(name, base_opacity, edge_power, intensity):
    path = '%s/%s' % (DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        print('已存在，略過建立：' + path)
        return unreal.load_asset(path)
    mat = tools.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', True)

    tint = expr(mat, unreal.MaterialExpressionVectorParameter, -900, -200)
    tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(0.0, 1.0, 1.0, 1.0))
    inten = expr(mat, unreal.MaterialExpressionScalarParameter, -900, -20)
    inten.set_editor_property('parameter_name', 'Intensity'); inten.set_editor_property('default_value', intensity)
    base = expr(mat, unreal.MaterialExpressionScalarParameter, -900, 120)
    base.set_editor_property('parameter_name', 'BaseOpacity'); base.set_editor_property('default_value', base_opacity)
    power = expr(mat, unreal.MaterialExpressionScalarParameter, -900, 260)
    power.set_editor_property('parameter_name', 'EdgePower'); power.set_editor_property('default_value', edge_power)
    fres = expr(mat, unreal.MaterialExpressionFresnel, -620, 260)
    mel.connect_material_expressions(power, '', fres, 'ExponentIn')

    emis = expr(mat, unreal.MaterialExpressionMultiply, -400, -120)
    mel.connect_material_expressions(tint, '', emis, 'A')
    mel.connect_material_expressions(inten, '', emis, 'B')
    mel.connect_material_property(emis, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    lerp = expr(mat, unreal.MaterialExpressionLinearInterpolate, -300, 160)   # 中心不透明度 → 邊緣 1
    mel.connect_material_expressions(base, '', lerp, 'A')
    one = expr(mat, unreal.MaterialExpressionConstant, -520, 200)
    one.set_editor_property('r', 1.0)
    mel.connect_material_expressions(one, '', lerp, 'B')
    mel.connect_material_expressions(fres, '', lerp, 'Alpha')
    mel.connect_material_property(lerp, '', unreal.MaterialProperty.MP_OPACITY)

    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    print('已建立：' + path)
    return mat

frame = build('M_MineFrame', 0.25, 2.0, 3.0)
fill = build('M_MineFill', 0.30, 1.5, 1.5)

reg = unreal.load_asset(REG)
if reg is None:
    raise RuntimeError('找不到特效登記表 ' + REG + '（先跑 make_effect_registry.py）')
effects = dict((str(k), v) for k, v in reg.get_editor_property('effects').items())
for eid, mat, note in (('mine_frame', frame, '採掘框：自製材質 M_MineFrame（scripts/make_mine_overlay_materials.py）'),
                       ('mine_progress', fill, '採掘進度色塊：自製材質 M_MineFill（scripts/make_mine_overlay_materials.py）')):
    e = effects.get(eid) or unreal.EffectEntry()
    e.set_editor_property('kind', unreal.EffectKind.MESH_MATERIAL)
    e.set_editor_property('material', mat)
    e.set_editor_property('source', unreal.EffectSource.AI_BUILT)
    e.set_editor_property('source_note', note)
    e.set_editor_property('batch', 1)
    e.set_editor_property('b_attach_to_owner', False)
    effects[eid] = e
reg.set_editor_property('effects', dict((unreal.Name(k), v) for k, v in effects.items()))
unreal.EditorAssetLibrary.save_asset(REG)
print('Result: 登記表已填 mine_frame、mine_progress（共 %d 列）' % len(effects))
