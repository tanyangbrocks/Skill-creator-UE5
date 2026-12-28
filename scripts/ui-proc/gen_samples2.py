# 介面素材程式樣張 第三版補件（不需編輯器）。先跑 gen_samples.py 的共用函式。用法：python scripts/ui-proc/gen_samples2.py
import sys, os, math
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.spatial import cKDTree
import gen_samples as g

OUT = g.OUT
MAG, ORG, LIT = g.MAG, g.ORG, g.LIT
VIO = np.array([120, 90, 255]) / 255

def stroke(path, wid, W, H, seed, c0=MAG, c1=ORG, grain=1.0):
    """沿任意中心線的飛白筆勢。wid：每個路徑點的半寬。"""
    rng = np.random.default_rng(seed)
    n = len(path)
    seg = np.hypot(*np.diff(path, axis=0).T); s = np.concatenate([[0], np.cumsum(seg)]); L = s[-1]
    tan = np.gradient(path, axis=0); tan /= np.linalg.norm(tan, axis=1, keepdims=True) + 1e-9
    yy, xx = np.mgrid[0:H, 0:W]
    P = np.stack([xx.ravel(), yy.ravel()], 1).astype(float)
    d, idx = cKDTree(path).query(P)
    nrm = np.stack([-tan[idx, 1], tan[idx, 0]], 1)
    v = np.sum((P - path[idx]) * nrm, 1).reshape(H, W)
    d = d.reshape(H, W); idx = idx.reshape(H, W)
    w = np.maximum(wid[idx], 1); u = s[idx]
    NU, NV = n, 160
    F = gaussian_filter(rng.random((NV, NU)), (0.9, 38)); F = (F - F.min()) / (F.max() - F.min())
    F2 = gaussian_filter(rng.random((NV, NU)), (0.5, 12)); F2 = (F2 - F2.min()) / (F2.max() - F2.min())
    vv = (v / w * 0.5 + 0.5).clip(0, 1) * (NV - 1); uu = u / L * (NU - 1)
    st = map_coordinates(F, [vv, uu], order=1) * 0.65 + map_coordinates(F2, [vv, uu], order=1) * 0.35
    edge = np.clip(d / w, 0, 1); tail = (u / L) ** 1.5
    dry = np.clip((st - (0.12 + 0.62 * edge ** 1.2 + 0.3 * tail)) * 11 + 0.5, 0, 1)
    dry = np.maximum(dry, (1 - edge) ** 3 * 0.9)
    a = np.clip(np.clip(1 - d / w, 0, 1) ** 0.5 * dry, 0, 1)
    a *= np.clip(gaussian_filter(rng.random((H, W)), 0.7) * 0.5 + 0.75, 0, 1) ** grain
    core = np.clip((1 - edge) * 1.6 - 0.45, 0, 1)[..., None]; ut = (u / L)[..., None]
    col = c0 * (1 - ut) * 0.9 + c1 * (0.25 + ut * 0.75)
    col = col * (1 - core * 0.8) + LIT * core * 0.8
    glow = gaussian_filter(a, 14); A = np.clip(a + glow * 0.45, 0, 1)
    colg = (col * a[..., None] + c1 * glow[..., None] * 0.55) / np.maximum(a + glow * 0.55, 1e-3)[..., None]
    return np.dstack([np.clip(colg, 0, 1), A])

def over(base, top):
    a = top[..., 3:4]; ba = base[..., 3:4]
    oa = a + ba * (1 - a)
    rgb = (top[..., :3] * a + base[..., :3] * ba * (1 - a)) / np.maximum(oa, 1e-6)
    return np.dstack([rgb, oa])

def curl_path(x0, y0, th0, L, cut, bend, n=3000, flip=1):
    u = np.linspace(0, 1, n); ds = L / n
    k = np.where(u < cut, bend * np.sin(2 * math.pi * u / cut), -(0.004 + 0.046 * np.clip((u - cut) / (1 - cut), 0, 1) ** 2.5) * flip)
    th = th0 + np.cumsum(k) * ds
    return np.stack([x0 + np.cumsum(np.cos(th)) * ds, y0 + np.cumsum(np.sin(th)) * ds], 1), u, cut

