# 技能編輯器現有底圖（14 張）與圖示（267 張）的 A 風格樣張。尺寸與檔名和現有檔相同，方便日後直接替換比對。
# 用法：python scripts/ui-proc/gen_samples3.py
import sys, os, math, glob, json
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter
import gen_samples as g

ROOT = os.path.join(os.path.dirname(__file__), '..', '..')
OUTB = os.path.join(g.OUT, 'editor-bases'); OUTI = os.path.join(g.OUT, 'editor-icons')
os.makedirs(OUTB, exist_ok=True); os.makedirs(OUTI, exist_ok=True)
def rgba(c, a=255): return tuple(int(v) for v in c) if len(c) == 4 else tuple(int(v) for v in c) + (a,)

def card(W, H, pad, radius, top, bot, edge, glow, glow_a=150, edge_w=3, curl=0, inner=None, K=3):
    """透明底的圓角卡：垂直漸層半透明填色＋細邊＋外光暈＋（可選）右上如意雲。pad＝外擴容納光暈。"""
    w, h = W - 2 * pad, H - 2 * pad
    N = (W * K, H * K)
    base = Image.new('RGBA', N, (0, 0, 0, 0))
    gl = Image.new('RGBA', N, (0, 0, 0, 0)); ImageDraw.Draw(gl).rounded_rectangle([pad * K, pad * K, (W - pad) * K, (H - pad) * K], radius=radius * K, outline=rgba(glow, glow_a), width=int(6 * K))
    base.alpha_composite(gl.filter(ImageFilter.GaussianBlur(max(2, pad * 0.55) * K)))
    # 漸層填色
    grad = np.zeros((N[1], N[0], 4)); yy = np.linspace(0, 1, N[1])[:, None]
    for i in range(3): grad[..., i] = (top[i] * (1 - yy) + bot[i] * yy) / 255
    grad[..., 3] = (top[3] * (1 - yy) + bot[3] * yy) / 255
    mask = Image.new('L', N, 0); ImageDraw.Draw(mask).rounded_rectangle([pad * K, pad * K, (W - pad) * K, (H - pad) * K], radius=radius * K, fill=255)
    gimg = Image.fromarray((grad * 255).astype('uint8'), 'RGBA'); gimg.putalpha(Image.fromarray((np.asarray(mask) / 255 * np.asarray(gimg)[..., 3]).astype('uint8')))
    base.alpha_composite(gimg)
    d = ImageDraw.Draw(base)
    d.rounded_rectangle([pad * K, pad * K, (W - pad) * K, (H - pad) * K], radius=radius * K, outline=rgba(edge), width=int(edge_w * K))
    if inner is not None:
        q = pad + edge_w + 3
        d.rounded_rectangle([q * K, q * K, (W - q) * K, (H - q) * K], radius=max(2, radius - edge_w - 3) * K, outline=rgba(inner, 110), width=int(1.2 * K))
    if curl: g.curl(d, (W - pad - 6) * K, (pad + 4) * K, curl, K)
    return np.asarray(base.resize((W, H), Image.LANCZOS)).astype(float) / 255

MAGc, ORGc, LITc, VIOc = (194, 45, 157), (255, 153, 79), (255, 226, 181), (120, 90, 255)
DARK = (14, 12, 60); PURP = (46, 30, 120)

