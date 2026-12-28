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

def fbm(shape, octs, base, rng, tile=False):
    out = np.zeros(shape); amp = 1; tot = 0
    for o in range(octs):
        gy = base * 2 ** o + 2; gx = max(2, int(gy * shape[1] / shape[0]) + 2)
        n = rng.random((gy, gx))
        yy, xx = np.mgrid[0:shape[0], 0:shape[1]]
        if tile:
            c = map_coordinates(n, [yy / shape[0] * gy, xx / shape[1] * gx], order=3, mode='grid-wrap')
        else:
            c = map_coordinates(n, [yy / shape[0] * (gy - 1), xx / shape[1] * (gx - 1)], order=3, mode='reflect')
        out += c * amp; tot += amp; amp *= .5
    out /= tot
    return (out - out.min()) / (out.max() - out.min())

# ---------- 如意雲筆勢（飛白） ----------
def ruyi_path(variant, W=1024, H=620):
    # 以「航向積分」生成：先一段平緩 S 彎，再曲率漸增收成螺旋，所以接合處天然連續
    n = 4000; L = 1250.0; u = np.linspace(0, 1, n); ds = L / n
    cut = [0.70, 0.66, 0.74][variant % 3]
    k = np.where(u < cut, 0.0010 * np.sin(2 * math.pi * u / cut * (1.0 + 0.15 * variant)) * 0.6 - 0.0004,
                 -(0.004 + 0.046 * np.clip((u - cut) / (1 - cut), 0, 1) ** 2.5))
    th = -0.42 + np.cumsum(k) * ds
    x = np.cumsum(np.cos(th)) * ds; y = np.cumsum(np.sin(th)) * ds
    P = np.stack([x, y], 1)
    mn, mx = P.min(0), P.max(0); sc = min((W - 120) / (mx[0] - mn[0]), (H - 120) / (mx[1] - mn[1]))
    P = (P - (mn + mx) / 2) * sc + np.array([W / 2, H / 2])
    return P, u, cut

def ruyi(seed, W=1024, H=620, variant=0):
    rng = np.random.default_rng(seed)
    path, uu0, cut = ruyi_path(variant, W, H)
    seg = np.hypot(*np.diff(path, axis=0).T); s = np.concatenate([[0], np.cumsum(seg)]); L = s[-1]
    t = s / L
    x1 = np.clip((uu0 - cut) / (1 - cut), 0, 1)
    wid = np.where(uu0 < cut, 3 + 46 * np.sin(np.pi * np.clip(uu0 / cut, 0, 1) * 0.9 + 0.05) ** 0.8, 4 + 20 * (1 - x1) ** 1.3)
    wid = np.maximum(wid, 3)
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
    thresh = 0.12 + 0.62 * edge ** 1.2 + 0.3 * tail
    dry = np.clip((stripes - thresh) * 11 + 0.5, 0, 1)
    dry = np.maximum(dry, (1 - edge) ** 3 * 0.9)  # 中心實、邊緣破
    a = np.clip(body ** 0.5 * dry, 0, 1)
    a *= np.clip(gaussian_filter(rng.random((H, W)), 0.7) * 0.5 + 0.75, 0, 1)  # 顆粒
    core = np.clip((1 - edge) * 1.6 - 0.45, 0, 1)
    ut = (u / L)[..., None]
    col = MAG * (1 - ut) * 0.9 + ORG * (0.25 + ut * 0.75)
    col = col * (1 - core[..., None] * 0.8) + LIT * core[..., None] * 0.8
    glow = gaussian_filter(a, 14)
    A = np.clip(a + glow * 0.45, 0, 1)
    colg = (col * a[..., None] + ORG * glow[..., None] * 0.55) / np.maximum(a + glow * 0.55, 1e-3)[..., None]
    return np.dstack([np.clip(colg, 0, 1), A])

# ---------- 霧 ----------
def mist(seed, W=2048, H=512):
    rng = np.random.default_rng(seed)
    m = fbm((H, W), 6, 3, rng, tile=True)  # 週期噪聲，左右真正無縫
    g = np.linspace(1, 0, H)[:, None] ** 1.6
    a = np.clip((m - 0.32) * 2.4, 0, 1) * g
    return np.dstack([np.broadcast_to(MISTC, (H, W, 3)), a])

