# make_ui_materials.py — 程式化建立技能面板用的 UI 材質（重現網頁原型的 box-shadow／blur／conic-gradient／inset 質感）
#
# 產出（皆 User Interface 網域、半透明；用 Custom HLSL 節點做圓角距離場，Slate 端用 UMaterialInstanceDynamic 設參數）：
#   /Game/VFX/M_UI_RoundGlow  圓角矩形外光暈（原型 .gl 的 filter:blur、box-shadow 外暈）
#       參數：GlowColor, Intensity, SizeX, SizeY（控制項像素大小）, Radius（圓角）, Inset（形狀離邊界多少 px）, Blur（柔邊 px）, InsideAlpha（形狀內部要不要填：0 只有外暈）
#   /Game/VFX/M_UI_Halo       旋轉錐形光環（原型 .halo：conic-gradient(from var(--ang), transparent 0 58%, g .35 74%, 白 .95 92%, transparent 100%)）
#       參數：GlowColor, Angle（0~1 圈數，Slate 端每幀遞增）, SizeX, SizeY, Radius, Width（環寬 px）
#   /Game/VFX/M_UI_InnerShadow 圓角矩形內凹陰影＋上緣高光（原型 box-shadow: inset 0 1px 0 rgba(255,255,255,.35), inset 0 -2px 4px rgba(60,0,0,.45)）
#       參數：ShadeColor, LightColor, SizeX, SizeY, Radius, Depth（陰影寬 px）, Offset（陰影垂直偏移 px，正＝下緣暗）
#
# 執行：UnrealEditor-Cmd.exe <uproject> -ExecCmds="py <本檔完整路徑>; Quit" -unattended -nosplash -NoSound -stdout -FullStdOutLogOutput
#   或 Editor 內 Output Log → Cmd → py "<本檔完整路徑>"
# 重跑時會清空既有材質的節點並重建（更新 HLSL 或參數用）。

import unreal

PKG = "/Game/VFX"
MEL = unreal.MaterialEditingLibrary

SDF = """
float2 hs = float2(SizeX, SizeY) * 0.5;
float2 p = (UV - 0.5) * float2(SizeX, SizeY);
float r = min(Radius, min(hs.x, hs.y));
"""


def log(m):
    unreal.log(f"[make_ui_materials] {m}")


def new_expr(mat, cls, x, y):
    e = MEL.create_material_expression(mat, cls, x, y)
    if e is None:
        raise RuntimeError(f"建節點失敗：{cls}")
    return e


def link(src, dst, pin, out=""):
    if not MEL.connect_material_expressions(src, out, dst, pin):
        raise RuntimeError(f"連線失敗 -> {dst.get_class().get_name()}.{pin}")


def scalar(mat, name, val, x, y):
    e = new_expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", val)
    return e


def vec(mat, name, rgba, x, y):
    e = new_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(*rgba))
    return e


def custom(mat, code, input_names, x, y):
    c = new_expr(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ins = []
    for n in input_names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def mask(mat, src, r, g, b, a, x, y):
    m = new_expr(mat, unreal.MaterialExpressionComponentMask, x, y)
    m.set_editor_property("r", r)
    m.set_editor_property("g", g)
    m.set_editor_property("b", b)
    m.set_editor_property("a", a)
    link(src, m, "Input")
    return m


def make_asset(name):
    path = f"{PKG}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        ex = unreal.EditorAssetLibrary.load_asset(path)
        if ex is None:
            raise RuntimeError(f"載入失敗：{path}")
        MEL.delete_all_material_expressions(ex)   # 清空節點後重建（重跑腳本即更新材質，不刪檔）
        mat = ex
    else:
        unreal.EditorAssetLibrary.make_directory(PKG)
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, PKG, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    return mat


def finish(mat, name):
    MEL.recompile_material(mat)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mat):
        raise RuntimeError(f"存檔失敗：{name}")
    log(f"完成：{PKG}/{name}")