def grid_overlay(W, H, pad, radius, K=2):
    """節點內部的投影網格：緯線隨曲面起伏，經線收向右端，邊緣淡出，並有幾處斷開。"""
    N = (W * K, H * K); im = Image.new('RGBA', N, (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    x0, x1, y0, y1 = pad + 8, W - pad - 8, pad + 8, H - pad - 8
    rng = np.random.default_rng(5)
    for i in range(14):
        v = i / 13; pts = []
        for j in range(60):
            u = j / 59; x = x0 + u * (x1 - x0); y = y0 + v * (y1 - y0) + math.sin(u * 5 + v * 2) * (H * 0.05) * (1 - abs(v - 0.5))
            pts.append((x * K, y * K))
        for k in range(len(pts) - 1):
            if rng.random() > 0.08: d.line([pts[k], pts[k + 1]], fill=(200, 170, 255, int(60 * (1 - abs(v - 0.5) * 1.2))), width=K)
    for j in range(0, 40):
        u = j / 39; pts = []
        for i in range(14):
            v = i / 13; x = x0 + u * (x1 - x0) + (v - 0.5) * (1 - u) * 40; y = y0 + v * (y1 - y0) + math.sin(u * 5 + v * 2) * (H * 0.05) * (1 - abs(v - 0.5))
            pts.append((x * K, y * K))
        for k in range(len(pts) - 1): d.line([pts[k], pts[k + 1]], fill=(200, 170, 255, int(46 * (1 - abs(u - 0.5) * 1.3))), width=K)
    m = Image.new('L', N, 0); ImageDraw.Draw(m).rounded_rectangle([pad * K, pad * K, (W - pad) * K, (H - pad) * K], radius=radius * K, fill=255)
    a = np.asarray(im).astype(float); a[..., 3] *= np.asarray(m) / 255
    return np.asarray(Image.fromarray(a.astype('uint8'), 'RGBA').resize((W, H), Image.LANCZOS)).astype(float) / 255

def circle(S, ring, core, glow, ring_w=7):
    K = 4; N = S * K; im = Image.new('RGBA', (N, N), (0, 0, 0, 0)); c = N // 2
    gl = Image.new('RGBA', (N, N), (0, 0, 0, 0)); ImageDraw.Draw(gl).ellipse([10 * K, 10 * K, N - 10 * K, N - 10 * K], outline=rgba(glow, 190), width=7 * K)
    im.alpha_composite(gl.filter(ImageFilter.GaussianBlur(7 * K)))
    d = ImageDraw.Draw(im); r = c - 14 * K
    d.ellipse([c - r, c - r, c + r, c + r], fill=rgba(DARK, 210), outline=rgba(ring), width=ring_w * K // 2)
    r2 = r - 10 * K; d.ellipse([c - r2, c - r2, c + r2, c + r2], outline=rgba(VIOc, 150), width=K)
    for ang in (0, 90, 180, 270):
        a = math.radians(ang); d.line([(c + (r + 1 * K) * math.cos(a), c + (r + 1 * K) * math.sin(a)), (c + (r + 9 * K) * math.cos(a), c + (r + 9 * K) * math.sin(a))], fill=rgba(ring, 200), width=K)
    r3 = r // 3; cg = Image.new('RGBA', (N, N), (0, 0, 0, 0)); ImageDraw.Draw(cg).ellipse([c - r3, c - r3, c + r3, c + r3], fill=rgba(core, 255))
    im.alpha_composite(cg.filter(ImageFilter.GaussianBlur(5 * K))); d.ellipse([c - r3 // 2, c - r3 // 2, c + r3 // 2, c + r3 // 2], fill=rgba(LITc))
    return np.asarray(im.resize((S, S), Image.LANCZOS)).astype(float) / 255

def crown(W=96, H=48):
    K = 6; im = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(im); cx = W * K // 2; y = H * K * 0.62
    d.line([(8 * K, y), (cx - 14 * K, y)], fill=rgba(ORGc, 230), width=int(1.8 * K)); d.line([(cx + 14 * K, y), ((W - 8) * K, y)], fill=rgba(ORGc, 230), width=int(1.8 * K))
    r = 12 * K; d.polygon([(cx, y - r), (cx + r * 0.8, y), (cx, y + r), (cx - r * 0.8, y)], fill=rgba(LITc), outline=rgba(ORGc), width=int(1.4 * K))
    gl = im.filter(ImageFilter.GaussianBlur(5 * K)); out = Image.new('RGBA', im.size, (0, 0, 0, 0)); out.alpha_composite(gl); out.alpha_composite(im)
    return np.asarray(out.resize((W, H), Image.LANCZOS)).astype(float) / 255

def make_bases():
    B = {}
    B['UIB_Btn'] = card(144, 60, 4, 26, (60, 40, 140, 150), (28, 20, 90, 190), (225, 120, 175, 235), MAGc, 120, 3)
    B['UIB_BtnHover'] = card(144, 60, 4, 26, (95, 55, 170, 190), (50, 30, 120, 210), (255, 170, 110, 255), ORGc, 170, 3)
    B['UIB_Node'] = card(504, 264, 12, 64, (62, 40, 150, 165), (30, 20, 100, 190), (255, 170, 120, 235), VIOc, 160, 2.5, curl=44, inner=VIOc)
    B['UIB_Node'] = g_over(B['UIB_Node'], grid_overlay(504, 264, 12, 64))
    B['UIB_NodeCrown'] = crown()
    B['UIB_Port'] = circle(92, (225, 120, 175), (120, 190, 255), (150, 120, 255))
    B['UIB_PortGate'] = circle(92, (255, 170, 100), ORGc, ORGc)
    B['UIB_Switch'] = card(768, 128, 24, 40, (16, 12, 60, 190), (30, 20, 90, 200), (150, 110, 230, 230), VIOc, 90, 3)
    B['UIB_SwitchKnob'] = card(376, 88, 12, 30, (255, 190, 130, 235), (214, 100, 140, 240), (255, 226, 181, 255), ORGc, 190, 3)
    tile = dict(pad=16, radius=26)
    B['UIB_Tile'] = card(224, 224, top=(30, 24, 96, 190), bot=(16, 14, 66, 215), edge=(150, 120, 235, 235), glow=VIOc, glow_a=110, curl=34, **tile)
    B['UIB_TileHover'] = card(224, 224, top=(46, 32, 120, 205), bot=(24, 18, 84, 225), edge=(255, 160, 100, 255), glow=ORGc, glow_a=210, curl=34, **tile)
    B['UIB_TileLock'] = card(224, 224, top=(30, 26, 60, 190), bot=(18, 16, 44, 210), edge=(110, 100, 150, 200), glow=(80, 70, 130), glow_a=60, curl=0, **tile)
    B['UIB_TileAct'] = card(224, 224, top=(84, 30, 96, 205), bot=(56, 22, 80, 225), edge=(255, 140, 90, 255), glow=ORGc, glow_a=150, curl=34, **tile)
    B['UIB_TileFlow'] = card(224, 224, top=(30, 38, 132, 205), bot=(24, 22, 92, 225), edge=(140, 170, 255, 255), glow=VIOc, glow_a=150, curl=34, **tile)
    B['UIB_TilePress'] = card(224, 224, top=(10, 8, 44, 225), bot=(26, 18, 80, 205), edge=(200, 100, 170, 235), glow=MAGc, glow_a=80, curl=34, **tile)
    for k, a in B.items(): g.save(a, k + '.png')
    return B

def brushify(a, rng, S=2, scale=1.0, thick=1.0):
    """把等寬線條重新「下筆」：抽骨架中線→兩端變細、中段隨機輕重→邊緣飛白。回傳新的 alpha（同尺寸）。"""
    from skimage.morphology import skeletonize
    from skimage.graph import MCP_Geometric
    from scipy.ndimage import distance_transform_edt, convolve
    H, W = a.shape; m = a > 0.5
    if not m.any(): return a
    edt = distance_transform_edt(m)
    sk = skeletonize(m)
    if not sk.any(): return a
    r0 = float(np.median(edt[sk])) * 1.05 * thick
    nb = convolve(sk.astype(int), np.ones((3, 3), int), mode='constant') - 1
    ends = np.argwhere(sk & (nb == 1))
    cost = np.where(sk, 1.0, np.inf)
    if len(ends):
        mcp = MCP_Geometric(cost); de, _ = mcp.find_costs([tuple(e) for e in ends]); de = np.where(np.isfinite(de), de, 99.0)
    else:
        de = np.full((H, W), 99.0)
    # 低頻起伏（筆壓）
    lf = gaussian_filter(rng.random((H, W)), 6 * scale); lf = (lf - lf.min()) / (lf.max() - lf.min() + 1e-9)
    ys, xs = np.nonzero(sk)
    acc = np.zeros((H * S, W * S)); yy, xx = np.mgrid[0:H * S, 0:W * S]
    for y, x in zip(ys, xs):
        t = min(1.0, de[y, x] / (5.0 * scale)); taper = 0.58 + 0.42 * (t * t * (3 - 2 * t))
        r = r0 * taper * (0.82 + 0.4 * lf[y, x]) * S
        cx, cy = (x + 0.5) * S, (y + 0.5) * S; R = int(r + 2)
        y0, y1, x0, x1 = max(int(cy) - R, 0), min(int(cy) + R + 1, H * S), max(int(cx) - R, 0), min(int(cx) + R + 1, W * S)
        d = np.hypot(xx[y0:y1, x0:x1] - cx, yy[y0:y1, x0:x1] - cy)
        acc[y0:y1, x0:x1] = np.maximum(acc[y0:y1, x0:x1], np.clip(r - d + 0.5, 0, 1))
    b = np.asarray(Image.fromarray((acc * 255).astype('uint8')).resize((W, H), Image.LANCZOS)).astype(float) / 255
    # 邊緣飛白：靠近邊緣處依噪聲挖缺口
    e2 = distance_transform_edt(b > 0.5); edge = np.clip(1 - e2 / (1.6 * scale), 0, 1)
    nz = gaussian_filter(rng.random((H, W)), 1.5 * scale); nz = (nz - nz.min()) / (nz.max() - nz.min() + 1e-9)
    return np.clip(b * (1 - edge * np.clip((nz - 0.55) * 2.5, 0, 1) * 0.5), 0, 1)

def make_icons():
    """霓虹墨光質感：筆畫中線最亮（近白桃），向邊緣轉橘紅，外圍橘暈再疊洋紅暈；邊緣加一點顆粒。"""
    from scipy.ndimage import distance_transform_edt
    fs = sorted(glob.glob(os.path.join(ROOT, 'asset', 'skill-editor-icons', 'png', '*.png')))
    rng = np.random.default_rng(1)
    for f in fs:
        src = Image.open(f).convert('RGBA'); Wd, Hd = src.size
        sm = src.resize((int(Wd * 0.78), int(Hd * 0.78)), Image.LANCZOS)  # 縮小置中，留位給光暈，避免被圖框裁出方塊邊
        canvas = Image.new('RGBA', (Wd, Hd), (0, 0, 0, 0)); canvas.paste(sm, ((Wd - sm.width) // 2, (Hd - sm.height) // 2))
        im = np.asarray(canvas).astype(float) / 255
        a = brushify(im[..., 3], rng); H, W = a.shape
        m = a > 0.5
        dist = distance_transform_edt(m)
        mx = max(dist.max(), 1e-3); center = np.clip(dist / mx, 0, 1) ** 0.6  # 1＝中線
        y = np.linspace(0, 1, H)[:, None]
        edge_col = np.array([255, 96, 60]) / 255 * (1 - y)[..., None] + np.array([232, 60, 130]) / 255 * y[..., None]
        mid_col = np.array([255, 170, 90]) / 255
        core_col = np.array([255, 244, 220]) / 255
        c = center[..., None]
        col = np.where(c < 0.55, edge_col * (1 - c / 0.55) + mid_col * (c / 0.55), mid_col * (1 - (c - 0.55) / 0.45) + core_col * ((c - 0.55) / 0.45))
        # 邊緣顆粒（飛白感）：只在筆畫邊緣微擾 alpha
        noise = gaussian_filter(rng.random((H, W)), 0.8); noise = (noise - noise.min()) / (noise.max() - noise.min())
        aa = np.clip(a * (0.85 + 0.3 * noise * (1 - center)), 0, 1)
        g1 = gaussian_filter(aa, 2.2); g2 = gaussian_filter(aa, 6.5); g3 = gaussian_filter(aa, 12)
        out = np.zeros((H, W, 4))
        out = g_over(out, np.dstack([np.broadcast_to(np.array(MAGc) / 255, (H, W, 3)), np.clip(g3 * 0.75, 0, 1)]))
        out = g_over(out, np.dstack([np.broadcast_to(np.array([255, 120, 60]) / 255, (H, W, 3)), np.clip(g2 * 0.9, 0, 1)]))
        out = g_over(out, np.dstack([np.broadcast_to(np.array([255, 150, 80]) / 255, (H, W, 3)), np.clip(g1 * 0.8, 0, 1)]))
        out = g_over(out, np.dstack([col, aa]))
        g.save(out, os.path.join('editor-icons', os.path.basename(f)))
    return fs

def g_over(base, top):
    a = top[..., 3:4]; ba = base[..., 3:4]; oa = a + ba * (1 - a)
    return np.dstack([(top[..., :3] * a + base[..., :3] * ba * (1 - a)) / np.maximum(oa, 1e-6), oa])

if __name__ == '__main__':
    B = {}
    # make_bases 寫到 editor-bases
    g.OUT = OUTB; B = make_bases()
    g.OUT = os.path.join(OUTI, '..'); fs = make_icons()
    g.OUT = OUTB.rsplit(os.sep, 1)[0]
    # 預覽：底圖並排＋圖示總表（深藍底）
    P = Image.new('RGBA', (1600, 820), (10, 14, 50, 255)); x = y = 10; rh = 0
    for k, a in B.items():
        im = Image.fromarray((a * 255).astype('uint8'), 'RGBA')
        if x + im.width > 1590: x = 10; y += rh + 10; rh = 0
        P.alpha_composite(im, (x, y)); x += im.width + 10; rh = max(rh, im.height)
    P.convert('RGB').save(os.path.join(g.OUT, '_preview_editor-bases.png'))
    S = 96; cols = 11; rows = (len(fs) + cols - 1) // cols; sh = Image.new('RGBA', (cols * S, rows * S), (10, 14, 50, 255))
    for i, f in enumerate(fs):
        t = Image.open(os.path.join(OUTI, os.path.basename(f))).resize((S - 8, S - 8)); sh.alpha_composite(t, ((i % cols) * S + 4, (i // cols) * S + 4))
    sh.convert('RGB').save(os.path.join(g.OUT, '_preview_editor-icons.png')); print('done', len(fs))
