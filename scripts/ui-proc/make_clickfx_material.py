# 建立 M_UI_ClickInk（/Game/VFX）：點擊特效三道筆絲的「進度遮罩顯露＋回捲位移」材質。
# 依 StyleA-click-v1 的 renderer.js revealed()：先位移（dx=Warp*sin(pi*v)*v，單位＝貼圖 px），
# 再以進度遮罩 R 與 valid(A) 算 alpha＝c.a×valid×clamp((Reveal−R+.035)/.07)；Reveal≥.999 直接完整。
# 參數：InkTex、MaskTex（貼圖）；Reveal、WarpPx、Alpha、TexW（標量）。C++ 端 UStyleAClickFXWidget 用 MID 逐幀設定。
import unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = '/Game/VFX'
NAME = 'M_UI_ClickInk'
CODE = r'''
float2 uv2 = UV;
uv2.x -= Warp * sin(3.14159265 * UV.y) * UV.y / max(TexW, 1.0);
if (uv2.x < 0.0 || uv2.x > 1.0) return float4(0, 0, 0, 0);
float4 c = InkTex.Sample(InkTexSampler, uv2);
float4 m = MaskTex.Sample(MaskTexSampler, uv2);
float rev = (Reveal >= 0.999) ? 1.0 : saturate((Reveal - m.r + 0.035) / 0.07);
return float4(c.rgb, c.a * m.a * rev * Alpha);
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
for n, d in [('Reveal', 1.0), ('Warp', 0.0), ('Alpha', 1.0), ('TexW', 768.0)]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
for n, tp in [('InkTex', '/Game/UI/StyleA/Parts/A_clickfx_C04_color_ink'), ('MaskTex', '/Game/UI/StyleA/Parts/A_clickfx_C04_color_ink_progress')]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('texture', unreal.load_asset(tp)); ins.append((n, e))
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
print('Result: M_UI_ClickInk 建立完成')
