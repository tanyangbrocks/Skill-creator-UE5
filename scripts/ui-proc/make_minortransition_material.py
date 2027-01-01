# 建立 M_UI_MinorWipe（/Game/VFX）：小轉場「新內容沿前緣掃過」的遮罩材質，給 URetainerBox 當 EffectMaterial。
# 依 INTEGRATION.md §4：新 View 權重 R＝1−smoothstep(d−feather/2, d+feather/2, q)，q＝dot(p−clipCenter, N)。
# 參數（C++ UStyleAMinorTransitionWidget 逐幀設定）：Nx、Ny（前緣方向）、D（前緣距離 px）、Feather（px）、
#   SizeX／SizeY（retainer 區域 px）、OffX／OffY（retainer 左上相對特效區域 px）、PageW／PageH（特效區域 px）、Fade（降級淡換用，預設 1）。
# 貼圖參數名 Texture＝URetainerBox 預設的 TextureParameter。
import unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = '/Game/VFX'
NAME = 'M_UI_MinorWipe'
CODE = r'''
float2 p = float2(UV.x * SizeX + OffX - PageW * 0.5, UV.y * SizeY + OffY - PageH * 0.5);
float q = Nx * p.x + Ny * p.y;
float r = 1.0 - smoothstep(D - Feather * 0.5, D + Feather * 0.5, q);
float4 c = Texture.Sample(TextureSampler, UV);
return float4(c.rgb, c.a * r * Fade);
'''
path = FOLDER + '/' + NAME
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path); mel.delete_all_material_expressions(mat)
else:
    mat = at.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
cu = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, 400, 0)
uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -600, -100)
ins = [('UV', uv)]
y = 0
for n, d in [('Nx', 0.4061384661), ('Ny', 0.9138115486), ('D', -10000.0), ('Feather', 40.0), ('SizeX', 100.0), ('SizeY', 100.0),
             ('OffX', 0.0), ('OffY', 0.0), ('PageW', 100.0), ('PageH', 100.0), ('Fade', 1.0)]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
te = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y)
te.set_editor_property('parameter_name', 'Texture'); te.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture')); ins.append(('Texture', te))
cu.set_editor_property('code', CODE)
cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
cis = []
for n, _ in ins:
    ci = unreal.CustomInput(); ci.set_editor_property('input_name', n); cis.append(ci)
cu.set_editor_property('inputs', cis)
for n, e in ins:
    mel.connect_material_expressions(e, '', cu, n)
rgb = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 800, -80)
rgb.set_editor_property('r', True); rgb.set_editor_property('g', True); rgb.set_editor_property('b', True); rgb.set_editor_property('a', False)
al = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, 800, 120)
al.set_editor_property('r', False); al.set_editor_property('g', False); al.set_editor_property('b', False); al.set_editor_property('a', True)
mel.connect_material_expressions(cu, '', rgb, ''); mel.connect_material_expressions(cu, '', al, '')
mel.connect_material_property(rgb, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(al, '', unreal.MaterialProperty.MP_OPACITY)
try: mel.recompile_material(mat)
except RuntimeError as ex: print('NOTE 未能立即編譯：' + str(ex)[:120])
unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
print('Result: M_UI_MinorWipe 建立完成')
