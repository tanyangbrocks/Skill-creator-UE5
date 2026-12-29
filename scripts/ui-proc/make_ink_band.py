# 建立 M_UI_InkBand：橫跨整頁、會流動的橘色水墨雲帶（程式生成，不用貼圖；GPT 示意圖的橘色雲是整條橫跨的筆觸）。
# 以 scripts\run-editor-python.ps1 執行（commandlet，需 -Render）。
import unreal
NAME, FOLDER = 'M_UI_InkBand', '/Game/VFX'
CODE = r'''
#define H(p) frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453)
#define S(a) smoothstep(0.0, 1.0, a)
#define VN(p) lerp(lerp(H(floor(p)), H(floor(p) + float2(1,0)), S(frac(p).x)), lerp(H(floor(p) + float2(0,1)), H(floor(p) + float2(1,1)), S(frac(p).x)), S(frac(p).y))
float2 q = float2(UV.x * Aspect + Seed, UV.y);
float t = T * Speed;
float2 w = float2(VN(q * float2(1.3, 3.0) + float2(t * 0.15, 0.0)), VN(q * float2(1.7, 3.5) + float2(0.0, t * 0.10) + 7.0));
float spine = Base + 0.12 * sin(q.x * 1.1 + t * 0.25) + 0.06 * sin(q.x * 2.9 - t * 0.40) + (w.x - 0.5) * 0.14;
float thick = Thick * (0.75 + 0.35 * sin(q.x * 0.8 + 1.0 + t * 0.10) + 0.45 * VN(q * float2(2.0, 4.0) + t * 0.2));
float d = (UV.y - spine) / max(thick, 0.02);
float streak = VN(float2(q.x * 7.0 + t * 0.35, UV.y * 70.0));
float edge = 0.55 + (w.y - 0.5) * 0.45;
float body = 1.0 - smoothstep(edge, 1.0 + streak * 0.45, abs(d));
float lump = smoothstep(0.62, 0.9, VN(q * float2(1.1, 2.0) + float2(-t * 0.18, 3.0)));
body = saturate(body + lump * (1.0 - smoothstep(0.4, 1.3, abs(d))) * 0.6);
float core = exp(-d * d * 3.2);
float3 col = lerp(float3(0.50, 0.10, 0.55), float3(1.0, 0.42, 0.22), saturate(1.0 - abs(d) * 0.9));
col = lerp(col, float3(1.0, 0.88, 0.64), core * (0.35 + 0.65 * streak));
col *= 0.85 + 0.25 * sin(t * 0.9 + q.x * 1.7);
float ends = smoothstep(0.10, 0.30, UV.x) * (1.0 - smoothstep(0.70, 0.90, UV.x));   // 兩端淡出，銜接左右雲團的尾巴
float a = body * (0.55 + 0.45 * streak) * Opacity * ends;
return float4(col * Glow, saturate(a));
'''
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
path = FOLDER + '/' + NAME
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path)
    mel.delete_all_material_expressions(mat)
else:
    mat = at.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
cu = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, 400, 0)
uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -600, -100)
tm = mel.create_material_expression(mat, unreal.MaterialExpressionTime, -600, 50)
params = [('Aspect', 6.4), ('Seed', 0.0), ('Speed', 1.0), ('Base', 0.68), ('Thick', 0.07), ('Opacity', 0.95), ('Glow', 1.0)]
ins = [('UV', uv), ('T', tm)]
y = 200
for n, d in params:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d)
    ins.append((n, e))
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
except RuntimeError as ex: print('NOTE 未能立即編譯（無算繪器）：' + str(ex)[:60])
unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
print('Result: M_UI_InkBand 完成')
