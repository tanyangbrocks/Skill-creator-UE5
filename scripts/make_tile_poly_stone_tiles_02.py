# Poly Haven stone_tiles_02（縮 1K）→ /Game/Terrain/Poly，建 M_TileTex_StoneTiles02 並指向 DA_TileMaterialRegistry 的 Stone_Cobble(1)；並把原磚牆材質 M_TileTex_StoneCobble 改接 Ancient_Stone(35)。
# 方塊世界的面皆與軸對齊：每個像素只取一個投影軸（不混三向），底色／ARM／法線各 1 次取樣，共 3 次。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/terrain-poly/stone_tiles_02/'
TP = '/Game/Terrain/Poly'
MP = '/Game/Terrain/Materials'
REG = '/Game/Data/DA_TileMaterialRegistry'
SCALE_CM = 200.0
FILES = {'BaseColor': (True, 'T_StoneTiles02_BaseColor_1k'), 'ARM': (False, 'T_StoneTiles02_ARM_1k'), 'Normal': (False, 'T_StoneTiles02_Normal_1k')}

tasks = []
for k, (srgb, base) in FILES.items():
    t = unreal.AssetImportTask()
    t.filename = SRC + base + '.png'; t.destination_path = TP
    t.destination_name = base.replace('_1k', ''); t.replace_existing = True; t.automated = True; t.save = False
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for t, (k, (srgb, base)) in zip(tasks, FILES.items()):
    tex = unreal.load_asset('%s/%s' % (TP, base.replace('_1k', '')))
    tex.set_editor_property('srgb', srgb)
    if k == 'Normal':
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif k == 'ARM':
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property('address_x', unreal.TextureAddress.TA_WRAP)
    tex.set_editor_property('address_y', unreal.TextureAddress.TA_WRAP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)

AXIS = r'''
float3 an = abs(Nrm);
float2 uv = (an.z >= an.x && an.z >= an.y) ? Pos.xy : ((an.y >= an.x) ? Pos.xz : Pos.yz);
uv = uv / Scale;
'''
COL = AXIS + 'return T.Sample(TSampler, uv).rgb;'
NRM = AXIS + r'''
float3 s = T.Sample(TSampler, uv).rgb * 2.0 - 1.0;
if (an.z >= an.x && an.z >= an.y) return float3(s.x, s.y, s.z * sign(Nrm.z));
if (an.y >= an.x) return float3(s.x, s.z * sign(Nrm.y), s.y);
return float3(s.z * sign(Nrm.x), s.x, s.y);
'''
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
full = MP + '/M_TileTex_StoneTiles02'
if unreal.EditorAssetLibrary.does_asset_exist(full):
    mat = unreal.load_asset(full)
    unreal.log('[TileTex] M_TileTex_StoneTiles02 已存在，沿用')
else:
    mat = at.create_asset('M_TileTex_StoneTiles02', MP, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('tangent_space_normal', False)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, -300)
    nv = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -900, -150)
    sc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -900, 0)
    sc.set_editor_property('r', SCALE_CM)
    def node(code, texname, y):
        c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -400, y)
        c.set_editor_property('code', code)
        c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        ins = []
        for nm in ('Pos', 'Nrm', 'Scale', 'T'):
            ci = unreal.CustomInput(); ci.set_editor_property('input_name', nm); ins.append(ci)
        c.set_editor_property('inputs', ins)
        to = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -900, y + 200)
        to.set_editor_property('texture', unreal.load_asset('%s/%s' % (TP, texname)))
        mel.connect_material_expressions(wp, '', c, 'Pos'); mel.connect_material_expressions(nv, '', c, 'Nrm')
        mel.connect_material_expressions(sc, '', c, 'Scale'); mel.connect_material_expressions(to, '', c, 'T')
        return c
    cc = node(COL, 'T_StoneTiles02_BaseColor', 0)
    ca = node(COL, 'T_StoneTiles02_ARM', 400)
    cn = node(NRM, 'T_StoneTiles02_Normal', 800)
    mel.connect_material_property(cc, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(cn, '', unreal.MaterialProperty.MP_NORMAL)
    for ch, prop in (('R', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION), ('G', unreal.MaterialProperty.MP_ROUGHNESS), ('B', unreal.MaterialProperty.MP_METALLIC)):
        m = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 0, 400)
        m.set_editor_property('r', ch == 'R'); m.set_editor_property('g', ch == 'G'); m.set_editor_property('b', ch == 'B')
        mel.connect_material_expressions(ca, '', m, '')
        mel.connect_material_property(m, '', prop)
    try: mel.recompile_material(mat)
    except RuntimeError as ex: print('NOTE 未能立即編譯：' + str(ex)[:80])
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)

reg = unreal.load_asset(REG)
entries = list(reg.get_editor_property('entries'))
while len(entries) <= 35:
    entries.append(type(entries[0])())
e = entries[1]
e.set_editor_property('surface_material', mat)
entries[1] = e
old = unreal.load_asset(MP + '/M_TileTex_StoneCobble')
e35 = entries[35]
e35.set_editor_property('surface_material', old)
entries[35] = e35
reg.set_editor_property('entries', entries)
unreal.EditorAssetLibrary.save_asset(REG, only_if_is_dirty=False)
unreal.log('[TileTex] Result: Stone_Cobble 已指向 M_TileTex_StoneTiles02')