def widprof(u, cut, wmax, wcurl=18):
    x1 = np.clip((u - cut) / (1 - cut), 0, 1)
    return np.maximum(3, np.where(u < cut, 3 + wmax * np.sin(np.pi * np.clip(u / cut, 0, 1) * 0.9 + 0.05) ** 0.8, 4 + wcurl * (1 - x1) ** 1.3))

# 1. A 整張背景（1920x1080，不透明）
def a_background(seed=4, W=1920, H=1080):
    rng = np.random.default_rng(seed)
    y = np.linspace(0, 1, H)[:, None]; x = np.linspace(0, 1, W)[None, :]
    top = np.array([8, 12, 48]) / 255; bot = np.array([34, 16, 84]) / 255
    base = top * (1 - y)[..., None] + bot * y[..., None]
    base = base * np.ones((H, W, 3))
    # 暗角與中央淡洋紅光
    r = np.hypot((x - 0.5) * 1.3, (y - 0.5)); base *= (1 - 0.5 * np.clip(r - 0.3, 0, 1))[..., None]
    base += (MAG * 0.10)[None, None] * np.exp(-((x - 0.62) ** 2 + (y - 0.42) ** 2) * 6)[..., None]
    img = np.dstack([base, np.ones((H, W))])
    # 雲霧（紫）
    m = g.fbm((H, W), 5, 3, rng); mist_a = np.clip((m - 0.45) * 1.6, 0, 1) * 0.22
    img = over(img, np.dstack([np.broadcast_to(np.array([140, 100, 230]) / 255, (H, W, 3)), mist_a * (0.4 + y)]))
    # 右下大橘雲筆勢、左下洋紅筆勢、右上洋紅小筆
    p, u, cut = curl_path(-80, 1010, -0.12, 2300, 0.80, 0.00045)
    img = over(img, stroke(p, widprof(u, cut, 78, 30), W, H, seed + 1, MAG, ORG))
    p, u, cut = curl_path(1980, 90, 3.0, 900, 0.72, 0.0010)
    img = over(img, stroke(p, widprof(u, cut, 34, 14), W, H, seed + 2, VIO * 0.9 + MAG * 0.3, MAG))
    # 星點與淡網格
    for _ in range(140):
        px, py = int(rng.integers(0, W)), int(rng.integers(0, H)); b = rng.random() ** 3
        img[max(py - 1, 0):py + 2, max(px - 1, 0):px + 2, :3] = LIT; img[max(py - 1, 0):py + 2, max(px - 1, 0):px + 2, 3] = 1
    # 底部白霧
    mm = g.mist(seed + 7, W, 360)[::-1][::-1]
    img[H - 360:, :, :3] = img[H - 360:, :, :3] * (1 - mm[..., 3:4] * 0.55) + mm[..., :3] * mm[..., 3:4] * 0.55
    return img

# 2. A 上下緣水墨長筆
def edge_stroke(seed, W=2048, H=360, up=False):
    n = 2600; t = np.linspace(0, 1, n)
    x = 20 + t * (W - 40); y = H * 0.55 + 55 * np.sin(t * 7.2 + seed) + 28 * np.sin(t * 17 + 2 * seed)
    path = np.stack([x, y], 1)
    wid = 4 + 34 * np.sin(np.pi * t) ** 1.2 * (0.75 + 0.25 * np.sin(t * 11 + seed))
    a = stroke(path, wid, W, H, seed, MAG, ORG)
    return a[::-1] if up else a

