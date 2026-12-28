# 介面素材程式樣張（星墨幻能 A / B）。不需要編輯器。用法：python scripts/ui-proc/gen_samples.py [輸出資料夾]
import sys, os, math
import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, map_coordinates
from scipy.interpolate import splprep, splev
from scipy.spatial import cKDTree

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', '..', 'asset', 'ui-proc-samples')
os.makedirs(OUT, exist_ok=True)
MAG = np.array([194, 45, 157]) / 255; ORG = np.array([255, 153, 79]) / 255
LIT = np.array([255, 226, 181]) / 255; MISTC = np.array([216, 222, 239]) / 255

def save(arr, name):
    Image.fromarray((np.clip(arr, 0, 1) * 255).astype('uint8'), 'RGBA').save(os.path.join(OUT, name))

def fbm(shape, octs, base, rng):
    out = np.zeros(shape); amp = 1; tot = 0
    for o in range(octs):
        gy = base * 2 ** o + 2; gx = max(2, int(gy * shape[1] / shape[0]) + 2)
        n = rng.random((gy, gx))
        yy, xx = np.mgrid[0:shape[0], 0:shape[1]]
        c = map_coordinates(n, [yy / shape[0] * (gy - 1), xx / shape[1] * (gx - 1)], order=3, mode='reflect')
        out += c * amp; tot += amp; amp *= .5
    out /= tot
    return (out - out.min()) / (out.max() - out.min())

# ---------- 如意雲筆勢（飛白） ----------
def ruyi_path(variant):
    # 長弧＋收尾卷渦，用樣條串成一條連續中心線
    pts = [(40, 430), (180, 400), (330, 340), (480, 300), (620, 295), (730, 320)]
    cx, cy = 800, 330
    for k in range(0, 31):
        a = -math.pi * 0.35 + k * 0.23 * (1 if variant != 2 else 1)
        r = 78 * (1 - k / 34) ** 1.1
        pts.append((cx + r * math.cos(a) * 0.9, cy + r * math.sin(a)))
    p = np.array(pts, float)
    tck, _ = splprep([p[:, 0], p[:, 1]], s=len(p) * 6)
    u = np.linspace(0, 1, 2400)
    x, y = splev(u, tck)
    return np.stack([x, y], 1)

def ruyi(seed, W=1024, H=560, variant=0):
    rng = np.random.default_rng(seed)
    path = ruyi_path(variant)
    seg = np.hypot(*np.diff(path, axis=0).T); s = np.concatenate([[0], np.cumsum(seg)]); L = s[-1]
    t = s / L
    wid = 3 + 30 * np.sin(np.pi * np.clip(t / 0.82, 0, 1)) ** 0.7
    wid = np.where(t > 0.82, np.maximum(2.5, 3 + 30 * (1 - (t - 0.82) / 0.18) * 0.35), wid)
    tan = np.gradient(path, axis=0); tan /= np.linalg.norm(tan, axis=1, keepdims=True) + 1e-9
    yy, xx = np.mgrid[0:H, 0:W]
    P = np.stack([xx.ravel(), yy.ravel()], 1).astype(float)
    d, idx = cKDTree(path).query(P)
    nrm = np.stack([-tan[idx, 1], tan[idx, 0]], 1)
    v = np.sum((P - path[idx]) * nrm, 1)
    d = d.reshape(H, W); idx = idx.reshape(H, W); v = v.reshape(H, W)
    w = wid[idx]; u = s[idx]
    body = np.clip(1 - d / w, 0, 1)
    # 飛白：沿筆向拉長的噪聲（u 方向長、v 方向短），越靠邊緣、越靠筆尾越多缺口
    NU, NV = 2400, 160
    F = gaussian_filter(rng.random((NV, NU)), (0.9, 38)); F = (F - F.min()) / (F.max() - F.min())
    F2 = gaussian_filter(rng.random((NV, NU)), (0.5, 12)); F2 = (F2 - F2.min()) / (F2.max() - F2.min())
    vv = (v / np.maximum(w, 1) * 0.5 + 0.5).clip(0, 1) * (NV - 1)
    uu = (u / L) * (NU - 1)
    stripes = map_coordinates(F, [vv, uu], order=1) * 0.65 + map_coordinates(F2, [vv, uu], order=1) * 0.35
    tail = (u / L) ** 1.5
    edge = np.clip(d / np.maximum(w, 1), 0, 1)
    thresh = 0.18 + 0.55 * edge ** 1.5 + 0.25 * tail
    dry = np.clip((stripes - thresh) * 7 + 0.5, 0, 1)
    dry = np.maximum(dry, (1 - edge) ** 2 * 0.85)  # 中心實、邊緣破
    a = np.clip(body ** 0.5 * dry, 0, 1)
    a *= np.clip(gaussian_filter(rng.random((H, W)), 0.7) * 0.5 + 0.75, 0, 1)  # 顆粒
    core = np.clip((1 - edge) * 1.3, 0, 1)
    ut = (u / L)[..., None]
    col = MAG * (1 - ut) * 0.9 + ORG * (0.25 + ut * 0.75)
    col = col * (1 - core[..., None] * 0.7) + LIT * core[..., None] * 0.7
    glow = gaussian_filter(a, 14)
    A = np.clip(a + glow * 0.45, 0, 1)
    colg = (col * a[..., None] + ORG * glow[..., None] * 0.55) / np.maximum(a + glow * 0.55, 1e-3)[..., None]
    return np.dstack([np.clip(colg, 0, 1), A])

