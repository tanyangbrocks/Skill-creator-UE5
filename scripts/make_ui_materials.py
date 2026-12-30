# make_ui_materials.py — 程式化建立技能面板用的 UI 材質（重現網頁原型的 box-shadow／blur／conic-gradient／inset 質感）
#
# 產出（皆 User Interface 網域、半透明；用 Custom HLSL 節點做圓角距離場，Slate 端用 UMaterialInstanceDynamic 設參數）：
#   /Game/VFX/M_UI_RoundGlow  圓角矩形外光暈（原型 .gl 的 filter:blur、box-shadow 外暈）
#       參數：GlowColor, Intensity, SizeX, SizeY（控制項像素大小）, Radius（圓角）, Inset（形狀離邊界多少 px）, Blur（柔邊 px）, InsideAlpha（形狀內部要不要填：0 只有外暈）
#   /Game/VFX/M_UI_Halo       旋轉錐形光環（原型 .halo：conic-gradient(from var(--ang), transparent 0 58%, g .35 74%, 白 .95 92%, transparent 100%)）
#       參數：GlowColor, Angle（0~1 圈數，Slate 端每幀遞增）, SizeX, SizeY, Radius, Width（環寬 px）
#   /Game/VFX/M_UI_InnerShadow 圓角矩形內凹陰影＋上緣高光（原型 box-shadow: inset 0 1px 0 rgba(255,255,255,.35), inset 0 -2px 4px rgba(60,0,0,.45)）
#       參數：ShadeColor, LightColor, SizeX, SizeY, Radius, Depth（陰影寬 px）, Offset（陰影垂直偏移 px，正＝下緣暗）
#   /Game/VFX/M_UI_GoldFrame  節點金邊：135 度五色金屬漸層圓角邊框＋細顆粒＋可掃過的高光（參數 Sheen 0~1 位置，-1 關閉）
#   /Game/VFX/M_UI_GradPanel  圓角三色漸層面板＋顆粒＋斜面（磚、動作列、chip、選單、標題列用）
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


