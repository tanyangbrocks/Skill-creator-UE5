# 第一優先 26 個重點圖示的程式對照樣張（512×512）：粗筆、亮面、較強光暈。給 GPT 成品做比較基準，不是最終素材。
import sys, os, json
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import gaussian_filter, distance_transform_edt, shift
import gen_samples as g
import gen_samples3 as g3

ROOT = g3.ROOT; OUT = os.path.join(g.OUT, 'hero-ref'); os.makedirs(OUT, exist_ok=True)
S = 512
def hero(path, seed):
    rng = np.random.default_rng(seed)
    src = Image.open(path).convert('RGBA'); Wd = src.size[0]
    big = src.resize((int(S * 0.74), int(S * 0.74)), Image.LANCZOS)
    cv = Image.new('RGBA', (S, S), (0, 0, 0, 0)); cv.paste(big, ((S - big.width) // 2, (S - big.height) // 2))
    a0 = np.asarray(cv).astype(float)[..., 3] / 255
    a = g3.brushify(a0, rng, S=1, scale=4.0, thick=1.55)
    H, W = a.shape
    dist = distance_transform_edt(a > 0.5); center = np.clip(dist / max(dist.max(), 1e-3), 0, 1) ** 0.55
    y = np.linspace(0, 1, H)[:, None]
    edge = np.array([255, 70, 50]) / 255 * (1 - y)[..., None] + np.array([225, 45, 140]) / 255 * y[..., None]
    mid = np.array([255, 160, 70]) / 255; core = np.array([255, 246, 225]) / 255
    c = center[..., None]
    col = np.where(c < 0.5, edge * (1 - c / 0.5) + mid * (c / 0.5), mid * (1 - (c - 0.5) / 0.5) + core * ((c - 0.5) / 0.5))
    # 亮面：把筆畫往左上偏移後相減，只留左上邊緣內側的高光；另加下緣暗部增加厚度
    up = shift(a, (-4, -4), order=1); hi = np.clip(a - up, 0, 1)[..., None]
    lo = np.clip(shift(a, (5, 5), order=1) * 0 + (a - shift(a, (5, 5), order=1)), 0, 1)[..., None]
    col = np.clip(col + hi * 0.7 - lo * 0.1, 0, 1)
    g1, g2, g3_ = gaussian_filter(a, 6), gaussian_filter(a, 18), gaussian_filter(a, 38)
    out = np.zeros((H, W, 4))
    for rgb, ga in [(np.array([194, 45, 157]) / 255, g3_ * 0.8), (np.array([255, 110, 55]) / 255, g2 * 0.95), (np.array([255, 160, 90]) / 255, g1 * 0.8)]:
        out = g3.g_over(out, np.dstack([np.broadcast_to(rgb, (H, W, 3)), np.clip(ga, 0, 1)]))
    out = g3.g_over(out, np.dstack([col, a]))
    return out

if __name__ == '__main__':
    d = json.load(open(os.path.join(ROOT, 'asset', 'skill-editor-icons', 'manifest.json'), encoding='utf-8'))
    keys = [k for k in d if k.startswith('emb:') or k.startswith('mana:')]
    for i, k in enumerate(keys):
        sid = d[k]; g.save(hero(os.path.join(ROOT, 'asset', 'skill-editor-icons', 'png', sid + '.png'), i), os.path.join('hero-ref', f'{sid}_ref.png'))
    cols = 7; C = 220; rows = (len(keys) + cols - 1) // cols
    sh = Image.new('RGBA', (cols * C, rows * C), (12, 10, 52, 255)); dr = ImageDraw.Draw(sh)
    for i, k in enumerate(keys):
        im = Image.open(os.path.join(OUT, f'{d[k]}_ref.png')).resize((C - 10, C - 10), Image.LANCZOS); sh.alpha_composite(im, ((i % cols) * C + 5, (i // cols) * C + 5))
    sh.convert('RGB').save(os.path.join(g.OUT, '_preview_hero-ref.png')); print('done', len(keys))
