# make_ui_glow_material.py — 用 Python 在 UE 內建立「柔光圈」UI 材質（實驗：驗證 AI 能不能程式化建材質）
#
# 產出：/Game/VFX/M_UI_SoftGlow
#   - 材質網域 User Interface、半透明混合
#   - 放射狀柔光：中心最亮、往邊緣淡出（Falloff 控制衰減快慢）
#   - 參數：GlowColor（顏色）、Intensity（亮度）、Falloff（衰減指數）
#
# 執行方式（二選一）：
#   1. 開 Editor → Output Log → 左下輸入欄切到 Cmd →
#        py "C:\SkillCreatorUE5\_split\scripts\make_ui_glow_material.py"
#   2. 不開 Editor：
#        UnrealEditor-Cmd.exe <uproject> -ExecCmds="py <本檔完整路徑>; Quit" -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput
#
# ⚠️ 這支腳本在雲端寫成、從沒執行過。Python API 的屬性與函式名稱（MaterialEditingLibrary、
#    MaterialDomain.MD_UI 等）是依記憶撰寫，沒有逐一核對；失敗時請把 Output Log 的紅字貼回來。
# 已存在的資產不會覆蓋（與 generate_placeholders.py 相同的規則）。

import unreal

PACKAGE_PATH = "/Game/VFX"
ASSET_NAME = "M_UI_SoftGlow"
FULL_PATH = f"{PACKAGE_PATH}/{ASSET_NAME}"

MEL = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log(f"[make_ui_glow_material] {msg}")


def fail(msg):
    unreal.log_error(f"[make_ui_glow_material] 失敗：{msg}")


def new_expr(mat, cls, x, y):
    """建立一個材質節點，座標單位為編輯器格子（每格約 16 像素）。"""
    expr = MEL.create_material_expression(mat, cls, x, y)
    if expr is None:
        raise RuntimeError(f"create_material_expression 回傳 None：{cls}")
    return expr


def link(src, dst, dst_input, src_output=""):
    """把 src 的輸出接到 dst 的輸入腳。"""
    ok = MEL.connect_material_expressions(src, src_output, dst, dst_input)
    if not ok:
        raise RuntimeError(f"連線失敗：{src.get_class().get_name()} -> {dst.get_class().get_name()}.{dst_input}")


def build():
    mat = None
    if unreal.EditorAssetLibrary.does_asset_exist(FULL_PATH):
        existing = unreal.EditorAssetLibrary.load_asset(FULL_PATH)
        # 上次執行中途失敗會留下沒有任何節點的半成品，這種才接著做；有節點的視為已完成，不覆蓋
        if existing is not None and unreal.MaterialEditingLibrary.get_num_material_expressions(existing) == 0:
            mat = existing
            log(f"{FULL_PATH} 是沒有節點的半成品，接著完成它")
        else:
            log(f"{FULL_PATH} 已存在，略過（不覆蓋）")
            return

    if mat is None:
        unreal.EditorAssetLibrary.make_directory(PACKAGE_PATH)
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = tools.create_asset(ASSET_NAME, PACKAGE_PATH, unreal.Material, unreal.MaterialFactoryNew())
        if mat is None:
            fail("create_asset 回傳 None（路徑或工廠有誤）")
            return
        log(f"已建立資產 {FULL_PATH}")

    # 材質網域與混合模式
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    # 節點：d = Distance(UV, 中心) * 2 ；a = saturate(1 - d) ^ Falloff ；
    #       Emissive = GlowColor * Intensity * a ；Opacity = a
    uv = new_expr(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 0)

    center = new_expr(mat, unreal.MaterialExpressionConstant2Vector, -1400, 200)
    center.set_editor_property("r", 0.5)
    center.set_editor_property("g", 0.5)

    dist = new_expr(mat, unreal.MaterialExpressionDistance, -1150, 100)
    link(uv, dist, "A")
    link(center, dist, "B")

    two = new_expr(mat, unreal.MaterialExpressionConstant, -1150, 300)
    two.set_editor_property("r", 2.0)
    d2 = new_expr(mat, unreal.MaterialExpressionMultiply, -900, 150)
    link(dist, d2, "A")
    link(two, d2, "B")

    one_minus = new_expr(mat, unreal.MaterialExpressionOneMinus, -650, 150)
    link(d2, one_minus, "Input")

    sat = new_expr(mat, unreal.MaterialExpressionSaturate, -400, 150)
    link(one_minus, sat, "Input")

    falloff = new_expr(mat, unreal.MaterialExpressionScalarParameter, -650, 330)
    falloff.set_editor_property("parameter_name", "Falloff")
    falloff.set_editor_property("default_value", 2.0)

    alpha = new_expr(mat, unreal.MaterialExpressionPower, -150, 200)
    link(sat, alpha, "Base")
    link(falloff, alpha, "Exponent")

    color = new_expr(mat, unreal.MaterialExpressionVectorParameter, -400, -150)
    color.set_editor_property("parameter_name", "GlowColor")
    color.set_editor_property("default_value", unreal.LinearColor(0.4, 0.8, 1.0, 1.0))

    intensity = new_expr(mat, unreal.MaterialExpressionScalarParameter, -400, 20)
    intensity.set_editor_property("parameter_name", "Intensity")
    intensity.set_editor_property("default_value", 3.0)

    color_x_int = new_expr(mat, unreal.MaterialExpressionMultiply, -150, -80)
    link(color, color_x_int, "A")
    link(intensity, color_x_int, "B")

    emissive = new_expr(mat, unreal.MaterialExpressionMultiply, 100, 20)
    link(color_x_int, emissive, "A")
    link(alpha, emissive, "B")

    # 接到材質輸出腳位
    if not MEL.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("接 Emissive Color 失敗")
    if not MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("接 Opacity 失敗")

    MEL.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat):
        fail("存檔失敗（資產已建立但沒存到硬碟）")
        return
    log(f"完成並存檔：{FULL_PATH}")


try:
    build()
except Exception as e:  # noqa: BLE001 — 這裡要把任何錯誤都印進 Output Log
    fail(str(e))
    raise