def gold_frame():
    mat = make_asset("M_UI_GoldFrame")
    if mat is None:
        return
    # 原型 --gold: linear-gradient(135deg,#6e5220 0%,#e9cf86 22%,#a8812f 48%,#f4e2a6 74%,#7a5c24 100%)，3px 圓角邊框。
    # CSS 135deg：方向 (0.7071, 0.7071)，漸層線長 L = (W+H)*0.7071；另加 Sheen 高光掃過（質感）與細顆粒。
    code = """
float2 q = abs(p) - hs + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float ring = saturate(0.5 - d) * saturate(d + Width + 0.5);
float L = (SizeX + SizeY) * 0.70710678;
float t = saturate(dot(p, float2(0.70710678, 0.70710678)) / L + 0.5);
float3 c0 = float3(0.110, 0.0824, 0.0314);
float3 c1 = float3(0.914, 0.812, 0.525);
float3 c2 = float3(0.659, 0.506, 0.184);
float3 c3 = float3(0.957, 0.886, 0.651);
float3 c4 = float3(0.122, 0.0902, 0.0357);
c0 = float3(0.431, 0.322, 0.125); c4 = float3(0.478, 0.361, 0.141);
float3 col;
if (t < 0.22) col = lerp(c0, c1, t / 0.22);
else if (t < 0.48) col = lerp(c1, c2, (t - 0.22) / 0.26);
else if (t < 0.74) col = lerp(c2, c3, (t - 0.48) / 0.26);
else col = lerp(c3, c4, (t - 0.74) / 0.26);
float g = frac(sin(dot(floor(p * 1.0), float2(12.9898, 78.233))) * 43758.5453);
col *= 1.0 + (g - 0.5) * 0.10;
float s = saturate(1.0 - abs(t - Sheen) / 0.07);
col += float3(1.0, 0.93, 0.70) * s * s * SheenStrength;
return float4(saturate(col) * Brightness, ring * Alpha);
"""
    P = [
        ("SizeX", scalar(mat, "SizeX", 200.0, -1500, 200)),
        ("SizeY", scalar(mat, "SizeY", 100.0, -1500, 280)),
        ("Radius", scalar(mat, "Radius", 14.0, -1500, 360)),
        ("Width", scalar(mat, "Width", 3.0, -1500, 440)),
        ("Sheen", scalar(mat, "Sheen", -1.0, -1500, 520)),
        ("SheenStrength", scalar(mat, "SheenStrength", 0.55, -1500, 600)),
        ("Brightness", scalar(mat, "Brightness", 1.0, -1500, 680)),
        ("Alpha", scalar(mat, "Alpha", 1.0, -1500, 760)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_GoldFrame")


def grad_panel():
    mat = make_asset("M_UI_GradPanel")
    if mat is None:
        return
    # 圓角漸層面板：三色線性漸層（Angle 為 CSS 角度）＋細顆粒＋斜面（左上亮邊、右下暗邊）。
    # 原型：.pitem 150deg #8c96ac→#667189 42%→#465069 加雜訊；動作列 135deg 紅漸層；修飾 chip 90deg；選單 160deg；標題列等。
    code = """
float2 q = abs(p) - hs + r;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
float inside = saturate(0.5 - d);
float ang = Angle * 0.01745329;
float2 dir = float2(sin(ang), -cos(ang));
float L = abs(SizeX * dir.x) + abs(SizeY * dir.y);
float t = saturate(dot(p, dir) / max(L, 1.0) + 0.5);
float3 col = (t < MidPos) ? lerp(ColorA.rgb, ColorB.rgb, t / max(MidPos, 0.001)) : lerp(ColorB.rgb, ColorC.rgb, (t - MidPos) / max(1.0 - MidPos, 0.001));
float g = frac(sin(dot(floor(p), float2(12.9898, 78.233))) * 43758.5453);
col *= 1.0 + (g - 0.5) * Grain;
// 斜面：左上 1px 亮、右下 1~2px 暗（原型 inset 1px 1px 0 白.4、inset -1px -2px 0 黑.5）
float edge = saturate(-d / 1.5);
float2 n = normalize(p + float2(0.0001, 0.0001));
float lightSide = saturate(dot(normalize(float2(-1.0, -1.0)), n));
float darkSide = saturate(dot(normalize(float2(1.0, 1.5)), n));
float rim = (1.0 - edge);
col = lerp(col, float3(1.0, 1.0, 1.0), rim * lightSide * Bevel * 0.4);
col = lerp(col, float3(0.0, 0.0, 0.0), rim * darkSide * Bevel * 0.5);
float a = lerp(AlphaA, AlphaC, t) * inside;
return float4(saturate(col), a);
"""
    P = [
        ("ColorA", vec(mat, "ColorA", (0.549, 0.588, 0.675, 1.0), -1500, -300)),
        ("ColorB", vec(mat, "ColorB", (0.400, 0.443, 0.537, 1.0), -1500, -180)),
        ("ColorC", vec(mat, "ColorC", (0.275, 0.314, 0.412, 1.0), -1500, -60)),
        ("Angle", scalar(mat, "Angle", 150.0, -1500, 60)),
        ("MidPos", scalar(mat, "MidPos", 0.42, -1500, 120)),
        ("SizeX", scalar(mat, "SizeX", 200.0, -1500, 200)),
        ("SizeY", scalar(mat, "SizeY", 100.0, -1500, 280)),
        ("Radius", scalar(mat, "Radius", 8.0, -1500, 360)),
        ("Grain", scalar(mat, "Grain", 0.12, -1500, 440)),
        ("Bevel", scalar(mat, "Bevel", 1.0, -1500, 520)),
        ("AlphaA", scalar(mat, "AlphaA", 1.0, -1500, 600)),
        ("AlphaC", scalar(mat, "AlphaC", 1.0, -1500, 680)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_GradPanel")


def energy_btn():
    """M_UI_EnergyBtn：Style A 的按鈕／頁籤材質（圓角框＋紫粉漸層外框＋暗靛內暈＋外光暈＋選中頁籤的橘色底光）。
    算式與 scripts/ui-proc/btn_proto.py 的 render() 一一對應（原型先在離線調外觀）。"""
    mat = make_asset("M_UI_EnergyBtn")
    code = """
float2 hsI = hs - Inset;
float rr = min(Radius, min(hsI.x, hsI.y));
float2 q = abs(p) - hsI + rr;
float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rr;
float inside = saturate(0.5 - d);
float vy = saturate(p.y / SizeY + 0.5);
float3 col = float3(0, 0, 0); float a = 0;
float g = exp(-max(d, 0.0) / max(OuterW, 0.01)) * OuterStr * (1.0 - inside) * (Inset > 0.5 ? saturate(1.0 - max(d, 0.0) / Inset) : 1.0);
col = col * (1 - g) + OuterColor.rgb * g; a = a + (1 - a) * g;
float3 fl = lerp(FillTop.rgb, FillBottom.rgb, vy);
float fa = saturate(FillA * inside);
col = col * (1 - fa) + fl * fa; a = a + (1 - a) * fa;
float gi = exp(-max(-d, 0.0) / max(InnerW, 0.01)) * InnerStr * inside;
col = col * (1 - gi) + InnerColor.rgb * gi; a = a + (1 - a) * gi;
float hz = pow(saturate((vy - (1.0 - HazeH)) / max(HazeH, 0.01)), 1.5) * HazeStr * inside;
col = col * (1 - hz) + HazeColor.rgb * hz; a = a + (1 - a) * hz;
float ring = saturate(d + OutlineW + 0.5) * saturate(0.5 - d);
float3 oc = lerp(OutlineTop.rgb, OutlineBottom.rgb, vy);
float ra = saturate(ring * OutlineA * step(0.001, OutlineW));
col = col * (1 - ra) + oc * ra; a = a + (1 - a) * ra;
float xn = p.x / SizeX + 0.5;
float t = saturate((xn - UnderStart) / max(UnderEnd - UnderStart, 0.01));
float prof = saturate(t / 0.12) * (1.0 - saturate((t - 0.72) / 0.28));
float yb = p.y - (hsI.y - UnderOffset);
float core = exp(-pow(yb / max(UnderThick, 0.01), 2.0)) * prof;
float bloom = exp(-abs(yb) / max(UnderGlowW, 0.01)) * prof * 0.55;
float ua = saturate((core + bloom) * UnderStr);
col = col * (1 - ua) + UnderColor.rgb * ua; a = a + (1 - a) * ua;
return float4(col / max(a, 0.0001), a * Alpha);
"""
    P = [
        ("SizeX", scalar(mat, "SizeX", 100.0, -1500, 0)), ("SizeY", scalar(mat, "SizeY", 40.0, -1500, 60)),
        ("Radius", scalar(mat, "Radius", 12.0, -1500, 120)), ("Inset", scalar(mat, "Inset", 0.0, -1500, 180)),
        ("OutlineW", scalar(mat, "OutlineW", 1.1, -1500, 240)),
        ("InnerW", scalar(mat, "InnerW", 5.0, -1500, 300)), ("InnerStr", scalar(mat, "InnerStr", 0.3, -1500, 360)),
        ("OuterW", scalar(mat, "OuterW", 8.0, -1500, 420)), ("OuterStr", scalar(mat, "OuterStr", 0.0, -1500, 480)),
        ("HazeStr", scalar(mat, "HazeStr", 0.0, -1500, 540)), ("HazeH", scalar(mat, "HazeH", 0.6, -1500, 600)),
        ("UnderStr", scalar(mat, "UnderStr", 0.0, -1500, 660)), ("UnderThick", scalar(mat, "UnderThick", 2.0, -1500, 720)),
        ("UnderGlowW", scalar(mat, "UnderGlowW", 7.0, -1500, 780)), ("UnderOffset", scalar(mat, "UnderOffset", 2.6, -1500, 840)),
        ("UnderStart", scalar(mat, "UnderStart", 0.0, -1500, 900)), ("UnderEnd", scalar(mat, "UnderEnd", 0.95, -1500, 960)),
        ("Alpha", scalar(mat, "Alpha", 1.0, -1500, 1020)),
        ("FillA", scalar(mat, "FillA", 0.94, -1500, 1080)), ("OutlineA", scalar(mat, "OutlineA", 0.9, -1500, 1140)),
        ("FillTop", vec(mat, "FillTop", (0.09, 0.05, 0.27, 0.94), -1800, 0)), ("FillBottom", vec(mat, "FillBottom", (0.08, 0.05, 0.24, 0.94), -1800, 60)),
        ("OutlineTop", vec(mat, "OutlineTop", (0.88, 0.45, 0.62, 0.9), -1800, 120)), ("OutlineBottom", vec(mat, "OutlineBottom", (0.95, 0.55, 0.50, 0.85), -1800, 180)),
        ("InnerColor", vec(mat, "InnerColor", (0.45, 0.25, 0.65, 1.0), -1800, 240)), ("OuterColor", vec(mat, "OuterColor", (1.0, 0.45, 0.40, 1.0), -1800, 300)),
        ("HazeColor", vec(mat, "HazeColor", (1.0, 0.45, 0.45, 1.0), -1800, 360)), ("UnderColor", vec(mat, "UnderColor", (1.0, 0.60, 0.30, 1.0), -1800, 420)),
    ]
    build_with(mat, P, code, None, None)
    finish(mat, "M_UI_EnergyBtn")


import os
try:
    if os.environ.get('UI_MAT_ONLY') != 'energy':   # 只想重建新材質時設環境變數 UI_MAT_ONLY=energy
        round_glow()
        halo()
        inner_shadow()
        gold_frame()
        grad_panel()
    energy_btn()
except Exception as e:  # noqa: BLE001
    unreal.log_error(f"[make_ui_materials] 失敗：{e}")
    raise