# ---------- 霧 ----------
def mist(seed, W=2048, H=512):
    rng = np.random.default_rng(seed)
    m = fbm((H, W), 6, 3, rng)
    # 左右可接：與自身水平位移 W/2 的鏡像混合
    m = np.concatenate([m, m[:, ::-1]], 1)[:, W // 2: W // 2 + W]
    g = np.linspace(1, 0, H)[:, None] ** 1.6
    a = np.clip((m - 0.32) * 2.4, 0, 1) * g
    return np.dstack([np.broadcast_to(MISTC, (H, W, 3)), a])

# ---------- 幾何（多面體、橢圓軌道、投影網格） ----------
def geo_sheet(seed, S=1024):
    K = 3; img = Image.new('RGBA', (S * K, S * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    rng = np.random.default_rng(seed)
    def L(p, q, c=(255, 153, 79, 200), w=3): d.line([p, q], fill=c, width=w)
    def poly(cx, cy, r, kind, rot):
        if kind == 'oct': V = [(0, -1, 0), (0, 1, 0), (1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1)]; E = [(0, i) for i in (2, 3, 4, 5)] + [(1, i) for i in (2, 3, 4, 5)] + [(2, 4), (4, 3), (3, 5), (5, 2)]
        elif kind == 'tet': V = [(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)]; E = [(i, j) for i in range(4) for j in range(i + 1, 4)]
        else: V = [(0, -1.3, 0), (0, 1.3, 0), (1, 0, 0), (-1, 0, 0)]; E = [(0, 2), (0, 3), (1, 2), (1, 3), (2, 3), (0, 1)]
        a, b = rot; ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
        pts = []
        for x, y, z in V:
            x, z = x * ca - z * sa, x * sa + z * ca; y, z = y * cb - z * sb, y * cb * 0 + y * sb + z * cb
            pts.append((cx + x * r * K, cy + y * r * K))
        for i, j in E: L(pts[i], pts[j], (255, 153, 79, 230), 3 * K // 2)
        for p in pts: d.ellipse([p[0] - 4 * K, p[1] - 4 * K, p[0] + 4 * K, p[1] + 4 * K], fill=(255, 226, 181, 255))
    poly(300 * K, 300 * K, 150, 'oct', (0.6, 0.5)); poly(1.55 * 1024 * K / K * K // 1, 280 * K, 110, 'tet', (0.3, 0.8))
    poly(2.5 * 1024 * K / K // 1 * K // 1 if False else 2560, 300 * K, 130, 'rho', (0.9, 0.3))
    # 橢圓軌道
    for (cx, cy, rx, ry, rot) in [(800 * K, 1000 * K, 260, 70, -0.35), (1700 * K, 1100 * K, 180, 50, 0.25)]:
        pts = [(cx + rx * K * math.cos(a) * math.cos(rot) - ry * K * math.sin(a) * math.sin(rot), cy + rx * K * math.cos(a) * math.sin(rot) + ry * K * math.sin(a) * math.cos(rot)) for a in np.linspace(0, 2 * math.pi, 120)]
        for i in range(len(pts) - 1):
            if i % 14 < 10: L(pts[i], pts[i + 1], (200, 120, 230, 180), 2 * K // 2)
    # 星座連線
    for _ in range(3):
        n = rng.integers(4, 7); x0, y0 = rng.integers(200, 2600), rng.integers(1700, 2800)
        P = [(x0, y0)]
        for _ in range(n - 1): P.append((P[-1][0] + rng.integers(-300, 300), P[-1][1] + rng.integers(-200, 200)))
        for i in range(len(P) - 1): L(P[i], P[i + 1], (255, 200, 150, 120), 2)
        for p in P: d.ellipse([p[0] - 7, p[1] - 7, p[0] + 7, p[1] + 7], fill=(255, 226, 181, 255))
    # 投影網格（透視後的波浪曲面）
    gx0, gy0 = 200, 1500
    for i in range(24):
        pts = []
        for j in range(60):
            u = j / 59; v = i / 23
            x = gx0 + u * 1800 + v * 250; y = gy0 + v * 260 + math.sin(u * 6 + v * 2) * 70 - u * 120
            pts.append((x, y))
        for k in range(len(pts) - 1): L(pts[k], pts[k + 1], (194, 100, 230, int(70 + 80 * i / 23)), 2)
    for j in range(0, 60, 3):
        pts = []
        for i in range(24):
            u = j / 59; v = i / 23
            pts.append((gx0 + u * 1800 + v * 250, gy0 + v * 260 + math.sin(u * 6 + v * 2) * 70 - u * 120))
        for k in range(len(pts) - 1): L(pts[k], pts[k + 1], (194, 100, 230, 90), 2)
    img = img.resize((S * K // 2, S * K // 2), Image.LANCZOS)
    a = np.asarray(img).astype(float) / 255
    ga = gaussian_filter(a[..., 3], 6)
    a[..., 3] = np.clip(a[..., 3] + ga * 0.5, 0, 1)
    return a

# ---------- B 薄框（九宮格底圖：外框＋內線＋右上小如意雲，中央透空） ----------
def frame_nine(S=256, margin=48, seed=3):
    K = 4; N = S * K
    img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    bronze = [(214, 178, 120, 255), (150, 112, 70, 255)]
    def rrect(inset, w, col, r):
        d.rounded_rectangle([inset * K, inset * K, N - inset * K, N - inset * K], radius=r * K, outline=col, width=int(w * K))
    # 光暈底
    glow = Image.new('RGBA', (N, N), (0, 0, 0, 0)); gd = ImageDraw.Draw(glow)
    gd.rounded_rectangle([8 * K, 8 * K, N - 8 * K, N - 8 * K], radius=14 * K, outline=(120, 90, 255, 160), width=10 * K)
    glow = glow.filter(__import__('PIL.ImageFilter', fromlist=['x']).GaussianBlur(9 * K))
    img.alpha_composite(glow)
    # 中央透空，略帶藍紫膜（邊緣漸層）
    film = np.zeros((N, N, 4)); yy, xx = np.mgrid[0:N, 0:N]
    dist = np.minimum.reduce([xx, yy, N - 1 - xx, N - 1 - yy]) / (margin * K * 1.8)
    film[..., 0] = 60 / 255; film[..., 1] = 50 / 255; film[..., 2] = 160 / 255; film[..., 3] = np.clip(1 - dist, 0, 1) * 0.45
    img.alpha_composite(Image.fromarray((film * 255).astype('uint8'), 'RGBA'))
    d = ImageDraw.Draw(img)
    rrect(6, 3, bronze[0], 12); rrect(10, 1.4, (255, 226, 181, 210), 9); rrect(15, 1.2, (150, 120, 255, 200), 6)
    # 邊中點小菱形
    for cx, cy in [(N // 2, 6 * K), (N // 2, N - 6 * K), (6 * K, N // 2), (N - 6 * K, N // 2)]:
        r = 5 * K; d.polygon([(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)], fill=(255, 226, 181, 255))
    # 右上小如意雲（細線螺旋）
    cx, cy = N - 26 * K, 10 * K
    pts = []
    for k in range(0, 90):
        a = k * 0.16; r = (14 - k * 0.14) * K
        pts.append((cx - 24 * K + k * 0.35 * K + r * math.cos(a) * 0.0 + r * math.cos(a), cy + r * math.sin(a) - 2 * K))
    pts = [(x, y) for x, y in pts]
    for i in range(len(pts) - 1): d.line([pts[i], pts[i + 1]], fill=(255, 190, 120, 255), width=int(2.2 * K))
    # 外框角隙（鏤空缺口）
    img = img.resize((S, S), Image.LANCZOS)
    return np.asarray(img).astype(float) / 255

def slot_frame(W=64, H=256):
    K = 4; img = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    d.rounded_rectangle([3 * K, 3 * K, (W - 3) * K, (H - 3) * K], radius=10 * K, outline=(214, 178, 120, 255), width=3 * K)
    d.rounded_rectangle([7 * K, 7 * K, (W - 7) * K, (H - 7) * K], radius=7 * K, outline=(150, 120, 255, 220), width=int(1.3 * K))
    for y in range(24, H - 20, 20): d.line([(W // 2 - 4) * K, y * K, (W // 2 + 4) * K, y * K], fill=(255, 226, 181, 170), width=K)
    d.polygon([((W // 2) * K, 0), ((W // 2 + 7) * K, 8 * K), ((W // 2) * K, 14 * K), ((W // 2 - 7) * K, 8 * K)], fill=(255, 226, 181, 255))
    img = img.resize((W, H), Image.LANCZOS)
    return np.asarray(img).astype(float) / 255

def ring_frame(S=256):
    K = 4; N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2
    for r, w, col in [(c - 6 * K, 4 * K, (214, 178, 120, 255)), (c - 13 * K, int(1.5 * K), (255, 226, 181, 220)), (c - 22 * K, int(1.4 * K), (130, 110, 255, 230))]:
        d.ellipse([c - r, c - r, c + r, c + r], outline=col, width=w)
    for k in range(48):
        a = k / 48 * 2 * math.pi; r0, r1 = c - 22 * K, c - (28 if k % 6 == 0 else 25) * K
        d.line([(c + r0 * math.cos(a), c + r0 * math.sin(a)), (c + r1 * math.cos(a), c + r1 * math.sin(a))], fill=(255, 226, 181, 200), width=K)
    a = -math.pi / 4; px, py = c + (c - 6 * K) * math.cos(a), c + (c - 6 * K) * math.sin(a)
    for k in range(0, 60):
        q = k * 0.17; r = (16 - k * 0.24) * K
        d.ellipse([px + 10 * K + k * 0.2 * K + r * math.cos(q) - K, py - 14 * K + r * math.sin(q) - K, px + 10 * K + k * 0.2 * K + r * math.cos(q) + K, py - 14 * K + r * math.sin(q) + K], fill=(255, 170, 100, 255))
    img = img.resize((S, S), Image.LANCZOS)
    return np.asarray(img).astype(float) / 255

# ---------- 輸出 ----------
if __name__ == '__main__':
    for i, sd in enumerate([11, 23, 37]): save(ruyi(sd, variant=i), f'A_ruyi-ink_v{i + 1}.png')
    for i, sd in enumerate([5, 9]): save(mist(sd), f'A_mist_v{i + 1}.png')
    save(geo_sheet(2), 'A_geo-sheet_v1.png')
    save(frame_nine(), 'B_frame-nine_v1.png'); save(slot_frame(), 'B_slot-frame_v1.png'); save(ring_frame(), 'B_ring-frame_v1.png')
    # 預覽拼圖（深藍底）
    names = ['A_ruyi-ink_v1.png', 'A_ruyi-ink_v2.png', 'A_mist_v1.png', 'A_geo-sheet_v1.png', 'B_frame-nine_v1.png', 'B_slot-frame_v1.png', 'B_ring-frame_v1.png']
    bg = Image.new('RGBA', (1600, 1500), (10, 14, 50, 255)); bg.alpha_composite(Image.open(os.path.join(OUT, names[0])).resize((800, 437)), (0, 0))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[1])).resize((800, 437)), (800, 0))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[3])).resize((700, 700)), (0, 450))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[4])).resize((400, 400)), (720, 470))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[6])).resize((256, 256)), (1160, 470))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[5])), (1450, 470))
    bg.alpha_composite(Image.open(os.path.join(OUT, names[2])).resize((1600, 400)).transpose(Image.FLIP_TOP_BOTTOM), (0, 1100))
    bg.convert('RGB').save(os.path.join(OUT, '_preview.png'))
    print('done')
