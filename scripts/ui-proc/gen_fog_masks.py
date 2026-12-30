# -*- coding: utf-8 -*-
"""把 GPT 的「A14／A15 效果數值補訂 v1」四側霧公式烘成整頁 PNG（FORMULAS.md「四側霧包絡」）。
輸入：asset/inbox/gpt/StyleA-A14-A15-effects-v1/parameters.json 與 assets-reused/A03_mist_tile.png（密度）
輸出：asset/ui-generated/fog_A14.png、fog_A15.png（RGBA，色 #ADB1CF，只有 alpha 變化；與面板 rect 同比例）
霧飄移速度每秒 0.001～0.002 個週期（500～900 秒一紋理週期），肉眼近乎靜止，故烘成靜態遮罩。
用法：python scripts/ui-proc/gen_fog_masks.py
"""
import json, os, sys
import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PK = os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'StyleA-A14-A15-effects-v1')
OUT = os.path.join(ROOT, 'asset', 'ui-generated')
os.makedirs(OUT, exist_ok=True)
P = json.load(open(os.path.join(PK, 'parameters.json'), encoding='utf-8'))
PR = P['panel_rect']                      # 1586×992 座標下的面板 rect
W, H = 1546, 954                          # 輸出解析度（約 1:1）
tile = np.asarray(Image.open(os.path.join(PK, 'assets-reused', 'A03_mist_tile.png')).convert('RGBA')).astype(np.float32)
dens_tile = tile[..., 3] / 255.0 * (0.5 + 0.5 * tile[..., :3].mean(axis=2) / 255.0)
dens_tile /= max(dens_tile.max(), 1e-6)
TH, TW = dens_tile.shape


# 量測校正：GPT 的上限偏保守，示意圖邊緣霧較亮（見 scripts/ui-proc/compare_panels.py 旁的亮度量測）
FOG_GAIN = 2.2
SIDE_GAIN = {'top': 0.9, 'bottom': 0.5, 'left': 1.1, 'right': 0.95}   # 依 compare 亮度量測各側再校正


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def interp_knots(knots, s):
    xs = np.array([k[0] for k in knots]); ys = np.array([k[1] for k in knots])
    return np.interp(s, xs, ys)


def sample_density(a, b, phase_a, phase_b, scale):
    """a、b 為 0..1 兩軸；鏡像取樣避免接縫。"""
    x = ((a * scale + phase_a) % 2.0); x = np.where(x > 1, 2 - x, x)
    y = ((b * 2.0 + phase_b) % 2.0); y = np.where(y > 1, 2 - y, y)
    return dens_tile[np.clip((y * (TH - 1)).astype(int), 0, TH - 1), np.clip((x * (TW - 1)).astype(int), 0, TW - 1)]


def build(page):
    F = P['fog']['pages'][page]
    u = (np.arange(W) + 0.5) / W; v = (np.arange(H) + 0.5) / H
    U, V = np.meshgrid(u, v)
    px = PR[0] + U * PR[2]; py = PR[1] + V * PR[3]     # 回到 1586×992 的座標
    sides = {'top': (V, U, 0.0, 0.0), 'bottom': (1 - V, U, 0.31, 0.43), 'left': (U, V, 0.52, 0.11), 'right': (1 - U, V, 0.73, 0.29)}
    keep = np.ones_like(U)
    prod = np.ones_like(U)
    for name, (d, s, pa, pb) in sides.items():
        S = F[name]
        D = interp_knots(S['depth_knots'], s)
        env = smooth(0, .006, d) * (1 - smooth(.12, 1, d / D)); env[d >= D] = 0
        if name in ('top', 'bottom'):
            dens = sample_density(U, d / np.maximum(D, 1e-3), pa, pb, 3.0)
        else:
            dens = sample_density(V, d / np.maximum(D, 1e-3), pa, pb, 3.0)
        rx, ry, rw, rh = S['rect']
        m = np.minimum.reduce([px - rx, rx + rw - px, py - ry, ry + rh - py])
        clip = smooth(0, 6, m); clip[m < 0] = 0
        a = S['cap_alpha'] * FOG_GAIN * SIDE_GAIN[name] * env * (.65 + .35 * dens) * clip
        prod *= (1 - a)
    a = np.minimum(.22 * FOG_GAIN, 1 - prod)
    # 中央留白
    x0, y0, x1, y1 = F['center_zero_uv']
    dist = np.maximum.reduce([x0 - U, np.zeros_like(U), U - x1, y0 - V, np.zeros_like(U), V - y1])
    a *= smooth(0, F['center_feather_uv'], dist)
    # 資訊框排除（A14）
    for (ix, iy, iw, ih) in F.get('info_exclusion_source', []):
        dd = np.maximum.reduce([ix - px, np.zeros_like(px), px - (ix + iw), iy - py, np.zeros_like(px), py - (iy + ih)])
        a *= smooth(0, 18, dd)
    # 球排除（A15）
    o = F.get('orb_exclusion_center_radius')
    if o:
        cx, cy = o['center']; dd = np.hypot(px - cx, py - cy)
        a *= smooth(o['radius_source_px'], o['radius_source_px'] + o['feather_px'], dd)
    rgb = np.array([0xAD, 0xB1, 0xCF], dtype=np.float32)
    out = np.zeros((H, W, 4), dtype=np.uint8)
    out[..., :3] = rgb.astype(np.uint8)
    out[..., 3] = np.clip(a * 255 + .5, 0, 255).astype(np.uint8)
    Image.fromarray(out, 'RGBA').save(os.path.join(OUT, f'fog_{page}.png'))
    print(page, 'alpha max', a.max(), 'mean', a.mean())


for pg in ('A14', 'A15'):
    build(pg)
