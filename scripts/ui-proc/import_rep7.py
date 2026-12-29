# 匯入 GPT「Style A 七個代表素材 v1」到 /Game/UI/StyleA/Parts，並建 M_UI_StripFlow（鏡射取樣＋UV 扭曲＋透明底噪清除）。
import unreal
SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/UI-A-representatives-01/assets/'
MAP = [('A01_cloud_body', 'A_rep_cloud_body_v1', 'ui'), ('A02_cloud_head_left', 'A_rep_cloud_head_left_v1', 'ui'),
       ('A03_mist_tile', 'A_rep_mist_tile_v1', 'ui'), ('A04_density_R8', 'A_rep_density_v1', 'data'),
       ('A05_ruyi_corner', 'A_rep_ruyi_corner_v1', 'ui'), ('A06_node_short', 'A_rep_node_short_v1', 'ui'),
       ('A07_button_primary', 'A_rep_button_primary_v1', 'ui')]
tasks = []
for s, d, k in MAP:
    t = unreal.AssetImportTask()
    t.filename = SRC + s + '.png'; t.destination_path = '/Game/UI/StyleA/Parts'; t.destination_name = d
    t.replace_existing = True; t.automated = True; t.save = False; tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for (s, d, k) in MAP:
    tex = unreal.load_asset('/Game/UI/StyleA/Parts/' + d)
    tex.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property('never_stream', True)
    if k == 'data':
        tex.set_editor_property('srgb', False)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)

CODE = r'''
float x = UV.x * Repeat + T * Speed * 0.02 + Phase;
float2 w = float2(sin(UV.y * 7.0 + T * 0.8) * WarpX, sin(UV.x * 9.0 + T * 0.7) * 0.5 + sin(UV.x * 23.0 - T * 1.1) * 0.5);
x += w.x;
float u = 1.0 - abs(frac(x * 0.5) * 2.0 - 1.0);
float v = clamp(UV.y + w.y * WarpY, 0.02, 0.98);
float4 c = StripTex.Sample(StripTexSampler, float2(u, v));
float a = smoothstep(8.0 / 255.0, 24.0 / 255.0, c.a) * c.a * Opacity;
return float4(c.rgb * Glow, saturate(a));
'''
NAME, FOLDER = 'M_UI_StripFlow', '/Game/VFX'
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
for n, d in [('Repeat', 1.0), ('Speed', 1.0), ('Phase', 0.0), ('WarpX', 0.01), ('WarpY', 0.03), ('Opacity', 1.0), ('Glow', 1.0)]:
    e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, y); y += 100
    e.set_editor_property('parameter_name', n); e.set_editor_property('default_value', d); ins.append((n, e))
te = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -600, y)
te.set_editor_property('parameter_name', 'StripTex'); te.set_editor_property('texture', unreal.load_asset('/Game/UI/StyleA/Parts/A_rep_cloud_body_v1')); ins.append(('StripTex', te))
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
print('Result: 代表素材匯入與 M_UI_StripFlow 完成')