# 3. A 星象山水
def star_mountain(seed=8, W=2048, H=1024):
    rng = np.random.default_rng(seed)
    xs = np.linspace(0, 1, W); img = np.zeros((H, W, 4))
    for layer, (base_y, amp, col, al) in enumerate([(0.52, 0.28, (70, 40, 140), 0.55), (0.66, 0.22, (50, 30, 120), 0.7), (0.80, 0.16, (30, 18, 90), 0.9)]):
        r = np.zeros(W); a = amp
        for o in range(6):
            f = 2 ** o * 1.6; ph = rng.random() * 6.28
            r += a * np.sin(xs * f * 2 * math.pi + ph) * (1 if o % 2 == 0 else 0.6); a *= 0.5
        ridge = (base_y - 0.5 * r) * H
        yy = np.arange(H)[:, None]
        mask = np.clip((yy - ridge[None]) / 3.0, 0, 1)
        fade = np.clip(1 - (yy - ridge[None]) / (H * 0.45), 0.25, 1)
        layer_img = np.zeros((H, W, 4)); layer_img[..., :3] = np.array(col) / 255; layer_img[..., :3] += (ORG * 0.5)[None, None] * np.exp(-np.clip(yy - ridge[None], 0, None) / 10)[..., None] * (0.7 - 0.2 * layer)
        layer_img[..., 3] = mask * fade * al
        img = over(img, layer_img)
    stars = np.zeros((H, W, 4))
    for _ in range(160):
        px, py = int(rng.integers(0, W)), int(rng.integers(0, int(H * 0.45)))
        stars[py:py + 2, px:px + 2] = [*LIT, 1]
    img = over(stars, img)
    mm = g.mist(seed + 3, W, 420); img[H - 420:, :, 3] = np.maximum(img[H - 420:, :, 3], 0)
    mist_full = np.zeros((H, W, 4)); mist_full[H - 420:] = mm[::-1] * np.array([1, 1, 1, 0.8]); mist_full[H - 420:] = mm[::-1] * np.array([1, 1, 1, 0.8])
    return over(img, mist_full)

