"""按鈕／頁籤材質原型（離線）：與 make_ui_btn_material.py 的 HLSL 同一套算式，用 numpy 先調外觀。
輸出 shots_all/btn_proto/proto.png（左：示意圖放大；右：原型）。"""
import numpy as np
from PIL import Image

def render(W, H, P, scale=6, bg=(30, 22, 80)):
    """W,H：控制項像素大小；回傳 (H*scale, W*scale, 3)。以超取樣近似 AA。"""
    s = scale
    ys, xs = np.mgrid[0:H * s, 0:W * s].astype(np.float32)
    px = (xs + 0.5) / s - W / 2; py = (ys + 0.5) / s - H / 2     # 控制項像素座標，中心為原點
    inset = P.get('Inset', 0)
    hs = np.array([W / 2 - inset, H / 2 - inset]); r = min(P['Radius'], hs.min())
    q = np.stack([np.abs(px) - hs[0] + r, np.abs(py) - hs[1] + r], -1)
    d = np.hypot(np.maximum(q[..., 0], 0), np.maximum(q[..., 1], 0)) + np.minimum(np.maximum(q[..., 0], q[..., 1]), 0) - r
    inside = np.clip(0.5 - d * 1.0, 0, 1)
    vy = np.clip(py / H + 0.5, 0, 1)[..., None]
    L = lambda a, b, t: np.array(a) * (1 - t) + np.array(b) * t
    col = np.zeros((H * s, W * s, 3), np.float32); a = np.zeros((H * s, W * s), np.float32)
    def over(c, al):
        nonlocal col, a
        al = np.clip(al, 0, 1)[..., None] if np.ndim(al) == 2 else al
        col = col * (1 - al) + np.array(c) * al if np.ndim(c) == 1 else col * (1 - al) + c * al
        a = a + (1 - a) * al[..., 0]
    # 外光暈
    if P.get('OuterGlowStr', 0) > 0:
        g = np.exp(-np.maximum(d, 0) / P['OuterGlowW']) * P['OuterGlowStr'] * (1 - inside)
        over(P['OuterGlow'], g)
    # 填色
    fill = L(P['FillTop'][:3], P['FillBottom'][:3], vy); fa = L([P['FillTop'][3]], [P['FillBottom'][3]], vy)[..., 0]
    over(fill, inside * fa)
    # 內暈
    if P.get('InnerGlowStr', 0) > 0:
        g = np.exp(-np.maximum(-d, 0) / P['InnerGlowW']) * P['InnerGlowStr'] * inside
        over(P['InnerGlow'], g)
    # 流絲（主按鈕填色內的橘色細流）
    if P.get('Streak', 0) > 0:
        u = px / W; v = py / H
        f = np.sin((v * 9 + 1.7 * np.sin(u * 7 + v * 3) + u * 2.0) * 6.283) * 0.5 + 0.5
        f = np.clip((f - 0.74) * 4.0, 0, 1) * np.exp(-np.maximum(-d, 0) / 16.0)
        over(P['StreakColor'], f * P['Streak'] * inside)
    # 底部暖霧（選中頁籤）
    if P.get('HazeStr', 0) > 0:
        h = np.clip((vy[..., 0] - (1 - P['HazeH'])) / P['HazeH'], 0, 1) ** 1.5
        over(P['Haze'], h * P['HazeStr'] * inside)
    # 外框
    if P.get('OutlineW', 0) > 0:
        ring = np.clip(d + P['OutlineW'] + 0.5, 0, 1) * np.clip(0.5 - d, 0, 1)
        oc = L(P['OutlineTop'][:3], P['OutlineBottom'][:3], vy); oa = L([P['OutlineTop'][3]], [P['OutlineBottom'][3]], vy)[..., 0]
        over(oc, ring * oa)
    # 底緣光帶（選中頁籤）
    if P.get('UnderStr', 0) > 0:
        xn = px / W + 0.5
        t = np.clip((xn - P['UnderStart']) / (P['UnderEnd'] - P['UnderStart']), 0, 1)
        prof = np.clip(t / 0.12, 0, 1) * (1 - np.clip((t - 0.72) / 0.28, 0, 1))
        yb = py - (hs[1] - P['UnderOffset'])
        core = np.exp(-(yb / P['UnderThick']) ** 2) * prof
        bloom = np.exp(-np.abs(yb) / P['UnderGlowW']) * prof * 0.55
        over(P['UnderColor'], np.clip((core + bloom) * P['UnderStr'], 0, 1) * (np.abs(xn - 0.5) < 0.6))
    # 疊在底色上
    out = np.array(bg, np.float32) / 255 * (1 - a[..., None]) + col   # col 是預乘色（與 HLSL 的輸出＝col/a 對應）
    return np.clip(out, 0, 1)