# ---------- 幾何（多面體、橢圓軌道、投影網格、星座） ----------
def geo_sheet(seed, S=2048):
    K = 2; N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    rng = np.random.default_rng(seed)
    def L(p, q, c, w): d.line([p, q], fill=c, width=int(w * K))
    def dot(p, r, c=(255, 226, 181, 255)): d.ellipse([p[0] - r * K, p[1] - r * K, p[0] + r * K, p[1] + r * K], fill=c)
    def poly(cx, cy, r, kind, rot):
        if kind == 'oct': V = [(0, -1, 0), (0, 1, 0), (1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1)]; E = [(0, i) for i in (2, 3, 4, 5)] + [(1, i) for i in (2, 3, 4, 5)] + [(2, 4), (4, 3), (3, 5), (5, 2)]
        elif kind == 'tet': V = [(1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)]; E = [(i, j) for i in range(4) for j in range(i + 1, 4)]
        else: V = [(0, -1.5, 0), (0, 1.5, 0), (1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 0, -1)]; E = [(0, i) for i in (2, 3, 4, 5)] + [(1, i) for i in (2, 3, 4, 5)] + [(2, 4), (4, 3), (3, 5), (5, 2)]
        a, b = rot; ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
        pts = []
        for x, y, z in V:
            x, z = x * ca - z * sa, x * sa + z * ca; y, z = y * cb - z * sb, y * sb + z * cb
            pts.append((cx * K + x * r * K, cy * K + y * r * K))
        # 光暈層
        for i, j in E: L(pts[i], pts[j], (194, 45, 157, 90), 12)
        for i, j in E: L(pts[i], pts[j], (255, 153, 79, 255), 3.5)
        for p in pts: dot(p, 7)
    poly(520, 520, 300, 'oct', (0.6, 0.5)); poly(1480, 430, 220, 'tet', (0.3, 0.8)); poly(1650, 900, 190, 'rho', (0.9, 0.3)); poly(1050, 850, 120, 'tet', (1.2, 0.4))
    for (cx, cy, rx, ry, rot) in [(700, 1250, 520, 120, -0.30), (1500, 1330, 380, 90, 0.22), (1050, 520, 260, 60, 0.5)]:
        pts = [(cx * K + rx * K * math.cos(a) * math.cos(rot) - ry * K * math.sin(a) * math.sin(rot), cy * K + rx * K * math.cos(a) * math.sin(rot) + ry * K * math.sin(a) * math.cos(rot)) for a in np.linspace(0, 2 * math.pi, 200)]
        for i in range(len(pts) - 1):
            if i % 16 < 11: L(pts[i], pts[i + 1], (210, 130, 240, 220), 3)
        dot(pts[40], 8, (255, 226, 181, 255))
    for _ in range(4):
        n = int(rng.integers(5, 9)); P = [(int(rng.integers(150, 1900)), int(rng.integers(1500, 1950)))]
        for _ in range(n - 1): P.append((P[-1][0] + int(rng.integers(-260, 260)), int(np.clip(P[-1][1] + rng.integers(-160, 160), 1400, 1980))))
        for i in range(len(P) - 1): L((P[i][0] * K, P[i][1] * K), (P[i + 1][0] * K, P[i + 1][1] * K), (255, 200, 150, 170), 2.5)
        for p in P: dot((p[0] * K, p[1] * K), 6)
    # 投影網格：透視波浪曲面，近處線粗亮、遠處細淡
    for i in range(34):
        v = i / 33; pts = []
        for j in range(90):
            u = j / 89
            x = 60 + u * 1900 + v * 120; y = 1100 + v * 330 + math.sin(u * 7 + v * 2.4) * (60 + 60 * v) - u * 140
            pts.append((x * K, y * K))
        for k in range(len(pts) - 1): L(pts[k], pts[k + 1], (200, 110, 240, int(90 + 150 * v)), 1.5 + 2 * v)
    for j in range(0, 90, 3):
        u = j / 89; pts = []
        for i in range(34):
            v = i / 33
            pts.append(((60 + u * 1900 + v * 120) * K, (1100 + v * 330 + math.sin(u * 7 + v * 2.4) * (60 + 60 * v) - u * 140) * K))
        for k in range(len(pts) - 1): L(pts[k], pts[k + 1], (200, 110, 240, 150), 2)
    img = img.resize((S, S), Image.LANCZOS)
    a = np.asarray(img).astype(float) / 255
    a[..., 3] = np.clip(a[..., 3] + gaussian_filter(a[..., 3], 8) * 0.6, 0, 1)
    return a

