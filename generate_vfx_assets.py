"""
generate_vfx_assets.py — 以 Python 程式化建立「介面特效用的 UI 材質」（不需要在材質編輯器裡拖節點）

⚠️ 草稿：這支腳本是在沒有 UE5 的雲端環境寫的，**從未執行過**。函式與屬性名稱依據 UE Python API 的慣例，
   尚未逐一核對；第一次執行如果出現錯誤，請把 Output Log 的訊息貼回來修。

在 UE5 Editor 的 Output Log（Cmd 模式）執行：
    py "C:\\SkillCreatorUE5\\generate_vfx_assets.py"

效果（路徑 /Game/UI/VFX/）：
    M_UI_SoftGlow   柔光圈：中心亮、向外漸隱（參數：Tint 顏色、Intensity 強度、Falloff 衰減）
    M_UI_Ring       圓環：一圈細亮環（參數：Tint、Intensity、Radius 半徑、Width 寬度、Sharpness 銳利度）

用法：在 UMG 的 Image 上設定這個材質；用材質實例或 C++ 的 SetScalarParameterValue 調參數。
旋轉、縮放、淡入淡出等動畫由 C++ 控件（RenderTransform／tween）處理，不放在材質裡。

規則：
    - 已存在的資產跳過（保護手動改過的版本）；要重建請先在 Content Browser 刪掉該材質
    - 每個材質各自 try/except，一個失敗不影響其他
    - 結束時印出「建立／跳過／失敗」的總表
"""

import unreal

PACKAGE_PATH = "/Game/UI/VFX"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
RESULTS = []   # (名稱, 狀態, 訊息)


def new_material(name):
    """建立 UI 網域的半透明材質；回傳 (material, 狀態)。已存在則回傳 (None, 'skipped')。"""
    asset_path = "{}/{}".format(PACKAGE_PATH, name)
    if EAL.does_asset_exist(asset_path):
        return None, "skipped"
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, PACKAGE_PATH, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_USER_INTERFACE)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    return mat, "created"


def node(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar_param(mat, name, default, x, y):
    e = node(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", default)
    return e


def vector_param(mat, name, rgba, x, y):
    e = node(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(*rgba))
    return e


def link(a, b, b_input, a_output=""):
    MEL.connect_material_expressions(a, a_output, b, b_input)


def radial_distance(mat, x, y):
    """回傳「到中心的距離，已乘 2（邊緣 = 1）」的節點。"""
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, x, y)
    center = node(mat, unreal.MaterialExpressionConstant2Vector, x, y + 120)
    center.set_editor_property("r", 0.5)
    center.set_editor_property("g", 0.5)
    dist = node(mat, unreal.MaterialExpressionDistance, x + 200, y + 60)
    link(uv, dist, "A")
    link(center, dist, "B")
    two = node(mat, unreal.MaterialExpressionConstant, x + 200, y + 200)
    two.set_editor_property("r", 2.0)
    scaled = node(mat, unreal.MaterialExpressionMultiply, x + 400, y + 100)
    link(dist, scaled, "A")
    link(two, scaled, "B")
    return scaled


def finish(mat, color_expr, opacity_expr):
    MEL.connect_material_property(color_expr, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity_expr, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)


def build_soft_glow():
    mat, state = new_material("M_UI_SoftGlow")
    if state == "skipped":
        return state
    d = radial_distance(mat, -1400, 0)
    inv = node(mat, unreal.MaterialExpressionOneMinus, -900, 0)
    link(d, inv, "Input")
    sat = node(mat, unreal.MaterialExpressionSaturate, -700, 0)
    link(inv, sat, "Input")
    falloff = scalar_param(mat, "Falloff", 2.0, -900, 200)
    powr = node(mat, unreal.MaterialExpressionPower, -500, 0)
    link(sat, powr, "Base")
    link(falloff, powr, "Exponent")
    intensity = scalar_param(mat, "Intensity", 1.0, -500, 200)
    alpha = node(mat, unreal.MaterialExpressionMultiply, -300, 0)
    link(powr, alpha, "A")
    link(intensity, alpha, "B")
    tint = vector_param(mat, "Tint", (1.0, 0.85, 0.5, 1.0), -300, -200)
    color = node(mat, unreal.MaterialExpressionMultiply, -100, -100)
    link(tint, color, "A")
    link(alpha, color, "B")
    finish(mat, color, alpha)
    return state


def build_ring():
    mat, state = new_material("M_UI_Ring")
    if state == "skipped":
        return state
    d = radial_distance(mat, -1600, 0)
    radius = scalar_param(mat, "Radius", 0.8, -1100, 200)
    sub = node(mat, unreal.MaterialExpressionSubtract, -900, 0)
    link(d, sub, "A")
    link(radius, sub, "B")
    ab = node(mat, unreal.MaterialExpressionAbs, -700, 0)
    link(sub, ab, "Input")
    width = scalar_param(mat, "Width", 0.08, -700, 200)
    div = node(mat, unreal.MaterialExpressionDivide, -500, 0)
    link(ab, div, "A")
    link(width, div, "B")
    inv = node(mat, unreal.MaterialExpressionOneMinus, -300, 0)
    link(div, inv, "Input")
    sat = node(mat, unreal.MaterialExpressionSaturate, -100, 0)
    link(inv, sat, "Input")
    sharp = scalar_param(mat, "Sharpness", 1.5, -100, 200)
    powr = node(mat, unreal.MaterialExpressionPower, 100, 0)
    link(sat, powr, "Base")
    link(sharp, powr, "Exponent")
    intensity = scalar_param(mat, "Intensity", 1.0, 100, 200)
    alpha = node(mat, unreal.MaterialExpressionMultiply, 300, 0)
    link(powr, alpha, "A")
    link(intensity, alpha, "B")
    tint = vector_param(mat, "Tint", (1.0, 0.86, 0.51, 1.0), 300, -200)
    color = node(mat, unreal.MaterialExpressionMultiply, 500, -100)
    link(tint, color, "A")
    link(alpha, color, "B")
    finish(mat, color, alpha)
    return state


def main():
    for name, fn in (("M_UI_SoftGlow", build_soft_glow), ("M_UI_Ring", build_ring)):
        try:
            state = fn()
            RESULTS.append((name, state, ""))
        except Exception as ex:   # 單一材質失敗不影響其他
            RESULTS.append((name, "failed", repr(ex)))
    unreal.log("===== generate_vfx_assets.py 結果 =====")
    for name, state, msg in RESULTS:
        unreal.log("  {:<16} {:<8} {}".format(name, state, msg))
    if any(s == "failed" for _, s, _ in RESULTS):
        unreal.log_warning("有失敗項目：請把上面的訊息貼回給 Claude。")


main()
