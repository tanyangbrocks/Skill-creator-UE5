# 地形 Style A 貼圖（GPT 第 9 批）→ 匯入 /Game/Terrain/Tex，建三平面投影材質 M_TileTex_Grass／Dirt_Dry／Sand，
# 並把 DA_TileMaterialRegistry 的 Grass／Dirt_Dry／Sand 三格改指向它們（岩石與 Stone_Cobble 的對應未定，不接）。
# 執行：scripts\run-editor-python.ps1 scripts\make_tile_tex_materials.py -Render
import unreal

SRC = 'C:/SkillCreatorUE5/_main59/asset/inbox/gpt/Terrain-A-9/asset/inbox/gpt/terrain-style-a-01/'
TEX_PATH = '/Game/Terrain/Tex'
MAT_PATH = '/Game/Terrain/Materials'
REGISTRY = '/Game/Data/DA_TileMaterialRegistry'
# (材質名, EMaterialType 值, 貼圖資料夾, 檔名前綴, 張數)
SETS = [
    ('M_TileTex_Dirt_Dry', 2, 'Dirt_Dry', 'T_Dirt_Dry_A_%02d_BaseColor_v1', 2),
    ('M_TileTex_Grass',    3, 'Grass',    'T_Grass_A_%02d_BaseColor_v1',    3),
    ('M_TileTex_Sand',     4, 'Sand',     'T_Sand_A_%02d_BaseColor_v1',     2),
]
SCALE_CM = 100.0   # 一張貼圖 ≈ 1 公尺（GPT 提示詞的視覺尺度，實際待 PIE 驗證）

CODE = r'''
float3 p = Pos / Scale;
float3 w = pow(abs(Nrm), 4.0);
w = w / (w.x + w.y + w.z + 0.0001);
float3 a = T0.Sample(T0Sampler, p.xy).rgb * w.z + T0.Sample(T0Sampler, p.xz).rgb * w.y + T0.Sample(T0Sampler, p.yz).rgb * w.x;
float3 pb = p * 0.73 + float3(0.31, 0.57, 0.11);
float3 b = T1.Sample(T1Sampler, pb.xy).rgb * w.z + T1.Sample(T1Sampler, pb.xz).rgb * w.y + T1.Sample(T1Sampler, pb.yz).rgb * w.x;
float3 pc = p * 1.37 + float3(0.77, 0.23, 0.49);
float3 c = T2.Sample(T2Sampler, pc.xy).rgb * w.z + T2.Sample(T2Sampler, pc.xz).rgb * w.y + T2.Sample(T2Sampler, pc.yz).rgb * w.x;
// 低頻值噪聲（約 4 倍貼圖尺度）決定三張變體的混合，打散重複感
float2 q = (Pos.xy + Pos.z * 0.37) / (Scale * 4.0);
float2 i = floor(q); float2 f = frac(q); f = f * f * (3.0 - 2.0 * f);
float h00 = frac(sin(dot(i, float2(127.1, 311.7))) * 43758.5453);
float h10 = frac(sin(dot(i + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
float h01 = frac(sin(dot(i + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
float h11 = frac(sin(dot(i + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
float n = lerp(lerp(h00, h10, f.x), lerp(h01, h11, f.x), f.y);
float3 col = (n < 0.5) ? lerp(a, b, smoothstep(0.0, 0.5, n)) : lerp(b, c, smoothstep(0.5, 1.0, n));
return col;
'''

# 1) 匯入貼圖
tasks = []
for mname, mtype, folder, pat, cnt in SETS:
    for k in range(1, cnt + 1):
        base = pat % k
        t = unreal.AssetImportTask()
        t.filename = SRC + folder + '/' + base + '.png'
        t.destination_path = TEX_PATH
        t.destination_name = base.replace('_BaseColor_v1', '')
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for t in tasks:
    for p in t.imported_object_paths:
        tex = unreal.load_asset(p)
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property('srgb', True)
            tex.set_editor_property('address_x', unreal.TextureAddress.TA_WRAP)
            tex.set_editor_property('address_y', unreal.TextureAddress.TA_WRAP)
            unreal.EditorAssetLibrary.save_loaded_asset(tex)

mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

def tex_obj(mat, name, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObject, -700, y)
    e.set_editor_property('texture', unreal.load_asset('%s/%s' % (TEX_PATH, name)))
    return e

def make(mname, texnames):
    full = '%s/%s' % (MAT_PATH, mname)
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.log('[TileTex] %s 已存在，直接沿用（要重建請先自行處理舊資產）' % mname)
        return unreal.load_asset(full)
    mat = at.create_asset(mname, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
    c = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -200, 0)
    c.set_editor_property('code', CODE)
    c.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    ins = []
    for nm in ('Pos', 'Nrm', 'Scale', 'T0', 'T1', 'T2'):
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', nm)
        ins.append(ci)
    c.set_editor_property('inputs', ins)
    wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -700, -300)
    nrm = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -700, -150)
    sc = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, -20)
    sc.set_editor_property('r', SCALE_CM)
    mel.connect_material_expressions(wp, '', c, 'Pos')
    mel.connect_material_expressions(nrm, '', c, 'Nrm')
    mel.connect_material_expressions(sc, '', c, 'Scale')
    for idx, nm in enumerate(('T0', 'T1', 'T2')):
        to = tex_obj(mat, texnames[idx % len(texnames)], 120 + idx * 160)
        mel.connect_material_expressions(to, '', c, nm)
    mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
    try:
        mel.recompile_material(mat)
    except RuntimeError as ex:
        print('NOTE ' + mname + ' 未能立即編譯：' + str(ex)[:80])
    unreal.EditorAssetLibrary.save_asset(full, only_if_is_dirty=False)
    return mat

made = {}
for mname, mtype, folder, pat, cnt in SETS:
    names = [(pat % k).replace('_BaseColor_v1', '') for k in range(1, cnt + 1)]
    made[mtype] = make(mname, names)
    unreal.log('[TileTex] 建立 %s' % mname)

# 2) 登記表
reg = unreal.load_asset(REGISTRY)
entries = list(reg.get_editor_property('entries'))
for mtype, mat in made.items():
    e = entries[mtype]
    e.set_editor_property('surface_material', mat)
    entries[mtype] = e
reg.set_editor_property('entries', entries)
unreal.EditorAssetLibrary.save_asset(REGISTRY, only_if_is_dirty=False)
unreal.log('[TileTex] Result: 已改 %d 格登記表' % len(made))
