# A 風格畫面專屬小元件：輸入欄、列表列、進度條（軌道＋填充）、對話框、標題星形徽記。
import sys, os, math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import gaussian_filter
import gen_samples as g
import gen_samples2 as g2

MAG = g2.MAG if hasattr(g2, 'MAG') else np.array([0.85, 0.40, 0.75])

def bar(W, H, S=4, fill=(24, 18, 78, 110), edge=(215, 110, 190, 220), curl=True, radius=None, glow=0.30, curl_size=None):
    K = S; img = Image.new('RGBA', (W * K, H * K), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    r = (radius if radius is not None else H // 2 - 6)
    d.rounded_rectangle([6 * K, 6 * K, (W - 6) * K, (H - 6) * K], radius=r * K, fill=fill, outline=edge, width=int(1.5 * K))
    if curl: g.curl(d, (W - 14) * K, 8 * K, curl_size or min(26, H * 0.5), K)
    im = np.asarray(img.resize((W, H), Image.LANCZOS)).astype(float) / 255
    gl = gaussian_filter(im[..., 3], 7)
    base = np.dstack([np.broadcast_to(np.array(edge[:3]) / 255, (H, W, 3)), gl * glow])
    return g2.over(base, im)

def progress_track(W=640, H=28, S=4):
    return bar(W, H, S, fill=(14, 10, 50, 150), edge=(190, 100, 175, 200), curl=False, radius=H // 2 - 6, glow=0.2)

def progress_fill(W=640, H=28, S=4):
    """填充層：左端到右端的洋紅→橘漸層，右端亮點；寬度由程式依進度裁切（用九宮格或遮罩）。"""
    img = np.zeros((H, W, 4)); yy, xx = np.mgrid[0:H, 0:W]
    x0, x1 = 8, W - 8; cy = H / 2
    inside = ((xx >= x0) & (xx <= x1)).astype(float)
    dy = np.abs(yy - cy) / (H / 2 - 7)
    body = np.clip(1 - dy ** 3, 0, 1) * inside
    t = np.clip((xx - x0) / (x1 - x0), 0, 1)
    col = np.array([0.85, 0.35, 0.80])[None, None] * (1 - t[..., None]) + np.array([1.0, 0.70, 0.40])[None, None] * t[..., None]
    img[..., :3] = col; img[..., 3] = body * 0.92
    tip = np.exp(-(((xx - x1) / 10) ** 2 + ((yy - cy) / 5) ** 2))
    hi = np.exp(-(((yy - (cy - 3)) / 2.2) ** 2)) * inside * 0.5
    img[..., :3] = np.clip(img[..., :3] + hi[..., None] * 0.6 + tip[..., None] * np.array([0.3, 0.2, 0.1]), 0, 1)
    img[..., 3] = np.clip(img[..., 3] + tip * 0.8, 0, 1)
    glow = gaussian_filter(img[..., 3], 6) * 0.4
    base = np.dstack([np.broadcast_to(np.array([1.0, 0.55, 0.6]), (H, W, 3)), glow])
    return g2.over(base, img)

def title_emblem(S=1024):
    """標題用：兩個交疊的正三角（星形）細線＋外橢圓軌道＋小亮點，橘桃線、洋紅光暈。"""
    K = 2; N = S * K; img = Image.new('RGBA', (N, N), (0, 0, 0, 0)); d = ImageDraw.Draw(img); c = N // 2
    R = N * 0.40
    for k, rot in enumerate((-90, 90)):
        pts = [(c + R * math.cos(math.radians(rot + 120 * i)), c + R * math.sin(math.radians(rot + 120 * i))) for i in range(3)]
        d.polygon(pts, outline=(255, 176, 120, 235), width=int(2.4 * K))
    for r_, w in ((R * 1.12, 1.6), (R * 0.58, 1.2)):
        d.ellipse([c - r_, c - r_, c + r_, c + r_], outline=(235, 130, 190, 170), width=int(w * K))
    for i in range(6):
        a = math.radians(-90 + 60 * i); r_ = R * 1.12
        x, y = c + r_ * math.cos(a), c + r_ * math.sin(a); s = 5 * K
        d.ellipse([x - s, y - s, x + s, y + s], fill=(255, 205, 160, 255))
    d.ellipse([c - 5 * K, c - 5 * K, c + 5 * K, c + 5 * K], fill=(255, 220, 190, 255))
    im = np.asarray(img.resize((S, S), Image.LANCZOS)).astype(float) / 255
    gl = gaussian_filter(im[..., 3], 8) * 0.55
    base = np.dstack([np.broadcast_to(np.array([0.95, 0.35, 0.70]), (S, S, 3)), gl])
    return g2.over(base, im)

if __name__ == '__main__':
    g.save(bar(480, 56), 'A_input-field_v1.png')
    g.save(bar(1200, 52, radius=14, curl_size=26), 'A_list-row_v1.png')
    g.save(bar(1200, 52, radius=14, fill=(40, 28, 120, 150), edge=(255, 170, 110, 255), curl_size=26), 'A_list-row_selected_v1.png')
    g.save(progress_track(), 'A_progress-track_v1.png'); g.save(progress_fill(), 'A_progress-fill_v1.png')
    g.save(title_emblem(), 'A_title-emblem_v1.png')
    P = Image.new('RGBA', (1300, 460), (10, 12, 44, 255))
    def put(n, xy, size=None):
        im = Image.open(os.path.join(g.OUT, n)).convert('RGBA')
        if size: im = im.resize(size)
        P.alpha_composite(im, xy)
    put('A_input-field_v1.png', (20, 20)); put('A_list-row_v1.png', (20, 100)); put('A_list-row_selected_v1.png', (20, 170))
    put('A_progress-track_v1.png', (20, 250)); put('A_progress-fill_v1.png', (20, 290), (400, 28))
    put('A_title-emblem_v1.png', (800, 10), (440, 440))
    P.convert('RGB').save(os.path.join(g.OUT, '_preview_a_components.png')); print('done')