# 4. A 小元件：膠囊按鈕三態、頁籤列、資訊框
def pill(W, H, state, S=4):
    K = S; img = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    fill = {'normal': (40, 30, 110, 110), 'hover': (70, 40, 140, 150), 'pressed': (30, 20, 80, 190)}[state]
    edge = {'normal': (230, 120, 170, 230), 'hover': (255, 170, 110, 255), 'pressed': (200, 90, 150, 255)}[state]
    glow = Image.new('RGBA', img.size, (0, 0, 0, 0)); ImageDraw.Draw(glow).rounded_rectangle([6 * K, 6 * K, (W - 6) * K, (H - 6) * K], radius=(H // 2) * K, outline=edge[:3] + (150,), width=4 * K)
    img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(5 * K)))
    d.rounded_rectangle([6 * K, 6 * K, (W - 6) * K, (H - 6) * K], radius=(H // 2 - 6) * K, fill=fill, outline=edge, width=int(1.8 * K))
    g.curl(d, (W - 14) * K, 8 * K, 22, K, col=(255, 176, 105, 255) if state != 'pressed' else (230, 120, 90, 255))
    return np.asarray(img.resize((W, H), Image.LANCZOS)).astype(float) / 255

def tab_bar(W=1920, H=96, selected=(160, 420)):
    img = np.zeros((H, W, 4)); yy, xx = np.mgrid[0:H, 0:W]
    line = np.exp(-((yy - (H - 14)) / 1.6) ** 2); line_col = np.array([220, 110, 190]) / 255
    fade = np.clip(np.minimum(xx, W - 1 - xx) / 220, 0, 1)
    img[..., :3] = line_col; img[..., 3] = line * fade * 0.9
    img = over(img, np.dstack([np.broadcast_to(MAG, (H, W, 3)), gaussian_filter(line, 8) * 0.5 * fade]))
    n = 700; t = np.linspace(0, 1, n); path = np.stack([selected[0] + t * (selected[1] - selected[0]), H - 18 - 5 * np.sin(t * math.pi * 1.2)], 1)
    wid = 2 + 5 * np.sin(np.pi * t) ** 0.9
    sk = stroke(path, wid, W, H, 3, MAG, ORG)
    return over(img, sk)

def info_box(W=320, H=400, S=4):
    K = S; img = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    d.rounded_rectangle([6 * K, 6 * K, (W - 6) * K, (H - 6) * K], radius=22 * K, fill=(24, 18, 78, 120), outline=(215, 110, 190, 230), width=int(1.6 * K))
    g.curl(d, (W - 12) * K, 10 * K, 30, K)
    im = np.asarray(img.resize((W, H), Image.LANCZOS)).astype(float) / 255
    glow = gaussian_filter(im[..., 3], 9)
    base = np.dstack([np.broadcast_to(MAG, (H, W, 3)), glow * 0.35])
    return over(base, im)

# 5. A 載入軌道環
def orbit_ring(S=1024):
    K = 2; N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2
    def circ(r, w, col, dash=None):
        if dash is None: d.ellipse([c - r, c - r, c + r, c + r], outline=col, width=int(w)); return
        for k in range(dash[0]):
            a0 = k / dash[0] * 2 * math.pi; a1 = a0 + dash[1] / dash[0] * 2 * math.pi
            d.arc([c - r, c - r, c + r, c + r], math.degrees(a0), math.degrees(a1), fill=col, width=int(w))
    circ(440 * K // 2 * 1, 3 * K, (200, 110, 220, 220)); circ(400 * K // 2, 2 * K, (130, 100, 255, 190), (60, 0.6)); circ(360 * K // 2, 2 * K, (255, 170, 110, 160), (24, 0.45))
    circ(300 * K // 2, 1.5 * K, (200, 110, 240, 120))
    for k in range(120):
        a = k / 120 * 2 * math.pi; r0 = 440 * K // 2; r1 = r0 + (16 if k % 10 == 0 else 8) * K
        d.line([(c + r0 * math.cos(a), c + r0 * math.sin(a)), (c + r1 * math.cos(a), c + r1 * math.sin(a))], fill=(255, 226, 181, 200 if k % 10 == 0 else 120), width=K)
    for a in [0.4, 2.2, 4.1]:
        r = 360 * K // 2; px, py = c + r * math.cos(a), c + r * math.sin(a)
        d.polygon([(px, py - 12 * K), (px + 9 * K, py), (px, py + 12 * K), (px - 9 * K, py)], fill=(255, 226, 181, 255))
    im = np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255
    return over(np.dstack([np.broadcast_to(MAG, (S, S, 3)), gaussian_filter(im[..., 3], 10) * 0.5]), im)

def orbit_arc(S=1024, frac=0.3):
    K = 2; N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2; r = 440 * K // 2
    steps = 200
    for k in range(steps):
        t = k / steps; a0 = -math.pi / 2 + t * frac * 2 * math.pi; a1 = a0 + frac * 2 * math.pi / steps * 1.6
        col = tuple(int(v * 255) for v in (MAG * (1 - t) + ORG * t)) + (int(120 + 135 * t),)
        d.arc([c - r, c - r, c + r, c + r], math.degrees(a0), math.degrees(a1), fill=col, width=int((5 + 6 * t) * K))
    a = -math.pi / 2 + frac * 2 * math.pi; px, py = c + r * math.cos(a), c + r * math.sin(a)
    d.ellipse([px - 11 * K, py - 11 * K, px + 11 * K, py + 11 * K], fill=(255, 226, 181, 255))
    im = np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255
    return over(np.dstack([np.broadcast_to(ORG, (S, S, 3)), gaussian_filter(im[..., 3], 12) * 0.8]), im)

# 6. B：快捷欄槽、圓章、NPC 圓形選項、時鐘框
BR = (214, 178, 120, 255); LT = (255, 226, 181, 230); VI = (150, 120, 255, 210)
def b_slot(S=64, selected=False, K=6):
    N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    if selected: 
        gl = Image.new('RGBA', (N, N), (0, 0, 0, 0)); ImageDraw.Draw(gl).rounded_rectangle([4 * K, 4 * K, N - 4 * K, N - 4 * K], radius=6 * K, outline=(255, 150, 70, 255), width=4 * K)
        img.alpha_composite(gl.filter(ImageFilter.GaussianBlur(4 * K)))
    d.rounded_rectangle([3 * K, 3 * K, N - 3 * K, N - 3 * K], radius=6 * K, fill=(36, 28, 100, 90), outline=(255, 150, 70, 255) if selected else BR, width=int((2.6 if selected else 2) * K))
    d.rounded_rectangle([6 * K, 6 * K, N - 6 * K, N - 6 * K], radius=4 * K, outline=VI, width=int(1.1 * K))
    for cx, cy in [(N // 2, 3 * K), (N // 2, N - 3 * K)]: d.polygon([(cx - 4 * K, cy), (cx, cy - 3 * K), (cx + 4 * K, cy), (cx, cy + 3 * K)], fill=LT)
    return np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255

def b_seal(S=128, K=6):
    N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2
    d.ellipse([c - (c - 5 * K)] * 2 + [c + (c - 5 * K)] * 2, fill=(30, 24, 90, 120), outline=BR, width=int(3 * K))
    r = c - 12 * K; d.ellipse([c - r, c - r, c + r, c + r], outline=VI, width=int(1.6 * K))
    for k in range(24):
        a = k / 24 * 2 * math.pi; r0, r1 = c - 12 * K, c - (17 if k % 6 == 0 else 15) * K
        d.line([(c + r0 * math.cos(a), c + r0 * math.sin(a)), (c + r1 * math.cos(a), c + r1 * math.sin(a))], fill=LT, width=K)
    g.curl(d, c + int(0.62 * c), c - int(0.74 * c), 20, K)
    return np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255

def b_npc_btn(S=256, hi=False, K=4):
    N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2
    if hi:
        gl = Image.new('RGBA', (N, N), (0, 0, 0, 0)); ImageDraw.Draw(gl).ellipse([10 * K, 10 * K, N - 10 * K, N - 10 * K], outline=(255, 150, 70, 255), width=8 * K)
        img.alpha_composite(gl.filter(ImageFilter.GaussianBlur(9 * K)))
    d.ellipse([10 * K, 10 * K, N - 10 * K, N - 10 * K], fill=(150, 130, 200, 70), outline=(255, 160, 80, 255) if hi else BR, width=int(5 * K))
    d.ellipse([22 * K, 22 * K, N - 22 * K, N - 22 * K], outline=LT, width=int(1.8 * K)); d.ellipse([30 * K, 30 * K, N - 30 * K, N - 30 * K], outline=VI, width=int(1.4 * K))
    d.arc([40 * K, 40 * K, N - 40 * K, N - 40 * K], 200, 290, fill=(255, 255, 255, 140), width=int(3 * K))
    g.curl(d, N - 36 * K, 52 * K, 38, K)
    return np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255

def b_clock(W=420, H=64, K=5):
    img = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    d.rounded_rectangle([6 * K, 8 * K, (W - 6) * K, (H - 8) * K], radius=14 * K, fill=(26, 22, 80, 130), outline=BR, width=int(2.4 * K))
    d.rounded_rectangle([11 * K, 13 * K, (W - 11) * K, (H - 13) * K], radius=10 * K, outline=VI, width=int(1.1 * K))
    for cx in [W // 2]: d.polygon([(cx * K - 6 * K, 8 * K), (cx * K, 2 * K), (cx * K + 6 * K, 8 * K), (cx * K, 14 * K)], fill=LT)
    g.curl(d, (W - 10) * K, 12 * K, 30, K)
    return np.asarray(img.resize((W, H), Image.LANCZOS)).astype(float) / 255

# 7. B 角飾（左上；其他三角由翻轉得到）
def b_corner(S=96, K=8):
    N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    d.line([(6 * K, 70 * K), (6 * K, 14 * K), (16 * K, 6 * K), (70 * K, 6 * K)], fill=BR, width=int(3.2 * K), joint='curve')
    d.line([(12 * K, 60 * K), (12 * K, 18 * K), (19 * K, 12 * K), (60 * K, 12 * K)], fill=LT, width=int(1.2 * K), joint='curve')
    d.line([(17 * K, 52 * K), (17 * K, 22 * K), (22 * K, 17 * K), (52 * K, 17 * K)], fill=VI, width=int(1.1 * K), joint='curve')
    d.polygon([(6 * K, 76 * K), (11 * K, 82 * K), (6 * K, 88 * K), (1 * K, 82 * K)], fill=LT); d.polygon([(76 * K, 6 * K), (82 * K, 11 * K), (88 * K, 6 * K), (82 * K, 1 * K)], fill=LT)
    d.ellipse([20 * K - 4 * K, 20 * K - 4 * K, 20 * K + 4 * K, 20 * K + 4 * K], fill=(255, 190, 120, 255))
    return np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255

if __name__ == '__main__':
    g.save(a_background(), 'A_background_v1.png')
    g.save(edge_stroke(5), 'A_edge-stroke-bottom_v1.png'); g.save(edge_stroke(9, up=True), 'A_edge-stroke-top_v1.png')
    g.save(star_mountain(), 'A_star-mountain_v1.png')
    for st in ['normal', 'hover', 'pressed']: g.save(pill(256, 64, st), f'A_button-pill_{st}_v1.png')
    g.save(tab_bar(), 'A_tab-bar_v1.png'); g.save(info_box(), 'A_info-box_v1.png')
    g.save(orbit_ring(), 'A_orbit-ring_v1.png'); g.save(orbit_arc(), 'A_orbit-arc_v1.png')
    g.save(b_slot(selected=False), 'B_slot_normal_v1.png'); g.save(b_slot(selected=True), 'B_slot_selected_v1.png')
    g.save(b_seal(), 'B_seal_v1.png'); g.save(b_npc_btn(hi=False), 'B_npc-button_normal_v1.png'); g.save(b_npc_btn(hi=True), 'B_npc-button_highlight_v1.png')
    g.save(b_clock(), 'B_clock-frame_v1.png')
    c = b_corner(); g.save(c, 'B_corner-tl_v1.png')
    # 預覽
    P = Image.new('RGBA', (1920, 1500), (10, 14, 50, 255))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_background_v1.png')).resize((960, 540)), (0, 0))
    sm = Image.open(os.path.join(OUT, 'A_star-mountain_v1.png')).resize((960, 480)); P.alpha_composite(sm, (960, 0))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_edge-stroke-bottom_v1.png')).resize((960, 170)), (0, 560))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_edge-stroke-top_v1.png')).resize((960, 170)), (960, 500))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_tab-bar_v1.png')).resize((960, 48)), (0, 760))
    for i, st in enumerate(['normal', 'hover', 'pressed']): P.alpha_composite(Image.open(os.path.join(OUT, f'A_button-pill_{st}_v1.png')), (20 + i * 270, 830))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_info-box_v1.png')).resize((240, 300)), (840, 700))
    P.alpha_composite(Image.open(os.path.join(OUT, 'A_orbit-ring_v1.png')).resize((420, 420)), (1100, 560)); P.alpha_composite(Image.open(os.path.join(OUT, 'A_orbit-arc_v1.png')).resize((420, 420)), (1100, 560))
    x = 20
    for nm in ['B_slot_normal_v1', 'B_slot_selected_v1']: P.alpha_composite(Image.open(os.path.join(OUT, nm + '.png')), (x, 1010)); x += 80
    P.alpha_composite(Image.open(os.path.join(OUT, 'B_seal_v1.png')), (x, 1000)); x += 150
    P.alpha_composite(Image.open(os.path.join(OUT, 'B_npc-button_normal_v1.png')), (x, 960)); x += 270
    P.alpha_composite(Image.open(os.path.join(OUT, 'B_npc-button_highlight_v1.png')), (x, 960)); x += 270
    P.alpha_composite(Image.open(os.path.join(OUT, 'B_clock-frame_v1.png')), (20, 1240))
    cc = Image.open(os.path.join(OUT, 'B_corner-tl_v1.png')); P.alpha_composite(cc, (480, 1240)); P.alpha_composite(cc.transpose(Image.FLIP_LEFT_RIGHT), (600, 1240))
    P.convert('RGB').save(os.path.join(OUT, '_preview3.png')); print('done')
