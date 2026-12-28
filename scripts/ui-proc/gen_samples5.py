# 「枕狀高度場＋打光＋流光紋」：把線條圖示算成有體積的發光形體。用來試驗能否以腳本類推 GPT 的三張代表樣張。
import sys, os, json
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, distance_transform_edt, grey_dilation, map_coordinates
import gen_samples as g
import gen_samples3 as g3

ROOT = g3.ROOT; S = 512
def smooth_noise(shape, sigma, rng):
    n = gaussian_filter(rng.random(shape), sigma); return (n - n.min()) / (n.max() - n.min() + 1e-9)

def lit_icon(path, seed, thick=1.75):
    rng = np.random.default_rng(seed)
    src = Image.open(path).convert('RGBA')
    big = src.resize((int(S * 0.72), int(S * 0.72)), Image.LANCZOS)
    cv = Image.new('RGBA', (S, S), (0, 0, 0, 0)); cv.paste(big, ((S - big.width) // 2, (S - big.height) // 2))
    a0 = np.asarray(cv).astype(float)[..., 3] / 255
    a = g3.brushify(a0, rng, S=1, scale=4.0, thick=thick)
    a = gaussian_filter(a, 2.2); m = a > 0.5
    d = distance_transform_edt(m)
    loc = grey_dilation(d, size=(41, 41)); loc = gaussian_filter(loc, 6) + 1e-3
    t = np.clip(d / loc, 0, 1); h = np.sqrt(1 - (1 - t) ** 2) * loc * 0.9
    h = gaussian_filter(h, 2.0)
    gy, gx = np.gradient(h); nz = np.ones_like(h) * 1.4; nl = np.sqrt(gx ** 2 + gy ** 2 + nz ** 2)
    nx, ny, nzz = -gx / nl, -gy / nl, nz / nl
    L = np.array([-0.45, -0.6, 0.66]); L /= np.linalg.norm(L)
    diff = np.clip(nx * L[0] + ny * L[1] + nzz * L[2], 0, 1)
    Hh = L + np.array([0, 0, 1.0]); Hh /= np.linalg.norm(Hh)
    spec = np.clip(nx * Hh[0] + ny * Hh[1] + nzz * Hh[2], 0, 1) ** 38
    # 流光紋：域扭曲的脊線噪聲（細亮絲）
    def fbm_(sig): return smooth_noise((S, S), sig, rng)
    yy, xx = np.mgrid[0:S, 0:S].astype(float)
    wx = (fbm_(14) - 0.5) * 26; wy = (fbm_(14) - 0.5) * 26
    base = map_coordinates(fbm_(9), [yy + wy, xx + wx], order=1)
    ridge = 1 - np.abs(2 * base - 1); streak = np.clip((ridge - 0.86) * 7, 0, 1) ** 1.5
    edge = 1 - t
    c_dark = np.array([200, 40, 60]) / 255; c_body = np.array([255, 140, 60]) / 255; c_ivory = np.array([255, 242, 215]) / 255; c_mag = np.array([190, 45, 150]) / 255
    k = np.clip(diff * 0.7 + t * 0.2, 0, 1)[..., None]
    col = np.where(k < 0.55, c_dark * (1 - k / 0.55) + c_body * (k / 0.55), c_body * (1 - (k - 0.55) / 0.45) + c_ivory * ((k - 0.55) / 0.45))
    col = col * (1 - 0.35 * (edge ** 2)[..., None]) + c_mag * (0.35 * (edge ** 3)[..., None])
    col = np.clip(col + streak[..., None] * c_ivory * 0.55 * (t[..., None] ** 0.5) + spec[..., None] * c_ivory * 0.9, 0, 1)
    out = np.zeros((S, S, 4))
    g1, g2 = gaussian_filter(a, 5), gaussian_filter(a, 16)
    for rgb, ga in [(c_mag, g2 * 0.35), (np.array([255, 120, 55]) / 255, g1 * 0.35)]:
        out = g3.g_over(out, np.dstack([np.broadcast_to(rgb, (S, S, 3)), np.clip(ga, 0, 1)]))
    return g3.g_over(out, np.dstack([col, a]))

if __name__ == '__main__':
    d = json.load(open(os.path.join(ROOT, 'asset', 'skill-editor-icons', 'manifest.json'), encoding='utf-8'))
    ids = sys.argv[1:] or ['SkEd_083', 'SkEd_110', 'SkEd_114']
    os.makedirs(os.path.join(g.OUT, 'lit-trial'), exist_ok=True)
    for i, sid in enumerate(ids):
        g.save(lit_icon(os.path.join(ROOT, 'asset', 'skill-editor-icons', 'png', sid + '.png'), i), os.path.join('lit-trial', f'{sid}_lit.png'))
    print('done')