UTIL = dict(Radius=12, OutlineW=1.1, OutlineTop=(0.88, 0.45, 0.62, 0.9), OutlineBottom=(0.95, 0.55, 0.50, 0.85),
            FillTop=(0.09, 0.05, 0.27, 0.94), FillBottom=(0.08, 0.05, 0.24, 0.94), InnerGlow=(0.45, 0.25, 0.65), InnerGlowW=5, InnerGlowStr=0.30)
TAB_SEL = dict(Radius=8, FillTop=(0.15, 0.09, 0.38, 0.55), FillBottom=(0.14, 0.08, 0.34, 0.55), UnderColor=(1.0, 0.60, 0.30), UnderStr=1.15,
               UnderStart=0.0, UnderEnd=0.95, UnderOffset=2.6, UnderThick=2.0, UnderGlowW=7.0,
               Haze=(1.0, 0.45, 0.45), HazeStr=0.38, HazeH=0.6)
TAB_UNSEL = dict(Radius=8, FillTop=(0.10, 0.07, 0.30, 0.55), FillBottom=(0.09, 0.06, 0.26, 0.55))
PRIMARY = dict(Radius=40, Inset=10, OutlineW=1.6, OutlineTop=(1.0, 0.62, 0.66, 1.0), OutlineBottom=(1.0, 0.55, 0.42, 1.0),
               FillTop=(0.12, 0.05, 0.27, 0.96), FillBottom=(0.16, 0.06, 0.27, 0.96), InnerGlow=(0.95, 0.38, 0.42), InnerGlowW=7, InnerGlowStr=0.55,
               OuterGlow=(1.0, 0.45, 0.40), OuterGlowW=9, OuterGlowStr=0.6, Streak=0.0, StreakColor=(1.0, 0.55, 0.32))

if __name__ == '__main__':
    import os
    os.makedirs('shots_all/btn_proto', exist_ok=True)
    items = [('A_14_personal-panel.png', (58.7, 29.8, 177.6, 47.6), 4, 178, 48, TAB_SEL),
             ('A_14_personal-panel.png', (253.8, 29.8, 133.2, 47.6), 4, 133, 48, TAB_UNSEL),
             ('A_14_personal-panel.png', (1335.4, 30.8, 68.2, 41.7), 6, 68, 42, UTIL),
             ('A_07_world-create.png', (1217.6, 851, 356, 100), 3, 336, 80, PRIMARY)]
    R = 'asset/inbox/gpt/UI-guide/styles/A/'
    rows = []
    for f, (x, y, w, h), z, W, H, P in items:
        ref = Image.open(R + f).convert('RGB').crop((int(x), int(y), int(x + w), int(y + h))); ref = ref.resize((ref.width * z, ref.height * z), Image.LANCZOS)
        mine = Image.fromarray((render(W + (20 if 'Inset' in P else 0), H + (20 if 'Inset' in P else 0), P, z) * 255).astype(np.uint8))
        rows.append((ref, mine))
    Wd = max(a.width + b.width + 10 for a, b in rows); Hd = sum(max(a.height, b.height) + 6 for a, b in rows)
    o = Image.new('RGB', (Wd, Hd), (20, 20, 20)); y = 0
    for a, b in rows:
        o.paste(a, (0, y)); o.paste(b, (a.width + 10, y)); y += max(a.height, b.height) + 6
    o.save('shots_all/btn_proto/proto.png'); print(o.size)
