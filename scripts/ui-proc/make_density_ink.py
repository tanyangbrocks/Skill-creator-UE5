# M_UI_DensityInk：用 GPT A04 灰階密度圖（讀 R）當遮罩，由材質上色（紫→洋紅→橘）、雜訊擾動邊緣、鏡射流動。
import unreal
NAME, FOLDER = 'M_UI_DensityInk', '/Game/VFX'
CODE = r'''
float x = UV.x * Repeat + T * Speed * 0.02;
float wob = sin(UV.x * 11.0 + T * 0.9) * 0.5 + sin(UV.x * 27.0 - T * 1.3) * 0.5;
x += sin(UV.y * 8.0 + T * 0.7) * WarpX;
float u = 1.0 - abs(frac(x * 0.5) * 2.0 - 1.0);
float v = clamp(UV.y + wob * WarpY, 0.02, 0.98);
float d = DensTex.Sample(DensTexSampler, float2(u, v)).r;
float d2 = DensTex.Sample(DensTexSampler, float2(1.0 - u, v)).r;
float m = lerp(d, d2, 0.35 + 0.15 * sin(T * 0.4));
float a = smoothstep(Lo, Hi, m + wob * 0.04) * Opacity;
float3 col = lerp(float3(0.36, 0.14, 0.65), float3(0.95, 0.22, 0.62), smoothstep(0.15, 0.55, m));
col = lerp(col, float3(1.0, 0.62, 0.30), smoothstep(0.55, 0.9, m));
return float4(col * Glow, saturate(a));
'''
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
for n, d in [('Repeat', 1.0), ('Speed', 1.0), ('WarpX', 0.01), ('WarpY', 0.04), ('Lo', 0.08), ('Hi', 0.35), ('Opacity', 1.0), ('Glow', 1.0)]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
te = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y)
te.set_editor_property('parameter_name', 'DensTex'); te.set_editor_property('texture', unreal.load_asset('/Game/UI/StyleA/Parts/A_rep_density_v1')); ins.append(('DensTex', te))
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
print('Result: M_UI_DensityInk 完成')
