# 重建 M_UI_RuyiFlow（加 UV 噪聲扭曲，雲形會翻捲變形）與 M_UI_MistFlow（上下緣淡出，避免橫帶接縫）。參數名稱沿用舊版，C++ 不用改。
import unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = '/Game/VFX'
NOISE = r'''
#define H(p) frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453)
#define S(a) smoothstep(0.0, 1.0, a)
#define VN(p) lerp(lerp(H(floor(p)), H(floor(p) + float2(1,0)), S(frac(p).x)), lerp(H(floor(p) + float2(0,1)), H(floor(p) + float2(1,1)), S(frac(p).x)), S(frac(p).y))
'''
RUYI = NOISE + r'''
float t = T * Speed;
float2 n = float2(VN(UV * float2(5.0, 3.0) + float2(t * 0.35, 0.0)), VN(UV * float2(5.0, 3.0) + float2(3.7, t * 0.30))) - 0.5;
float2 n2 = float2(VN(UV * float2(11.0, 7.0) + float2(-t * 0.5, 1.3)), VN(UV * float2(11.0, 7.0) + float2(8.1, -t * 0.45))) - 0.5;
float2 uv2 = UV + n * Warp + n2 * Warp * 0.45;
uv2.x += sin(UV.y * 5.0 + t * 0.8) * Warp * 0.35;
uv2 = saturate(uv2);
float4 tx = RuyiTex.Sample(RuyiTexSampler, uv2);
float lum = dot(tx.rgb, float3(0.3, 0.59, 0.11));
float pos = frac(t * 0.12);
float sweep = exp(-pow((UV.x + UV.y * 0.35 - pos * 1.6 + 0.2) / 0.09, 2.0));
float pulse = 0.85 + 0.15 * sin(t * 1.7);
float3 col = tx.rgb * pulse + sweep * (0.35 + lum) * Tint.rgb * Glow;
return float4(col, tx.a);
'''
MIST = r'''
float2 u1 = float2(UV.x * Tile + T * Speed * 0.020, UV.y);   // 垂直方向不重複取樣，否則橫帶貼圖在 v 方向換行會出現硬接縫
float2 u2 = float2(UV.x * Tile * 1.7 - T * Speed * 0.013 + 0.37, UV.y * 0.9 + 0.05);
float4 a = MistTex.Sample(MistTexSampler, u1);
float4 b = MistTex.Sample(MistTexSampler, u2);
float fade = smoothstep(0.0, 0.3, UV.y) * (1.0 - smoothstep(0.7, 1.0, UV.y));
float al = saturate(a.a * 0.75 + b.a * 0.55) * Opacity * fade;
float3 col = lerp(a.rgb, b.rgb, 0.5) * Tint.rgb;
return float4(col, al);
'''
def build(name, code, scalars, vectors, tex_name, tex_default):
    path = FOLDER + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path); mel.delete_all_material_expressions(mat)
    else:
        mat = at.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    cu = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, 400, 0)
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -600, -100)
    tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -600, 50)
    ins = [('UV', uv), ('T', tm)]
    y = 200
    for n, d in scalars:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
        e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
    for n, c in vectors:
        e = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, y); y += 100
        e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', unreal.LinearColor(c[0], c[1], c[2], 1.0)); ins.append((n, e))
    te = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y)
    te.set_editor_property('parameter_name', tex_name); te.set_editor_property('texture', unreal.load_asset(tex_default)); ins.append((tex_name, te))
    cu.set_editor_property('code', code)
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
build('M_UI_RuyiFlow', RUYI, [('Speed', 1.0), ('Glow', 1.2), ('Warp', 0.03)], [('Tint', (1.0, 0.8, 0.6))], 'RuyiTex', '/Game/UI/StyleA/Parts/A_corner_left_1_v1')
build('M_UI_MistFlow', MIST, [('Tile', 1.0), ('Speed', 1.0), ('Opacity', 0.8)], [('Tint', (1.0, 1.0, 1.0))], 'MistTex', '/Game/UI/StyleA/A_mist_v2')
print('Result: 流動材質重建完成')