# ---------- B 薄框（九宮格底圖：外框＋內線＋右上小如意雲，中央透空） ----------
def curl(draw, ox, oy, size, K, col=(255, 176, 105, 255), flip=False):
    """如意雲小卷：先平行於框邊一段，再收成螺旋，線寬漸細。"""
    pts = []
    for k in range(40): pts.append((-size * (1 - k / 40) * 1.2, 0.0))
    ang0 = math.pi / 2
    for k in range(80):
        a = ang0 - k * 0.115; r = size * 0.55 * (1 - k / 90)
        pts.append((r * math.cos(a) * -1 + 0 * k, -size * 0.55 + r * math.sin(a) * -1 + size * 0.55 * 0))
    P = np.array(pts); 
    # 平滑接合：螺旋起點接到直段終點
    P[40:, 0] += P[39, 0] - P[40, 0]; P[40:, 1] += P[39, 1] - P[40, 1]
    for k in range(len(P)):
        if k < 40: w = (1.0 + 3.2 * (k / 40) ** 0.9) * K          # 尾段：由細漸粗
        else: w = max(1.1, 4.2 * (1 - (k - 40) / 82) ** 0.8) * K  # 卷渦：由粗漸細
        x, y = ox + P[k, 0] * K, oy + P[k, 1] * K
        draw.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=col)

def frame_nine(S=256, margin=48, seed=3):
    K = 4; N = S * K
    img = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    from PIL import ImageFilter
    glow = Image.new('RGBA', (N, N), (0, 0, 0, 0)); gd = ImageDraw.Draw(glow)
    gd.rounded_rectangle([8 * K, 8 * K, N - 8 * K, N - 8 * K], radius=14 * K, outline=(120, 90, 255, 170), width=8 * K)
    img.alpha_composite(glow.filter(ImageFilter.GaussianBlur(7 * K)))
    # 內緣淡膜：只在框內側約 16px 內，中央完全透空
    film = np.zeros((N, N, 4)); yy, xx = np.mgrid[0:N, 0:N]
    dist = np.minimum.reduce([xx, yy, N - 1 - xx, N - 1 - yy]) / K
    film[..., 0] = 70 / 255; film[..., 1] = 60 / 255; film[..., 2] = 190 / 255
    film[..., 3] = np.clip(1 - (dist - 10) / 22, 0, 1) * (dist > 10) * 0.35
    img.alpha_composite(Image.fromarray((film * 255).astype('uint8'), 'RGBA'))
    d = ImageDraw.Draw(img)
    def rrect(inset, w, col, r): d.rounded_rectangle([inset * K, inset * K, N - inset * K, N - inset * K], radius=r * K, outline=col, width=int(w * K))
    rrect(6, 3, (214, 178, 120, 255), 12); rrect(10.5, 1.2, (255, 226, 181, 220), 9); rrect(15, 1.1, (150, 120, 255, 200), 6)
    for cx, cy in [(N // 2, 6 * K), (N // 2, N - 6 * K), (6 * K, N // 2), (N - 6 * K, N // 2)]:
        r = 5 * K; d.polygon([(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)], fill=(255, 226, 181, 255))
    # 三個角：短的加粗角托；右上：如意雲小卷
    for (cx, cy, sx, sy) in [(6, 6, 1, 1), (6, S - 6, 1, -1), (S - 6, S - 6, -1, -1)]:
        x0, y0 = cx * K, cy * K
        d.line([(x0 + sx * 12 * K, y0 + sy * 19 * K), (x0 + sx * 19 * K, y0 + sy * 19 * K), (x0 + sx * 19 * K, y0 + sy * 12 * K)], fill=(255, 226, 181, 230), width=int(1.6 * K))
        d.ellipse([x0 + sx * 19 * K - 2.5 * K, y0 + sy * 19 * K - 2.5 * K, x0 + sx * 19 * K + 2.5 * K, y0 + sy * 19 * K + 2.5 * K], fill=(255, 190, 120, 255))
    curl(d, N - 10 * K, 11 * K, 26, K)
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
