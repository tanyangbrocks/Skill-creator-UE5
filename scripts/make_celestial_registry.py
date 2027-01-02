"""
make_celestial_registry.py — 匯入天體素材並建立登記表（計畫 docs/plan-天體素材接線.md §三，第一步）。
做三件事（可重複執行）：
  1. 建立面片材質 /Game/Celestial/M_Celestial_Billboard（Unlit、半透明；參數 Tex 貼圖、Tint 顏色、Opacity 不透明度）。已存在就不覆蓋。
  2. 匯入 asset/inbox/gpt/SkillCreator_Celestial_Full_v1/CEL-1|2|3 的 PNG（63 張）到 /Game/Celestial/{Sun,Con,Moon}/，貼圖設定：sRGB、Clamp、不串流。
  3. 建立 /Game/Data/DA_CelestialTextures（UCelestialTextureRegistry），填 Id → 貼圖 與 BillboardMaterial。
Id 規則：CEL_SUN_sun_fire→Sun.fire、_glow→.Glow；CEL_CON_god_ruiyao_projection→Con.god_ruiyao.Projection、_stars→.Stars；
         CEL_MOON_waxing_crescent→Moon.waxing_crescent、ornaments→Moon.Ornaments、dark_sample→Moon.DarkSample。
先決條件：已編譯含 UCelestialTextureRegistry 的版本。執行：scripts\\run-editor-python.ps1 -Scripts scripts/make_celestial_registry.py -UProject <uproject>
（雲端寫成、未執行過；Python API 名稱沒有逐一在 UE 5.9 核對，失敗時看 Output Log）
"""
import unreal, os, glob

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, '..', 'asset', 'inbox', 'gpt', 'SkillCreator_Celestial_Full_v1'))
DEST = '/Game/Celestial'
MAT_NAME = 'M_Celestial_Billboard'
REG_DIR, REG_NAME = '/Game/Data', 'DA_CelestialTextures'
MEL = unreal.MaterialEditingLibrary


def log(m): unreal.log('[make_celestial_registry] ' + m)


def make_material():
    path = DEST + '/' + MAT_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = unreal.load_asset(path)
        if m is not None and MEL.get_num_material_expressions(m) > 0:
            log(MAT_NAME + ' 已存在，略過')
            return m
    unreal.EditorAssetLibrary.make_directory(DEST)
    mat = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(MAT_NAME, DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('two_sided', True)

    def ex(cls, x, y):
        e = MEL.create_material_expression(mat, cls, x, y)
        if e is None: raise RuntimeError('建節點失敗 ' + str(cls))
        return e

    def link(a, ao, b, bi):
        if not MEL.connect_material_expressions(a, ao, b, bi): raise RuntimeError('連線失敗 %s→%s' % (ao, bi))

    tex = ex(unreal.MaterialExpressionTextureSampleParameter2D, -900, 0); tex.set_editor_property('parameter_name', 'Tex')
    tint = ex(unreal.MaterialExpressionVectorParameter, -900, 250); tint.set_editor_property('parameter_name', 'Tint')
    tint.set_editor_property('default_value', unreal.LinearColor(1, 1, 1, 1))
    opa = ex(unreal.MaterialExpressionScalarParameter, -900, 450); opa.set_editor_property('parameter_name', 'Opacity')
    opa.set_editor_property('default_value', 1.0)
    rgb_tint = ex(unreal.MaterialExpressionMultiply, -500, 100); link(tex, 'RGB', rgb_tint, 'A'); link(tint, '', rgb_tint, 'B')
    emissive = ex(unreal.MaterialExpressionMultiply, -250, 100); link(rgb_tint, '', emissive, 'A'); link(opa, '', emissive, 'B')
    alpha = ex(unreal.MaterialExpressionMultiply, -250, 350); link(tex, 'A', alpha, 'A'); link(opa, '', alpha, 'B')
    if not MEL.connect_material_property(emissive, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR): raise RuntimeError('接 Emissive 失敗')
    if not MEL.connect_material_property(alpha, '', unreal.MaterialProperty.MP_OPACITY): raise RuntimeError('接 Opacity 失敗')
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log('已建立 ' + path)
    return mat


def id_of(stem):
    """CEL_xxx 檔名（不含副檔名）→ (子資料夾, 登記表 Id)"""
    if stem.startswith('CEL_SUN_sun_'):
        r = stem[len('CEL_SUN_sun_'):]
        return 'Sun', 'Sun.' + (r[:-5] + '.Glow' if r.endswith('_glow') else r)
    if stem.startswith('CEL_CON_'):
        r = stem[len('CEL_CON_'):]
        for suf, tag in (('_projection', '.Projection'), ('_stars', '.Stars')):
            if r.endswith(suf): return 'Con', 'Con.' + r[:-len(suf)] + tag
        return 'Con', 'Con.' + r
    if stem.startswith('CEL_MOON_'):
        r = stem[len('CEL_MOON_'):]
        return 'Moon', 'Moon.' + {'ornaments': 'Ornaments', 'dark_sample': 'DarkSample'}.get(r, r)
    return None, None


def import_textures():
    tasks, ids = [], {}
    for sub in ('CEL-1', 'CEL-2', 'CEL-3'):
        for f in sorted(glob.glob(os.path.join(SRC, sub, '*.png'))):
            stem = os.path.basename(f)[:-4]
            folder, rid = id_of(stem)
            if not rid: continue
            t = unreal.AssetImportTask()
            t.filename = f; t.destination_path = DEST + '/' + folder; t.destination_name = stem
            t.replace_existing = True; t.automated = True; t.save = False
            tasks.append(t); ids[DEST + '/' + folder + '/' + stem] = rid
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    out = {}
    for path, rid in ids.items():
        tex = unreal.load_asset(path)
        if not isinstance(tex, unreal.Texture2D):
            unreal.log_warning('[make_celestial_registry] 匯入失敗 ' + path); continue
        tex.set_editor_property('srgb', True)
        tex.set_editor_property('address_x', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('address_y', unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property('never_stream', True)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        out[unreal.Name(rid)] = tex
    log('匯入 %d／%d 張（預期 63）' % (len(out), len(tasks)))
    return out


def make_registry(mat, textures):
    cls = getattr(unreal, 'CelestialTextureRegistry', None)
    if cls is None: raise RuntimeError('找不到 UCelestialTextureRegistry（先編譯含它的版本）')
    path = REG_DIR + '/' + REG_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        reg = unreal.load_asset(path)
    else:
        f = unreal.DataAssetFactory(); f.set_editor_property('data_asset_class', cls)
        reg = unreal.AssetToolsHelpers.get_asset_tools().create_asset(REG_NAME, REG_DIR, cls, f)
    reg.set_editor_property('textures', textures)
    reg.set_editor_property('billboard_material', mat)
    unreal.EditorAssetLibrary.save_loaded_asset(reg)
    log('登記表 %s：%d 筆貼圖' % (path, len(textures)))


try:
    m = make_material()
    t = import_textures()
    make_registry(m, t)
except Exception as e:  # noqa: BLE001
    unreal.log_error('[make_celestial_registry] 失敗：' + str(e))
    raise
