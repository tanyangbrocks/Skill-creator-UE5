# M_UI_EdgeFade：圖片左右邊緣淡出（讓右捲頭的接頸與雲帶融合，不留硬切邊）。
import unreal
CODE = r'''
float4 c = FadeTex.Sample(FadeTexSampler, UV);
float a = c.a * smoothstep(0.0, max(FadeL, 0.001), UV.x) * (1.0 - smoothstep(1.0 - max(FadeR, 0.001), 1.0, UV.x));
return float4(c.rgb, a);
'''
NAME, FOLDER = 'M_UI_EdgeFade', '/Game/VFX'
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
path = FOLDER + '/' + NAME
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path); mel.delete_all_material_expressions(mat)
else:
    mat = at.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
cu = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, 400, 0)
uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -600, -100)
tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -600, 50)
ins = [('UV', uv), ('T', tm)]
y = 200
for n, d in [('FadeL', 0.25), ('FadeR', 0.0)]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
te = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y)
te.set_editor_property('parameter_name', 'FadeTex'); te.set_editor_property('texture', unreal.load_asset('/Game/UI/StyleA/Parts/A_rep_cloud_head_right_v1')); ins.append(('FadeTex', te))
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
except RuntimeError as ex: print('NOTE 未能立即編譯：' + str(ex)[:60])
unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
print('Result: M_UI_EdgeFade 完成')