def build_with(mat, params, code, rgb_expr_from, alpha_note):
    """params：[(輸入名, 節點)]；code 回傳 float4(rgb, a)。"""
    uv = new_expr(mat, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    names = ["UV"] + [n for n, _ in params]
    c = custom(mat, SDF + code, names, -600, 0)
    link(uv, c, "UV")
    for n, e in params:
        link(e, c, n)
    rgb = mask(mat, c, True, True, True, False, -300, -60)
    a = mask(mat, c, False, False, False, True, -300, 100)
    if not MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("接 Emissive 失敗")
    if not MEL.connect_material_property(a, "", unreal.MaterialProperty.MP_OPACITY):
        raise RuntimeError("接 Opacity 失敗")


def round_glow():
    mat = make_asset("M_UI_RoundGlow")
    if mat is None:
        return
    code = """
float2 q = abs(p) - (hs - Inset) + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;     // 形狀有號距離（<0 在形狀內）
float outer = exp(-max(d, 0.0) / max(Blur, 0.5) * 2.2);          // 外側指數衰減（近似高斯模糊）
float a = (d <= 0.0 ? max(InsideAlpha, outer) : outer) * Intensity;
a = saturate(a);
return float4(GlowColor.rgb, a);
"""
    P = [
        ("GlowColor", vec(mat, "GlowColor", (1.0, 0.85, 0.4, 1.0), -1500, -300)),
        ("Intensity", scalar(mat, "Intensity", 0.8, -1500, -180)),
        ("SizeX", scalar(mat, "SizeX", 200.0, -1500, 200)),
        ("SizeY", scalar(mat, "SizeY", 100.0, -1500, 280)),
        ("Radius", scalar(mat, "Radius", 14.0, -1500, 360)),
        ("Inset", scalar(mat, "Inset", 20.0, -1500, 440)),
        ("Blur", scalar(mat, "Blur", 14.0, -1500, 520)),
        ("InsideAlpha", scalar(mat, "InsideAlpha", 0.0, -1500, 600)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_RoundGlow")


def halo():
    mat = make_asset("M_UI_Halo")
    if mat is None:
        return
    # CSS：transparent 0 58%, rgba(g,.35) 74%, rgba(255,244,205,.95) 92%, transparent 100%（from Angle）
    code = """
float2 q = abs(p) - hs + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float ring = saturate(0.5 - d) * saturate(d + Width + 0.5);       // 外緣到內 Width px 的環
float t = frac(atan2(p.x, -p.y) / 6.2831853 + 1.0 - Angle);       // 從正上方順時針，0~1
float3 head = float3(1.0, 0.957, 0.804);
float a = 0.0;
float3 col = GlowColor.rgb;
if (t >= 0.58 && t < 0.74) { a = 0.35 * (t - 0.58) / 0.16; }
else if (t >= 0.74 && t < 0.92) { float k = (t - 0.74) / 0.18; a = lerp(0.35, 0.95, k); col = lerp(GlowColor.rgb, head, k); }
else if (t >= 0.92) { float k = (t - 0.92) / 0.08; a = 0.95 * (1.0 - k); col = head; }
return float4(col, a * ring);
"""
    P = [
        ("GlowColor", vec(mat, "GlowColor", (0.5, 0.8, 1.0, 1.0), -1500, -300)),
        ("Angle", scalar(mat, "Angle", 0.0, -1500, -180)),
        ("SizeX", scalar(mat, "SizeX", 200.0, -1500, 200)),
        ("SizeY", scalar(mat, "SizeY", 100.0, -1500, 280)),
        ("Radius", scalar(mat, "Radius", 21.0, -1500, 360)),
        ("Width", scalar(mat, "Width", 3.0, -1500, 440)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_Halo")


def inner_shadow():
    mat = make_asset("M_UI_InnerShadow")
    if mat is None:
        return
    code = """
float2 q = abs(p) - hs + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float inside = saturate(0.5 - d);
// 往下偏移 Offset 的同形狀：其外側（形狀內靠上或靠下的邊緣帶）就是內凹陰影
float2 p2 = p - float2(0.0, Offset);
float2 q2 = abs(p2) - hs + r;
float d2 = length(max(q2, 0.0)) + min(max(q2.x, q2.y), 0.0) - r;
float shade = saturate(d2 / max(Depth, 0.5) + 1.0) * inside;      // 靠偏移後形狀邊緣越近越暗
float2 p3 = p + float2(0.0, 1.0);
float2 q3 = abs(p3) - hs + r;
float d3 = length(max(q3, 0.0)) + min(max(q3.x, q3.y), 0.0) - r;
float lit = saturate(d3 + 1.0) * saturate(-d3 + 0.0 + 1.0) * inside * step(p.y, 0.0);  // 上緣 1px 高光
float a = saturate(shade * ShadeAlpha + lit * LightAlpha);
float3 col = (ShadeColor.rgb * shade * ShadeAlpha + LightColor.rgb * lit * LightAlpha) / max(a, 0.001);
return float4(col, a);
"""
    P = [
        ("ShadeColor", vec(mat, "ShadeColor", (0.24, 0.0, 0.0, 1.0), -1500, -300)),
        ("LightColor", vec(mat, "LightColor", (1.0, 1.0, 1.0, 1.0), -1500, -180)),
        ("ShadeAlpha", scalar(mat, "ShadeAlpha", 0.45, -1500, -60)),
        ("LightAlpha", scalar(mat, "LightAlpha", 0.35, -1500, 60)),
        ("SizeX", scalar(mat, "SizeX", 200.0, -1500, 200)),
        ("SizeY", scalar(mat, "SizeY", 100.0, -1500, 280)),
        ("Radius", scalar(mat, "Radius", 14.0, -1500, 360)),
        ("Depth", scalar(mat, "Depth", 4.0, -1500, 440)),
        ("Offset", scalar(mat, "Offset", -2.0, -1500, 520)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_InnerShadow")


try:
    round_glow()
    halo()
    inner_shadow()
except Exception as e:  # noqa: BLE001
    unreal.log_error(f"[make_ui_materials] 失敗：{e}")
    raise
